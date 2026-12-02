// Opens the real Nova Console editor (web UI) in a window, turns controls through the page's
// own setParam() (the same path a mouse drag takes), and checks the audio engine's parameters
// actually changed - including the five EQ bands. Also checks saved values reach the UI.
#include "../Source/PluginProcessor.h"
#include <iostream>

static int failures = 0;
static void check (bool ok, const juce::String& what) { std::cout << (ok ? "  PASS  " : "  FAIL  ") << what << std::endl; if (! ok) ++failures; }
static float val (NovaConsoleAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

static juce::WebBrowserComponent* findWeb (juce::Component& c)
{
    if (auto* w = dynamic_cast<juce::WebBrowserComponent*> (&c)) return w;
    for (auto* ch : c.getChildren()) if (auto* w = findWeb (*ch)) return w;
    return nullptr;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui;
    auto proc = std::make_unique<NovaConsoleAudioProcessor>();
    auto& P = *proc;
    P.setPlayConfigDetails (2, 2, 48000, 512);
    P.prepareToPlay (48000, 512);
    // a "saved session" value the UI must pick up
    if (auto* prm = P.apvts.getParameter ("eq_air")) prm->setValueNotifyingHost (prm->convertTo0to1 (3.5f));

    std::unique_ptr<juce::AudioProcessorEditor> ed (P.createEditor());
    auto win = std::make_unique<juce::DocumentWindow> ("Nova Console bridge test", juce::Colours::black, 0);
    win->setContentNonOwned (ed.get(), true);
    win->setVisible (true);
    auto* web = findWeb (*ed);
    std::cout << "editor created" << std::endl;
    check (web != nullptr, "editor has the web view");
    if (web == nullptr) return 1;

    struct T { const char* id; float v; };
    static const T tests[] { { "eq_high", 7.5f }, { "eq_high_freq", 9000.f }, { "eq_high_mid", -4.f }, { "eq_low_mid_freq", 600.f },
                             { "eq_low", 5.f }, { "eq_air_q", 1.1f }, { "comp_threshold", -24.f }, { "drive", 70.f },
                             { "console_mode", 3.f }, { "eq_low_mode", 1.f }, { "gate_on", 1.f } };
    auto uiAir = std::make_shared<juce::String>();

    juce::Timer::callAfterDelay (9000, [web, uiAir]       // page + images loaded
    {
        web->evaluateJavascript ("String(values.eq_air)", [uiAir] (juce::WebBrowserComponent::EvaluationResult r) { if (auto* v = r.getResult()) *uiAir = v->toString(); });
    });
    juce::Timer::callAfterDelay (10000, [web, uiAir]
    {
        check (std::abs (uiAir->getFloatValue() - 3.5f) < 0.05f, "saved EQ value shows in the UI (AIR gain " + *uiAir + " dB)");
        juce::String js;
        for (auto& t : tests) js << "setParam('" << t.id << "'," << t.v << ");";
        web->evaluateJavascript (js);
    });
    juce::Timer::callAfterDelay (11500, [&P, web]
    {
        for (auto& t : tests)
        {
            const float got = val (P, t.id);
            check (std::abs (got - t.v) <= std::max (0.02f, std::abs (t.v) * 0.01f), juce::String (t.id) + " -> " + juce::String (got, 2) + " (asked " + juce::String (t.v, 2) + ")");
        }
        web->evaluateJavascript ("applyPreset(PRESETS.findIndex(p=>p.name.startsWith('Kick')))");
    });
    juce::Timer::callAfterDelay (13000, [&P]
    {
        check (std::abs (val (P, "eq_low_freq") - 60.f) < 0.5f && val (P, "gate_on") > 0.5f,
               "Kick preset reaches the engine (LF " + juce::String (val (P, "eq_low_freq"), 1) + " Hz, gate " + (val (P, "gate_on") > 0.5f ? "on" : "off") + ")");
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });
    juce::MessageManager::getInstance()->runDispatchLoop();

    win->clearContentComponent();
    ed.reset(); win.reset();
    std::cout << (failures ? "\nFAILURES: " + juce::String (failures) : juce::String ("\nall passed")) << "\n";
    return failures ? 1 : 0;
}
