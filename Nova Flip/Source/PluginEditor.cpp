#include "PluginEditor.h"
#include "BinaryData.h"
#include "NovaLicenseGate.h"
#include <cstring>
#include <iostream>

namespace
{
    const char* const kParamIds[] = { "readAs", "sensitivity", "minNote", "quantize", "snapKey", "genre", "busy", "answer",
                                      "avoidRange", "mix", "sound", "pCounter", "pBass", "p808", "pChords", "pHarmony", "pArp" };
    // moving these re-reads the sample (fast: the model doesn't run again)
    const juce::StringArray kReadParams { "readAs", "sensitivity", "minNote", "quantize", "snapKey" };
    // these re-write the parts that are already written
    const juce::StringArray kPartParams { "genre", "busy", "answer", "avoidRange", "pCounter", "pBass", "p808", "pChords", "pHarmony", "pArp" };

    const juce::Colour kBg (0xff0e0f14), kPanel (0xff14151c), kPanel2 (0xff1a1c26), kLine (0xff262935), kLine2 (0xff2e3242),
                       kText (0xffe9eaf2), kDim (0xff8b8fa3), kAccent (0xff9650ff), kAccent2 (0xffb98cff), kTeal (0xff3fd1b5);
    const juce::Colour kPartCol[] = { juce::Colour (0xffb98cff), juce::Colour (0xffff6b6b), juce::Colour (0xffff8f5a),
                                      juce::Colour (0xff6fb3ff), juce::Colour (0xffff6fb5), juce::Colour (0xffffd25a) };

    struct FooterLnf : juce::LookAndFeel_V4
    {
        float s = 1.f;
        FooterLnf()
        {
            setColour (juce::ComboBox::backgroundColourId, kPanel2);
            setColour (juce::ComboBox::outlineColourId, kLine2);
            setColour (juce::ComboBox::textColourId, kText);
            setColour (juce::ComboBox::arrowColourId, kDim);
            setColour (juce::PopupMenu::backgroundColourId, kPanel);
            setColour (juce::PopupMenu::textColourId, kText);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, kAccent.withAlpha (0.25f));
        }
        juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.5f * s)); }
        juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (13.f)); }
        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (kPanel2); g.fillRoundedRectangle (r, 7.f * s);
            g.setColour (kLine2); g.drawRoundedRectangle (r, 7.f * s, 1.f);
            juce::Path p; const float cx = (float) w - 12.f * s, cy = (float) h * 0.5f;
            p.addTriangle (cx - 4 * s, cy - 2 * s, cx + 4 * s, cy - 2 * s, cx, cy + 3 * s);
            g.setColour (kDim); g.fillPath (p);
        }
        void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
        {
            label.setBounds (juce::roundToInt (8 * s), 1, box.getWidth() - juce::roundToInt (28 * s), box.getHeight() - 2);
            label.setFont (getComboBoxFont (box));
        }
    };
}

// ── footer pieces ───────────────────────────────────────────────────────────
void NovaFlipEditor::PlayButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (1.f);
    g.setColour (playing ? kTeal.withAlpha (0.25f) : (over ? kPanel2.brighter (0.1f) : kPanel2));
    g.fillEllipse (r);
    g.setColour (playing ? kTeal : kLine2);
    g.drawEllipse (r, 1.2f);
    g.setColour (juce::Colours::white);
    const float c = r.getWidth() * 0.5f, cx = r.getCentreX(), cy = r.getCentreY();
    if (playing) { g.fillRect (cx - c * 0.3f, cy - c * 0.3f, c * 0.6f, c * 0.6f); return; }
    juce::Path p;
    p.addTriangle (cx - c * 0.25f, cy - c * 0.38f, cx - c * 0.25f, cy + c * 0.38f, cx + c * 0.42f, cy);
    g.fillPath (p);
}

