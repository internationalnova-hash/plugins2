#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

// The page is a WebView; the footer is native because dragging a MIDI file out into the
// DAW has to start from a native view (same as Nova Melody).
class NovaFlipEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NovaFlipEditor (NovaFlipProcessor&);
    ~NovaFlipEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kW = 1180, kPageH = 690, kFootH = 64;
    float scale() const { return (float) getWidth() / (float) kW; }
    juce::File writeTempMidi (int what);

private:
    void timerCallback() override;
    juce::WebBrowserComponent::Options createWebOptions();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    void layoutFooter();

    struct SinglePageBrowser : juce::WebBrowserComponent
    {
        using WebBrowserComponent::WebBrowserComponent;
        bool pageAboutToLoad (const juce::String& u) override { return u.startsWith (getResourceProviderRoot()); }
    };

    struct DragHandle : juce::Component
    {
        DragHandle (NovaFlipEditor& e, int w) : ed (e), what (w) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override { dragging = false; }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        NovaFlipEditor& ed;
        int what;                  // -1 sample notes, 0..5 a part, 99 everything
        juce::String label;
        int count = 0;
        bool dragging = false;
    };

    struct PlayButton : juce::Button
    {
        PlayButton() : juce::Button ("play") {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
        bool playing = false;
    };

    NovaFlipProcessor& proc;
    std::unique_ptr<SinglePageBrowser> webView;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::MemoryBlock dropData;
    juce::String dropName;
    int sentState = -1;
    juce::String sentParams;
    bool pageReady = false;

    PlayButton playBtn;
    juce::ComboBox soundBox;
    std::unique_ptr<juce::ComboBoxParameterAttachment> soundAttach;
    std::vector<std::unique_ptr<DragHandle>> handles;
    std::unique_ptr<juce::LookAndFeel_V4> lnf;
    juce::String footerKey;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaFlipEditor)
};
