#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"

class NovaStutterAudioProcessorEditor : public juce::AudioProcessorEditor,
                                      private juce::Timer
{
public:
    explicit NovaStutterAudioProcessorEditor (NovaStutterAudioProcessor&);
    ~NovaStutterAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    juce::var buildState();
    juce::var exportAndDrag();   // writes the WAV to ~/Music/Nova Swell and starts an OS drag

    NovaStutterAudioProcessor& processorRef;
    std::unique_ptr<juce::FileChooser> chooser;

    struct SinglePageBrowser : juce::WebBrowserComponent
    {
        using WebBrowserComponent::WebBrowserComponent;
        bool pageAboutToLoad (const juce::String& newURL) override { return newURL.startsWith (getResourceProviderRoot()); }
    };
    std::unique_ptr<SinglePageBrowser> webView;

    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url);
    juce::WebBrowserComponent::Options createWebOptions();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NovaStutterAudioProcessorEditor)
};