void NovaFlipEditor::DragHandle::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float s = ed.scale();
    const auto col = what == -1 ? kTeal : (what == 99 ? kAccent2 : kPartCol[juce::jlimit (0, 5, what)]);
    g.setColour (col.withAlpha (isMouseOver() ? 0.2f : 0.09f));
    g.fillRoundedRectangle (r, 8.f * s);
    juce::Path outline; outline.addRoundedRectangle (r, 8.f * s);
    juce::Path dashed; const float lens[] = { 4.f, 3.f };
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, lens, 2);
    g.setColour (col.withAlpha (0.75f)); g.fillPath (dashed);
    auto t = getLocalBounds().reduced (juce::roundToInt (10 * s), 0);
    g.setColour (col);
    g.setFont (juce::Font (juce::FontOptions (16.f * s)));
    g.drawText (juce::String::fromUTF8 ("\xe2\xa0\xbf"), t.removeFromLeft (juce::roundToInt (14 * s)), juce::Justification::centred);
    t.removeFromLeft (juce::roundToInt (6 * s));
    g.setColour (kText);
    g.setFont (juce::Font (juce::FontOptions (12.5f * s, juce::Font::bold)));
    g.drawText (label, t.removeFromTop (getHeight() / 2 + 2).withTrimmedTop (juce::roundToInt (3 * s)), juce::Justification::bottomLeft);
    g.setColour (kDim);
    g.setFont (juce::Font (juce::FontOptions (10.5f * s)));
    g.drawText (what == 99 ? juce::String ("a track per part") : juce::String (count) + " notes", t, juce::Justification::topLeft);
}

void NovaFlipEditor::DragHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 4) return;
    dragging = true;
    const auto f = ed.writeTempMidi (what);
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
    else dragging = false;
}

// ── editor ──────────────────────────────────────────────────────────────────
NovaFlipEditor::NovaFlipEditor (NovaFlipProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    lnf = std::make_unique<FooterLnf>();
    webView = std::make_unique<SinglePageBrowser> (createWebOptions());
    addAndMakeVisible (*webView);
    webView->goToURL (juce::WebBrowserComponent::getResourceProviderRoot() + "index.html?v=" + juce::String (juce::Time::getCurrentTime().toMilliseconds()));

    playBtn.onClick = [this] { proc.setPreview (! proc.isPreviewing()); };
    addAndMakeVisible (playBtn);
    soundBox.addItemList ({ "Sound: Soft Pluck", "Sound: Keys", "Sound: Lead", "Sound: Off" }, 1);
    soundBox.setLookAndFeel (lnf.get());
    soundAttach = std::make_unique<juce::ComboBoxParameterAttachment> (*proc.apvts.getParameter ("sound"), soundBox);
    addAndMakeVisible (soundBox);
    for (int w : { -1, 0, 1, 2, 3, 4, 5, 99 })
    {
        handles.push_back (std::make_unique<DragHandle> (*this, w));
        handles.back()->label = w == -1 ? "Sample notes" : (w == 99 ? "Drag all MIDI" : flip::partLabel (w));
        addChildComponent (*handles.back());
    }

    setResizable (true, true);
    setResizeLimits (kW * 7 / 10, (kPageH + kFootH) * 7 / 10, kW * 2, (kPageH + kFootH) * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / (double) (kPageH + kFootH));
    setSize (kW, kPageH + kFootH);
    startTimerHz (30);
    NovaLicenseOverlay::attachTo (*this);
}

NovaFlipEditor::~NovaFlipEditor()
{
    stopTimer();
    soundBox.setLookAndFeel (nullptr);
    removeChildComponent (webView.get());
    webView.reset();
}

void NovaFlipEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    auto foot = getLocalBounds().removeFromBottom (juce::roundToInt (kFootH * scale()));
    g.setColour (kPanel); g.fillRect (foot);
    g.setColour (kLine); g.drawHorizontalLine (foot.getY(), 0.f, (float) getWidth());
    if (! proc.hasSample())
    {
        g.setColour (kDim);
        g.setFont (juce::Font (juce::FontOptions (12.5f * scale())));
        g.drawText ("Drop a sample above - its MIDI and the parts you write drag out from here", foot.reduced (juce::roundToInt (220 * scale()), 0), juce::Justification::centredLeft);
    }
}

