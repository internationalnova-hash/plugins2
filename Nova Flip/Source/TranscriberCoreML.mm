// Core ML side of the Basic Pitch model (macOS). Windows will get an ONNX Runtime twin.
#include "Transcriber.h"
#import <CoreML/CoreML.h>
#import <Foundation/Foundation.h>

namespace flip
{
    struct Model::Impl { MLModel* model = nil; };

    Model::Model() : impl (std::make_unique<Impl>()) {}
    Model::~Model() { impl->model = nil; }
    bool Model::isLoaded() const noexcept { return impl->model != nil; }

    bool Model::load (const juce::File& dir, juce::String& error)
    {
        @autoreleasepool
        {
            NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: dir.getFullPathName().toRawUTF8()]];
            MLModelConfiguration* cfg = [[MLModelConfiguration alloc] init];
            cfg.computeUnits = MLComputeUnitsAll;
            NSError* err = nil;
            impl->model = [MLModel modelWithContentsOfURL: url configuration: cfg error: &err];
            if (impl->model == nil)
            {
                error = "Couldn't load the note model: " + juce::String ([[err localizedDescription] UTF8String] ?: "unknown error");
                return false;
            }
            return true;
        }
    }

    static bool copyOut (MLMultiArray* a, std::vector<float>& dst, int keepFrom, int keepCount, int width)
    {
        if (a == nil || a.count < (NSInteger) (kFramesPerWin * width)) return false;
        const auto strides = a.strides;                     // [1, 172, width]
        const NSInteger sF = [strides[1] integerValue], sK = [strides[2] integerValue];
        if (a.dataType == MLMultiArrayDataTypeFloat32)
        {
            const float* p = (const float*) a.dataPointer;
            for (int f = keepFrom; f < keepFrom + keepCount; ++f)
                for (int k = 0; k < width; ++k) dst.push_back (p[f * sF + k * sK]);
        }
        else
        {
            for (int f = keepFrom; f < keepFrom + keepCount; ++f)
                for (int k = 0; k < width; ++k) dst.push_back ([[a objectAtIndexedSubscript: f * sF + k * sK] floatValue]);
        }
        return true;
    }

    bool Model::run (const float* x, int n, Posteriors& out, juce::String& error, std::function<bool (float)> progress) const
    {
        out = {};
        if (! isLoaded()) { error = "The note model isn't loaded."; return false; }
        // Basic Pitch: pad half the overlap at the front, hop kWinHop, zero-pad the last window
        std::vector<float> audio ((size_t) (kOverlapLen / 2), 0.0f);
        audio.insert (audio.end(), x, x + n);
        const int total = (int) audio.size();
        const int nWin = std::max (1, (int) std::ceil ((double) total / kWinHop));
        const int olap = kOverlapFr / 2, keep = kFramesPerWin - kOverlapFr;

        @autoreleasepool
        {
            NSError* err = nil;
            MLMultiArray* in = [[MLMultiArray alloc] initWithShape: @[@1, @(kWindow), @1] dataType: MLMultiArrayDataTypeFloat32 error: &err];
            if (in == nil) { error = "Couldn't make the model input."; return false; }
            float* dst = (float*) in.dataPointer;
            for (int w = 0; w < nWin; ++w)
            {
                @autoreleasepool
                {
                    const int s0 = w * kWinHop;
                    for (int i = 0; i < kWindow; ++i) { const int j = s0 + i; dst[i] = j < total ? audio[(size_t) j] : 0.0f; }
                    MLDictionaryFeatureProvider* fp = [[MLDictionaryFeatureProvider alloc] initWithDictionary: @{ @"input_2": in } error: &err];
                    id<MLFeatureProvider> res = [impl->model predictionFromFeatures: fp error: &err];
                    if (res == nil) { error = "The note model failed: " + juce::String ([[err localizedDescription] UTF8String] ?: "?"); return false; }
                    if (! copyOut ([res featureValueForName: @"Identity_1"].multiArrayValue, out.note,  olap, keep, kKeys)
                     || ! copyOut ([res featureValueForName: @"Identity_2"].multiArrayValue, out.onset, olap, keep, kKeys))
                    { error = "Unexpected model output."; return false; }
                }
                if (progress && ! progress ((float) (w + 1) / (float) nWin)) { error = "Cancelled."; return false; }
            }
        }
        // trim to the expected length (Basic Pitch unwrap_output)
        const int expected = (int) ((double) n / kWinHop * keep);
        out.frames = std::min ((int) (out.note.size() / kKeys), std::max (0, expected));
        out.note.resize ((size_t) out.frames * kKeys);
        out.onset.resize ((size_t) out.frames * kKeys);
        return true;
    }
}
