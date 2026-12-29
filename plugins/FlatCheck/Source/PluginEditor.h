#pragma once

#include "GraphView.h"
#include "Panels.h"

/** The approved 820 x 600 page. The window only scales it. */
class MainPage : public juce::Component, private juce::ChangeListener
{
public:
    explicit MainPage (FlatCheckProcessor&);
    ~MainPage() override;

    /** Called at most 60 times a second. Does nothing unless something changed. */
    void frame (double seconds);
    void refresh();
    void openPanel (Panel&);
    void closePanels();
    std::function<void()> onSizeSetting;

    PickPanel pick;
    SettingsPanel settings;
    ImportPanel import;
    GraphView graph;
    int refreshes = 0;                                  // counted by the tests

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { prefsChanged = true; if (onSizeSetting) onSizeSetting(); }
    void chooseAim();
    void layout();

    struct Page : juce::Component
    {
        explicit Page (MainPage& m) : owner (m) {}
        void paint (juce::Graphics& g) override         { owner.paintPage (g); }
        MainPage& owner;
    };
    void paintPage (juce::Graphics&);

    FlatCheckProcessor& processor;
    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    look::Style menuStyle;
    juce::TooltipWindow* tips = nullptr;

    Page page { *this };
    InkButton brand, source, name, back { "back" }, next { "next" }, import_ { "import EQ" }, settings_ { "settings" }, aim, mix { "Mix" }, estimate, phase, exportOff, bypass;
    juce::OwnedArray<InkButton> previews;
    Knob amount, bass, treble;
    Meter meter;
    juce::Path leftWall, rightWall, topWave, floorShape;

    FlatCheckProcessor::Snapshot now;
    juce::String preamp { "0.0 dB" }, bassWords, trebleWords;
    uint32_t seen = 0;
    bool first = true, prefsChanged = false, unsaved = false;
    double sinceChange = 0;
    Panel* open = nullptr;
    juce::Component::SafePointer<juce::Component> cameFrom;
};

class FlatCheckEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    explicit FlatCheckEditor (FlatCheckProcessor&);
    ~FlatCheckEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override             { g.fillAll (look::ink); }

    bool isInterestedInFileDrag (const juce::StringArray& f) override   { return f.size() == 1 && f[0].endsWithIgnoreCase (".txt"); }
    void filesDropped (const juce::StringArray&, int, int) override;

    MainPage main;

private:
    void applySizeSetting();
    FlatCheckProcessor& processor;
    juce::VBlankAttachment screen;
    double last = 0, due = 0;
    juce::String sizeShown;
    bool sizing = false;
};