void NovaFlipEditor::resized()
{
    const float s = scale();
    static_cast<FooterLnf*> (lnf.get())->s = s;
    auto r = getLocalBounds();
    auto foot = r.removeFromBottom (juce::roundToInt (kFootH * s));
    if (webView != nullptr) webView->setBounds (r);
    auto f = foot.reduced (juce::roundToInt (16 * s), 0);
    const int h = juce::roundToInt (40 * s);
    playBtn.setBounds (f.removeFromLeft (juce::roundToInt (40 * s)).withSizeKeepingCentre (juce::roundToInt (40 * s), juce::roundToInt (40 * s)));
    f.removeFromLeft (juce::roundToInt (10 * s));
    soundBox.setBounds (f.removeFromLeft (juce::roundToInt (150 * s)).withSizeKeepingCentre (juce::roundToInt (150 * s), juce::roundToInt (32 * s)));
    f.removeFromLeft (juce::roundToInt (16 * s));
    // drag handles: sample + every written part, and "all" on the far right
    std::vector<DragHandle*> vis;
    for (auto& d : handles) if (d->isVisible() && d->what != 99) vis.push_back (d.get());
    if (handles.back()->isVisible())
        handles.back()->setBounds (f.removeFromRight (juce::roundToInt (150 * s)).withSizeKeepingCentre (juce::roundToInt (150 * s), h));
    f.removeFromRight (juce::roundToInt (10 * s));
    const int each = vis.empty() ? 0 : std::min (juce::roundToInt (150 * s), (f.getWidth() - (int) vis.size() * juce::roundToInt (8 * s)) / (int) vis.size());
    for (auto* d : vis) { d->setBounds (f.removeFromLeft (each).withSizeKeepingCentre (each, h)); f.removeFromLeft (juce::roundToInt (8 * s)); }
}

void NovaFlipEditor::layoutFooter()
{
    juce::String key;
    for (auto& d : handles)
    {
        const bool show = d->what == -1 ? proc.notesIn (-1) > 0
                        : d->what == 99 ? proc.partsWritten() && proc.notesIn (-1) > 0
                        : proc.partsWritten() && proc.isPartOn (d->what) && proc.notesIn (d->what) > 0;
        d->count = proc.notesIn (d->what);
        d->setVisible (show);
        key << (show ? "1" : "0") << d->count << ",";
        d->repaint();
    }
    if (key != footerKey) { footerKey = key; resized(); repaint(); }
}

void NovaFlipEditor::timerCallback()
{
    if (playBtn.playing != proc.isPreviewing()) { playBtn.playing = proc.isPreviewing(); playBtn.repaint(); }
    if (webView == nullptr || ! pageReady) return;
    if (sentState != proc.getStateVersion())
    {
        sentState = proc.getStateVersion();
        webView->evaluateJavascript ("window.NFlip && NFlip.onState(" + proc.getStateJson() + ")");
        layoutFooter();
    }
    juce::String params ("{");
    bool first = true;
    for (auto* id : kParamIds)
        if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id)))
        {
            params << (first ? "" : ",") << "\"" << id << "\":" << juce::String (prm->convertFrom0to1 (prm->getValue()), 3);
            first = false;
        }
    params << "}";
    if (params != sentParams) { sentParams = params; webView->evaluateJavascript ("window.NFlip && NFlip.onParams(" + params + ")"); }
    webView->evaluateJavascript ("window.NFlip && NFlip.onFrame(" + proc.getFrameJson() + ")");
}

juce::File NovaFlipEditor::writeTempMidi (int what)
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Nova Flip");
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (proc.midiName (what)) + ".mid");
    f.deleteFile();
    const auto mb = proc.midiFor (what);
    return mb.getSize() > 0 && f.replaceWithData (mb.getData(), mb.getSize()) ? f : juce::File();
}

