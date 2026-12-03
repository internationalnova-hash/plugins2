#pragma once
// Host bypass that keeps the plugin's timing.
//
// When a DAW bypasses a plugin through the bypass the VST3/AU wrapper exposes, JUCE calls
// processBlockBypassed(), whose default passes the input straight through - i.e. EARLY by the
// latency the plugin reports, so the bypassed track jumps out of sync with everything else.
// This keeps a running delay line of the input: processBlock() feeds it every block, and
// processBlockBypassed() plays it back delayed by the reported latency, so bypassing (and
// un-bypassing) is seamless and stays in time.
//
//   in the processor:   NovaHostBypass hostBypass;
//   processBlock():     hostBypass.feed (buffer);            // first line
//   override:           void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
//                       { hostBypass.process (b, getLatencySamples()); }
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

class NovaHostBypass
{
public:
    static constexpr int kSize = 1 << 16;   // 1.36 s at 48 kHz, 0.34 s at 192 kHz

    template <typename T> void feed (const juce::AudioBuffer<T>& b) noexcept { run<T> (b, nullptr, 0); }

    template <typename T> void process (juce::AudioBuffer<T>& b, int latency) noexcept
    {
        run (b, &b, juce::jlimit (0, kSize - 1, latency));
    }

    void clear() noexcept { for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0); pos = 0; }

private:
    template <typename T>
    void run (const juce::AudioBuffer<T>& in, juce::AudioBuffer<T>* out, int latency) noexcept
    {
        const int nCh = juce::jmin (2, in.getNumChannels());
        const int n = in.getNumSamples();
        int p = pos;
        for (int i = 0; i < n; ++i)
        {
            const int rd = (p - latency + kSize) & (kSize - 1);
            for (int ch = 0; ch < nCh; ++ch)
            {
                ring[(size_t) ch][(size_t) p] = (double) in.getSample (ch, i);
                if (out != nullptr)
                    out->setSample (ch, i, (T) ring[(size_t) ch][(size_t) rd]);
            }
            p = (p + 1) & (kSize - 1);
        }
        pos = p;
    }

    std::array<std::vector<double>, 2> ring { std::vector<double> (kSize, 0.0), std::vector<double> (kSize, 0.0) };
    int pos = 0;
};
