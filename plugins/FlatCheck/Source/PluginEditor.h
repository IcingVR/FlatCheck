#pragma once

#include "GraphView.h"
#include "Panels.h"

/** A preview that switches on with a click, or plays only while it's held down. */
class PreviewButton : public InkButton
{
public:
    PreviewButton (FlatCheckProcessor& p, int which, const juce::String& words) : InkButton (words), processor (p), preview (which) {}
    ~PreviewButton() override                           { letGo(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void clicked() override                             { if (! byMouse) processor.setParam ("preview", (float) preview); }     // keyboard and screen readers
    void visibilityChanged() override                   { if (! isShowing()) letGo(); }
    /** Safe to call at any time. Ends a held preview if this button started it. */
    void letGo();
    bool isHolding() const                              { return holding; }
    static constexpr juce::uint32 holdTime = 350;       // ms. Shorter is a click.

private:
    FlatCheckProcessor& processor;
    const int preview;
    bool holding = false, byMouse = false;
    juce::uint32 since = 0;
};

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
    UpdatePanel update;
    GraphView graph;
    int refreshes = 0;                                  // counted by the tests

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { prefsChanged = true; if (onSizeSetting) onSizeSetting(); }
    void refreshStatus (bool force);
    juce::String whyNot (flat::Aim) const;              // empty if this headphone can do it
    bool showing (const char* pref, bool normally) const    { return processor.prefs->get (pref, normally ? "yes" : "no") == "yes"; }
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

    Page page { *this };
    InkButton brand, source, name, back { "back" }, next { "next" }, import_ { "import EQ" }, settings_ { "settings" }, aim, autoEq { "AutoEq" }, mix { "Mix" }, estimate, phase, exportOff;
    InkButton unity { "Unity bypass" }, compare { "Compare dry" }, mono { "Mono" }, details { "why?" }, withGain, old { "from 0.1, sounds like 0.1.  update" };
    std::vector<InkButton*> everyButton;
    juce::OwnedArray<PreviewButton> previews;
    Knob amount, bass, treble;
    WordSlider trebleStrength;
    LevelMeters meters;
    juce::TooltipWindow tips { this, 600 };
    juce::Path leftWall, rightWall, topWave, floorShape;

    FlatCheckProcessor::Snapshot now;
    FlatCheckProcessor::Status status;
    juce::String hearing, hearingGain, reason, aimNote, bassWords, trebleWords;
    std::vector<std::pair<juce::String, juce::String>> breakdown;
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