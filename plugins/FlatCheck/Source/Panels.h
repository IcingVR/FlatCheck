#pragma once

// FlatCheck - the three full-page panels: headphones, settings, import.

#include "Widgets.h"

/** Shared top line: something on the left, "done" on the right, a wavy rule below. */
class Panel : public juce::Component
{
public:
    explicit Panel (FlatCheckProcessor&);
    std::function<void()> onClose;
    virtual void style (const look::Theme&, juce::Colour accent);
    virtual void opened()                               {}
    virtual juce::Component& firstFocus()               { return done; }
    void resized() override                             { done.setBounds (800 - done.idealWidth(), 8, done.idealWidth(), 40); }
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

protected:
    FlatCheckProcessor& processor;
    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    juce::String heading;
    InkButton done { "done" };
    juce::Path rule;
};

class PickPanel : public Panel, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    explicit PickPanel (FlatCheckProcessor&);
    void style (const look::Theme&, juce::Colour) override;
    void opened() override;
    juce::Component& firstFocus() override              { return query; }
    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** For back and next: walks through the saved headphones, in list order. */
    void step (int by);
    bool canStep()                                      { return stepTarget (1) >= 0; }
    void search (const juce::String& s)                 { query.setText (s, false); fill(); }
    void showVersions (int row)                         { toggleVersions (row); }
    /** Which version of this headphone was on when the list opened, -1 if it was another one. */
    int activeVersion (int model) const                 { return processor.data->models[(size_t) model].name == currentName ? currentProfile : -1; }

private:
    struct Row { int model, profile; };                 // profile -1 is the headphone itself
    int getNumRows() override                           { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override            { choose (row); }
    juce::String getNameForRow (int) override;
    void textEditorTextChanged (juce::TextEditor&) override     { fill(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override { choose (0); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { if (onClose) onClose(); }

    void fill();
    void rebuildRows();
    void choose (int row);
    void toggleVersions (int row);
    int stepTarget (int by);                            // -1 if there is nowhere to go

    juce::TextEditor query;
    juce::ListBox list { {}, this };
    juce::OwnedArray<InkButton> tabs;
    juce::String tab { "all" }, currentName, savedText;
    std::vector<int> shown, savedModels;
    int currentProfile = 0;
    std::vector<Row> rows;
    int openModel = -1;
};

class SettingsPanel : public Panel
{
public:
    explicit SettingsPanel (FlatCheckProcessor&);
    void style (const look::Theme&, juce::Colour) override;
    void opened() override                              { ask (false); refresh(); }
    void refresh();
    void resized() override;
    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Option
    {
        juce::String label, key;
        bool isSound;                                   // sound goes in the project, look on the computer
        juce::StringArray choices;
        juce::String fallback;
        juce::Rectangle<int> area;
        std::vector<InkButton*> buttons;
    };
    juce::String valueOf (const Option&) const;
    void choose (const Option&, int index);

    void ask (bool);

    std::vector<Option> options;
    juce::OwnedArray<InkButton> buttons;
    InkButton reset { "Reset everything" }, resetYes { "yes, reset" }, resetNo { "cancel" };
    bool asking = false;
};

/** Shown only for a project from 0.1.x: what would change, then yes or no. */
class UpdatePanel : public Panel
{
public:
    explicit UpdatePanel (FlatCheckProcessor&);
    void style (const look::Theme&, juce::Colour) override;
    void opened() override                              { lines = processor.conversionSummary(); repaint(); }
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::StringArray lines;
    InkButton yes { "update this project" }, no { "keep the old sound" };
};

class ImportPanel : public Panel
{
public:
    explicit ImportPanel (FlatCheckProcessor&);
    void style (const look::Theme&, juce::Colour) override;
    void opened() override;
    juce::Component& firstFocus() override              { return asking ? (juce::Component&) done : text; }
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    /** Loads the text, then asks about the target. On bad text it shows why. */
    void load (const juce::String& contents, const juce::String& name);
    void loadFile (const juce::File&);
    void clear()                                        { text.clear(); }

private:
    void refresh();

    juce::TextEditor text;
    InkButton use { "use this EQ" }, chooseFile { "choose a file" }, another { "import another" }, bringBack;
    juce::OwnedArray<InkButton> targets;
    juce::String problem;
    bool asking = false;
    std::unique_ptr<juce::FileChooser> chooser;
};