juce::WebBrowserComponent::Options NovaFlipEditor::createWebOptions()
{
    using Fn = juce::WebBrowserComponent::NativeFunctionCompletion;
    using Args = juce::Array<juce::var>;
    auto options = juce::WebBrowserComponent::Options {};
   #if JUCE_WINDOWS
    options = options.withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
                     .withWinWebView2Options (juce::WebBrowserComponent::Options::WinWebView2 {}
                         .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("NovaFlip")));
   #endif
    return options.withNativeIntegrationEnabled()
        .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
        .withNativeFunction ("ready", [this] (const Args&, Fn done) { pageReady = true; sentState = -1; sentParams = {}; done ({}); })
        .withNativeFunction ("setParam", [this] (const Args& a, Fn done)
        {
            if (a.size() >= 2)
                if (auto* prm = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (a[0].toString())))
                {
                    prm->beginChangeGesture();
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (double) a[1]));
                    prm->endChangeGesture();
                    const bool final = a.size() < 3 || (bool) a[2];      // sliders send final=true on release
                    if (final && kReadParams.contains (a[0].toString())) proc.reanalyse();
                    else if (final && kPartParams.contains (a[0].toString()) && proc.partsWritten()) proc.redoRest();
                    else proc.bump();
                }
            done ({});
        })
        .withNativeFunction ("act", [this] (const Args& a, Fn done)
        {
            const auto what = a.isEmpty() ? juce::String() : a[0].toString();
            const auto arg = a.size() > 1 ? a[1] : juce::var();
            const auto arg2 = a.size() > 2 ? a[2] : juce::var();
            if (what == "write") proc.writeParts();
            else if (what == "redo") proc.redoRest();
            else if (what == "erase") proc.erase();
            else if (what == "tab") proc.setTab ((int) arg);
            else if (what == "preview") proc.setPreview ((bool) arg);
            else if (what == "select") proc.selectVariation ((int) arg, (int) arg2);
            else if (what == "lock") proc.toggleLock ((int) arg, (int) arg2);
            else if (what == "choose")
            {
                chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                               "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf;*.ogg");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) proc.loadFile (fc.getResult()); });
            }
            done ({});
        })
        .withNativeFunction ("dropChunk", [this] (const Args& a, Fn done)
        {
            // name, base64 chunk, index, total
            if (a.size() >= 4)
            {
                if ((int) a[2] == 0) { dropData.reset(); dropName = a[0].toString(); }
                juce::MemoryOutputStream mo (dropData, true);
                juce::Base64::convertFromBase64 (mo, a[1].toString());
                mo.flush();
                if ((int) a[2] == (int) a[3] - 1) { proc.loadBytes (dropName, dropData); dropData.reset(); }
            }
            done ({});
        })
        .withNativeFunction ("jsError", [] (const Args& a, Fn done)
        {
            if (! a.isEmpty()) std::cerr << "[NovaFlip][JS] " << a[0].toString() << std::endl;
            done ({});
        });
}

std::optional<juce::WebBrowserComponent::Resource> NovaFlipEditor::getResource (const juce::String& url)
{
    auto make = [] (const char* data, int size, const char* mime)
    {
        std::vector<std::byte> bytes ((size_t) size);
        std::memcpy (bytes.data(), data, (size_t) size);
        return juce::WebBrowserComponent::Resource { std::move (bytes), juce::String (mime) };
    };
    const auto root = juce::WebBrowserComponent::getResourceProviderRoot();
    auto path = (url.startsWith (root) ? url.substring (root.length()) : url).upToFirstOccurrenceOf ("?", false, false).toLowerCase();
    if (! path.startsWithChar ('/')) path = "/" + path;
    if (path == "/") path = "/index.html";
    if (path.endsWith ("/js/juce/index.js")) return make (nova_flip_BinaryData::index_js2, nova_flip_BinaryData::index_js2Size, "text/javascript");
    if (path.endsWith ("/js/juce/check_native_interop.js")) return make (nova_flip_BinaryData::check_native_interop_js, nova_flip_BinaryData::check_native_interop_jsSize, "text/javascript");
    if (path.endsWith ("/js/index.js")) return make (nova_flip_BinaryData::index_js, nova_flip_BinaryData::index_jsSize, "text/javascript");
    if (path.endsWith ("/index.html")) return make (nova_flip_BinaryData::index_html, nova_flip_BinaryData::index_htmlSize, "text/html");
    return std::nullopt;
}
