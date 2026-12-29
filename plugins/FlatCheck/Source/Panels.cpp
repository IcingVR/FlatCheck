#include "Panels.h"

static juce::String withCommas (int n)
{
    auto s = juce::String (n);
    for (int i = s.length() - 3; i > 0; i -= 3) s = s.substring (0, i) + "," + s.substring (i);
    return s;
}

Panel::Panel (FlatCheckProcessor& p) : processor (p), rule (look::wavyAcross (56, 2))
{
    setOpaque (true);
    setSize (820, 600);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    done.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (done);
}

void Panel::style (const look::Theme& t, juce::Colour a)
{
    theme = t; accent = a;
    done.style (t, a);
    repaint();
}

void Panel::paint (juce::Graphics& g)
{
    g.fillAll (theme.bg);
    look::stroke (g, rule, theme.fg, 1.9f);
    if (heading.isNotEmpty()) look::text (g, heading, { 22, 0, 500, 56 }, theme.fg, 25, true);
}

bool Panel::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey) return false;
    if (onClose) onClose();
    return true;
}

static void styleEditor (juce::TextEditor& t, const look::Theme& theme, juce::Colour accent, const juce::String& hint)
{
    t.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    t.setColour (juce::TextEditor::highlightColourId, accent);
    t.setColour (juce::TextEditor::highlightedTextColourId, look::ink);
    t.setColour (juce::CaretComponent::caretColourId, theme.fg);
    t.applyColourToAllText (theme.fg, true);
    t.setTextToShowWhenEmpty (hint, theme.soft);
}

//==============================================================================
PickPanel::PickPanel (FlatCheckProcessor& p) : Panel (p)
{
    query.setFont (look::font (25, true));
    query.setTitle ("Search headphones");
    query.setSelectAllWhenFocused (true);
    query.setIndents (0, 0);
    query.setBorder ({});
    query.setJustification (juce::Justification::centredLeft);
    query.addListener (this);
    addAndMakeVisible (query);

    for (auto* n : { "all", "in-ear", "over-ear", "earbud", "saved" })
    {
        auto* b = tabs.add (new InkButton (n));
        b->isPatch = true;
        b->onClick = [this, b] { tab = b->getButtonText(); fill(); };
        addAndMakeVisible (b);
    }
    list.setRowHeight (43);
    list.setTitle ("Headphones");
    addAndMakeVisible (list);
    shown = processor.data->search ({});
}

void PickPanel::style (const look::Theme& t, juce::Colour a)
{
    Panel::style (t, a);
    for (auto* b : tabs) b->style (t, a);
    styleEditor (query, t, a, "Search headphones");
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
}

void PickPanel::opened()
{
    const auto s = processor.snapshot();
    currentName = s.eq != nullptr && ! s.eq->imported ? s.eq->name : juce::String();
    currentProfile = 0;
    if (const int m = processor.data->find (currentName); m >= 0)
    {
        const auto& all = processor.data->models[(size_t) m].profiles;
        // Compare the EQ too: one headphone has two versions from the same person. The source
        // alone is good enough if a later headphone list changes the numbers.
        for (const bool exact : { false, true })
            for (int i = (int) all.size(); --i >= 0;)
                if (processor.data->sources[(size_t) all[(size_t) i].source].fullName() == s.eq->source && (! exact || all[(size_t) i].bands == s.eq->bands))
                    currentProfile = i;
    }
    fill();
}

void PickPanel::resized()
{
    Panel::resized();
    query.setBounds (22, 6, 700, 44);
    int x = 16;
    for (auto* b : tabs) { b->setBounds (x, 67, b->idealWidth(), 32); x += b->getWidth() + 6; }
    list.setBounds (22, 107, 790, 493);
}

void PickPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    look::text (g, withCommas ((int) shown.size()) + " headphones", { 500, 67, 298, 32 }, theme.soft, 13, false, juce::Justification::centredRight);
    if (rows.empty())
        look::text (g, tab == "saved" && query.isEmpty() ? "Nothing saved yet. Hit save next to any headphone."
                                                         : "No match. Try just the model, like HD 560S.", { 22, 118, 760, 28 }, theme.fg, 16);
}

void PickPanel::fill()
{
    const auto& d = *processor.data;
    shown = d.search (query.getText());
    if (tab == "saved")
    {
        const auto saved = processor.prefs->savedHeadphones();
        std::erase_if (shown, [&] (int m) { return ! saved.contains (d.models[(size_t) m].name); });
    }
    else if (tab != "all")
        std::erase_if (shown, [&] (int m) { return flat::formName (d.sources[(size_t) d.models[(size_t) m].profiles[0].source].form) != tab; });

    for (auto* b : tabs) b->setToggleState (b->getButtonText() == tab, juce::dontSendNotification);
    openModel = -1;
    rebuildRows();
    list.scrollToEnsureRowIsOnscreen (0);
    list.deselectAllRows();
}

void PickPanel::rebuildRows()
{
    rows.clear();
    for (int m : shown)
    {
        rows.push_back ({ m, -1 });
        if (m == openModel)
            for (int i = 0; i < (int) processor.data->models[(size_t) m].profiles.size(); ++i) rows.push_back ({ m, i });
    }
    list.updateContent();
    list.repaint();
    repaint();
}

juce::String PickPanel::getNameForRow (int row)
{
    return juce::isPositiveAndBelow (row, rows.size()) ? processor.data->models[(size_t) rows[(size_t) row].model].name : juce::String();
}

// Right-hand columns, measured from the left edge of the list.
static constexpr int saveX = 716, versionsX = 616, nameEnd = 604;

void PickPanel::paintListBoxItem (int row, juce::Graphics& g, int, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    const auto& r = rows[(size_t) row];
    const auto& m = processor.data->models[(size_t) r.model];
    const int activeProfile = activeVersion (r.model);
    const bool now = activeProfile >= 0;
    // The headphone itself shows the version that is on, or else the recommended one.
    const auto& p = m.profiles[(size_t) (r.profile >= 0 ? r.profile : now ? activeProfile : 0)];
    const auto& s = processor.data->sources[(size_t) p.source];
    const float high = (float) h - 1.5f;

    if (r.profile >= 0)
    {
        const bool active = r.profile == activeProfile;
        look::text (g, s.fullName() + (active ? " (on now)" : ""), { 26, 0, 380, high }, theme.fg, 14, active);
        look::text (g, r.profile == 0 ? "recommended" : flat::formName (s.form), { 416, 0, 188, high }, theme.soft, 13, false, juce::Justification::centredRight);
    }
    else
    {
        const auto about = flat::formName (s.form) + ", " + s.name;
        const float aboutWidth = look::textWidth (about, 13) + 4;
        look::text (g, m.name + (now ? " (on now)" : ""), { 0, 0, (float) nameEnd - aboutWidth - 16, high }, theme.fg, 16, now);
        look::text (g, about, { (float) nameEnd - aboutWidth, 0, aboutWidth, high }, theme.soft, 13, false, juce::Justification::centredRight);
        if (m.profiles.size() > 1)
            look::text (g, juce::String (m.profiles.size()) + " versions", { (float) versionsX, 0, 90, high }, theme.fg, 13, r.model == openModel, juce::Justification::centredRight);
        const bool saved = processor.prefs->isSaved (m.name);
        look::text (g, saved ? "saved" : "save", { (float) saveX, 0, 58, high }, theme.fg, 14, saved, juce::Justification::centredRight);
    }
    g.setColour (theme.dim);
    g.fillRect (0.0f, high, 776.0f, 1.5f);
    if (selected && list.hasKeyboardFocus (true))
    {
        g.setColour (theme.fg);
        g.drawRect (0, 0, 776, h - 2, 2);
    }
}

void PickPanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    const auto r = rows[(size_t) row];
    const bool several = processor.data->models[(size_t) r.model].profiles.size() > 1;
    if (r.profile < 0 && e.x >= saveX)
    {
        processor.prefs->toggleSaved (processor.data->models[(size_t) r.model].name);
        list.repaintRow (row);
    }
    else if (r.profile < 0 && e.x >= versionsX && several) toggleVersions (row);
    else choose (row);
}

void PickPanel::toggleVersions (int row)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    const int m = rows[(size_t) row].model;
    openModel = openModel == m ? -1 : m;
    rebuildRows();
}

void PickPanel::choose (int row)
{
    if (! juce::isPositiveAndBelow (row, rows.size())) return;
    const auto r = rows[(size_t) row];
    processor.chooseHeadphone (r.model, std::max (0, r.profile));
    if (onClose) onClose();
}

bool PickPanel::keyPressed (const juce::KeyPress& k)
{
    const int row = list.getSelectedRow();
    if (list.hasKeyboardFocus (true) && row >= 0)
    {
        if (k == juce::KeyPress::rightKey || k == juce::KeyPress::leftKey)
        {
            if (rows[(size_t) row].profile < 0) toggleVersions (row);
            return true;
        }
        if (k.getTextCharacter() == 's' && rows[(size_t) row].profile < 0)
        {
            processor.prefs->toggleSaved (processor.data->models[(size_t) rows[(size_t) row].model].name);
            list.repaintRow (row);
            return true;
        }
    }
    if (k == juce::KeyPress::downKey && query.hasKeyboardFocus (true) && ! rows.empty())
    {
        list.grabKeyboardFocus();
        list.selectRow (0);
        return true;
    }
    return Panel::keyPressed (k);
}

int PickPanel::stepTarget (int by)
{
    if (const auto text = processor.prefs->get ("saved", {}); text != savedText)
    {
        savedText = text;
        savedModels.clear();
        for (auto& name : processor.prefs->savedHeadphones())
            if (const int m = processor.data->find (name); m >= 0) savedModels.push_back (m);
        std::sort (savedModels.begin(), savedModels.end());
    }
    const int n = (int) savedModels.size();
    if (n == 0) return -1;

    const auto eq = processor.currentEq();
    int at = -1;                                        // an import is never one of them, whatever its name
    for (int i = 0; eq != nullptr && ! eq->imported && i < n; ++i)
        if (processor.data->models[(size_t) savedModels[(size_t) i]].name == eq->name) at = i;
    if (at >= 0 && n == 1) return -1;
    return savedModels[(size_t) (at < 0 ? (by > 0 ? 0 : n - 1) : (at + by + n) % n)];
}

void PickPanel::step (int by)
{
    if (const int m = stepTarget (by); m >= 0) processor.chooseHeadphone (m);
}

//==============================================================================
SettingsPanel::SettingsPanel (FlatCheckProcessor& p) : Panel (p)
{
    heading = "Settings";
    options = { { "Colors", "theme", false, { "dark", "paper" }, "dark", {}, {} },
                { "Window size", "size", false, { "75", "100", "125", "150" }, "100", {}, {} },
                { "Graph range, dB", "range", false, { "6", "12", "18" }, "12", {}, {} },
                { "Dashed line (headphone EQ only)", "orig", false, { "show", "hide" }, "show", {}, {} },
                { "Phase", "phase", true, { "Low delay", "Linear" }, {}, {}, {} },
                { "Extra headroom, dB", "headroom", true, { "0", "1", "3" }, {}, {}, {} },
                { "Phone in mono, Laptop 40% side", "narrow", true, { "yes", "no" }, {}, {}, {} },
                { "Turn off for exports", "exportOff", true, { "yes", "no" }, {}, {}, {} },
                { "Open with my last setup", "keep", false, { "yes", "no" }, "yes", {}, {} } };

    for (size_t i = 0; i < options.size(); ++i)
        for (int k = 0; k < options[i].choices.size(); ++k)
        {
            auto* b = buttons.add (new InkButton (options[i].choices[k]));
            b->isPatch = true;
            b->setTitle (options[i].label + ": " + options[i].choices[k]);
            b->onClick = [this, i, k] { choose (options[i], k); };
            options[i].buttons.push_back (b);
            addAndMakeVisible (b);
        }
    reset.painter = [] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b)
    {
        look::text (g, b.getButtonText(), r, b.theme.fg, 14, true);
        g.setColour (b.theme.fg);
        g.fillRect (r.getX(), r.getCentreY() + 10, r.getWidth() - 2, 1.5f);
    };
    reset.heavy = true;
    reset.onClick = [this] { ask (true); };
    resetNo.onClick = [this] { ask (false); };
    resetYes.onClick = [this]
    {
        processor.resetEverything();
        for (auto& o : options) if (! o.isSound) processor.prefs->set (o.key, o.fallback);
        ask (false);
        refresh();
    };
    resetYes.isPatch = resetNo.isPatch = true;
    resetYes.setToggleState (true, juce::dontSendNotification);
    resetYes.setTitle ("Yes, reset everything");
    resetNo.setTitle ("Cancel, reset nothing");
    addAndMakeVisible (reset);
    addChildComponent (resetYes);
    addChildComponent (resetNo);
}

void SettingsPanel::ask (bool on)
{
    const bool hadFocus = reset.hasKeyboardFocus (false) || resetYes.hasKeyboardFocus (false) || resetNo.hasKeyboardFocus (false);
    asking = on;
    reset.setVisible (! on); resetYes.setVisible (on); resetNo.setVisible (on);
    if (hadFocus) (on ? resetNo : reset).grabKeyboardFocus();
    repaint();
}

bool SettingsPanel::keyPressed (const juce::KeyPress& k)
{
    if (asking && k == juce::KeyPress::escapeKey) { ask (false); return true; }
    return Panel::keyPressed (k);
}

void SettingsPanel::style (const look::Theme& t, juce::Colour a)
{
    Panel::style (t, a);
    for (auto* b : buttons) b->style (t, a);
    for (auto* b : { &reset, &resetYes, &resetNo }) b->style (t, a);
}

juce::String SettingsPanel::valueOf (const Option& o) const
{
    if (! o.isSound) return processor.prefs->get (o.key, o.fallback);
    const int v = juce::roundToInt (processor.param (o.key.toRawUTF8()));
    return o.choices[o.choices[0] == "yes" ? 1 - v : v];
}

void SettingsPanel::choose (const Option& o, int index)
{
    if (o.isSound) processor.setParam (o.key.toRawUTF8(), (float) (o.choices[0] == "yes" ? 1 - index : index));
    else           processor.prefs->set (o.key, o.choices[index]);
    refresh();
}

void SettingsPanel::refresh()
{
    for (auto& o : options)
    {
        const auto v = valueOf (o);
        for (auto* b : o.buttons) b->setToggleState (b->getButtonText() == v, juce::dontSendNotification);
    }
    repaint();
}

void SettingsPanel::resized()
{
    Panel::resized();
    for (size_t i = 0; i < options.size(); ++i)
    {
        auto& o = options[i];
        const bool right = i >= 4 && i < 8;
        o.area = i == 8 ? juce::Rectangle<int> (22, 362, 361, 41) : juce::Rectangle<int> (right ? 437 : 22, 107 + (int) (i % 4) * 42, 361, 41);
        int x = o.area.getRight();
        for (size_t k = o.buttons.size(); k-- > 0;)
        {
            const int w = o.buttons[k]->idealWidth();
            x -= w;
            o.buttons[k]->setBounds (x, o.area.getY() + 5, w, 32);
        }
    }
    reset.setBounds (22, 404, reset.idealWidth(), 40);
    resetYes.setBounds (22, 464, resetYes.idealWidth(), 32);
    resetNo.setBounds (resetYes.getRight() + 8, 464, resetNo.idealWidth(), 32);
}

void SettingsPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    for (auto [title, x, y] : std::initializer_list<std::tuple<const char*, float, float>> { { "Look", 22.f, 81.f }, { "Sound", 437.f, 81.f }, { "Setup", 22.f, 334.f }, { "About", 437.f, 334.f } })
        look::text (g, title, { x, y, 300, 25 }, theme.fg, 18, true);

    for (auto& o : options)
    {
        look::text (g, o.label, o.area.toFloat(), theme.fg, 14);
        g.setColour (theme.dim);
        g.fillRect ((float) o.area.getX(), (float) o.area.getBottom() - .5f, 361.0f, 1.5f);
    }

    const auto lines = [&] (const char* s, float x, float y, float w, float h)
    {
        g.setColour (theme.soft);
        g.setFont (look::font (13));
        g.drawFittedText (s, juce::Rectangle<float> (x, y, w, h).toNearestInt(), juce::Justification::topLeft, 6, 1.0f);
    };
    if (asking)
    {
        look::text (g, "Reset everything?", { 22, 408, 361, 24 }, theme.fg, 16, true);
        look::text (g, "Clears your EQ and every setting. Saved headphones stay.", { 22, 434, 361, 22 }, theme.soft, 13);
    }
    if (processor.param ("exportOff") > .5f)
        lines ("Works when your DAW says it's rendering offline. A real-time export looks like playback, so turn on Unity bypass first.", 437, 281, 361, 38);
    lines ("Headphone list from AutoEq by Jaakko Pasanen, MIT license. Based on Earware by Aila Scott, GPL 3.0. "
           "Built with JUCE. Font: Zen Maru Gothic, OFL. Version " FLATCHECK_VERSION ".", 437, 364, 361, 80);
}

//==============================================================================
UpdatePanel::UpdatePanel (FlatCheckProcessor& p) : Panel (p)
{
    heading = "This project is from FlatCheck 0.1";
    for (auto* b : { &yes, &no }) { b->isPatch = true; addAndMakeVisible (b); }
    yes.setToggleState (true, juce::dontSendNotification);
    yes.onClick = [this] { processor.convertToNew(); if (onClose) onClose(); };
    no.onClick = [this] { if (onClose) onClose(); };
}

void UpdatePanel::style (const look::Theme& t, juce::Colour a)
{
    Panel::style (t, a);
    yes.style (t, a); no.style (t, a);
}

void UpdatePanel::resized()
{
    Panel::resized();
    yes.setBounds (22, 330, yes.idealWidth(), 32);
    no.setBounds (yes.getRight() + 14, 330, no.idealWidth(), 32);
}

void UpdatePanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    look::text (g, "It plays exactly the way it did, and saving keeps it that way.", { 22, 80, 776, 24 }, theme.fg, 16);
    look::text (g, "If you update it:", { 22, 124, 776, 24 }, theme.fg, 16, true);
    float y = 154;
    for (auto& l : lines) { look::text (g, l, { 22, y, 776, 24 }, theme.fg, 15); y += 27; }
    look::text (g, "To go back afterwards, reopen the project without saving.", { 22, 380, 776, 22 }, theme.soft, 13);
}

//==============================================================================
ImportPanel::ImportPanel (FlatCheckProcessor& p) : Panel (p)
{
    heading = "Import EQ";
    text.setMultiLine (true);
    text.setReturnKeyStartsNewLine (true);
    text.setFont (look::font (14));
    text.setLineSpacing (1.15f);
    text.setIndents (16, 16);
    text.setTitle ("EQ text");
    text.onEscapeKey = [this] { if (onClose) onClose(); };
    text.onTextChange = [this] { repaint (text.getBounds()); };
    addAndMakeVisible (text);

    for (auto* b : { &use, &chooseFile, &another }) { b->isPatch = true; addAndMakeVisible (b); }
    use.setToggleState (true, juce::dontSendNotification);
    use.onClick = [this] { load (text.getText(), "Imported EQ"); };
    another.onClick = [this] { asking = false; problem.clear(); refresh(); };
    bringBack.isPatch = true;
    bringBack.onClick = [this] { processor.bringBackImport(); if (onClose) onClose(); };
    addChildComponent (bringBack);
    chooseFile.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose an EQ file", juce::File(), "*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<ImportPanel> (this)] (const juce::FileChooser& c)
                              {
                                  if (safe != nullptr && c.getResult() != juce::File()) safe->loadFile (c.getResult());
                              });
    };

    const auto names = FlatCheckProcessor::importTargetNames();
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = targets.add (new InkButton (names[i]));
        b->isPatch = true;
        b->onClick = [this, i] { processor.setImportTarget (i); refresh(); };
        addChildComponent (b);
    }
}

void ImportPanel::style (const look::Theme& t, juce::Colour a)
{
    Panel::style (t, a);
    for (auto* b : { &use, &chooseFile, &another, &bringBack }) b->style (t, a);
    for (auto* b : targets) b->style (t, a);
    styleEditor (text, t, a, {});
}

void ImportPanel::opened()
{
    asking = false;
    problem.clear();
    refresh();
}

void ImportPanel::resized()
{
    Panel::resized();
    text.setBounds (22, 108, 776, problem.isEmpty() ? 430 : 410);
    use.setBounds (22, 550, use.idealWidth(), 32);
    chooseFile.setBounds (use.getRight() + 14, 550, chooseFile.idealWidth(), 32);
    const int left = chooseFile.getRight() + 14;
    bringBack.setBounds (left, 550, std::min (798 - left, bringBack.idealWidth()), 32);
    int x = 22;
    for (auto* b : targets) { b->setBounds (x, 142, b->idealWidth(), 32); x += b->getWidth() + 8; }
    another.setBounds (12, 250, another.idealWidth(), 32);
}

void ImportPanel::refresh()
{
    const auto kept = processor.replacedImport();
    if (kept != nullptr) bringBack.setButtonText ("bring back " + kept->name);
    bringBack.setVisible (kept != nullptr && ! asking);
    resized();
    text.setVisible (! asking); use.setVisible (! asking); chooseFile.setVisible (! asking);
    another.setVisible (asking);
    for (int i = 0; i < targets.size(); ++i)
    {
        targets[i]->setVisible (asking);
        targets[i]->setToggleState (i == processor.importTarget(), juce::dontSendNotification);
    }
    repaint();
}

void ImportPanel::load (const juce::String& contents, const juce::String& name)
{
    problem = processor.importEq (contents, name);
    asking = problem.isEmpty();
    if (! asking) text.setText (contents.substring (0, 20000), false);
    refresh();
}

void ImportPanel::loadFile (const juce::File& f)
{
    if (f.getSize() > 1024 * 1024) { problem = "That file is too big to be an EQ."; asking = false; refresh(); return; }
    load (f.loadFileAsString(), f.getFileNameWithoutExtension().replace (" ParametricEQ", {}));
}

void ImportPanel::paintOverChildren (juce::Graphics& g)
{
    // JUCE's own hint only has room for one line.
    if (asking || ! text.isEmpty()) return;
    float y = 126;
    for (auto* line : { "Preamp: -4.9 dB", "Filter 1: ON LSC Fc 105 Hz Gain 0.1 dB Q 0.70", "Filter 2: ON PK Fc 9538 Hz Gain 4.7 dB Q 0.99" })
    {
        look::text (g, line, { 38, y, 740, 22 }, theme.soft, 14);
        y += 22.4f;
    }
}

void ImportPanel::paint (juce::Graphics& g)
{
    Panel::paint (g);
    if (asking)
    {
        const auto s = processor.snapshot();
        const auto name = s.eq != nullptr ? s.eq->name : juce::String();
        look::text (g, name + " is on, " + juce::String (s.eq != nullptr ? (int) s.eq->bands.size() : 0) + (s.eq != nullptr && s.eq->bands.size() == 1 ? " filter." : " filters."), { 22, 74, 776, 24 }, theme.fg, 16, true);
        look::text (g, "What was this EQ aimed at?", { 22, 108, 776, 24 }, theme.fg, 16);
        look::text (g, processor.importTarget() == 0 ? "Without that, Aim for stays on the EQ as it is."
                                                     : "Now Less bass and Flat bass know how much bass to take out.", { 22, 190, 776, 22 }, theme.soft, 13);

        // What happened to the file, line by line.
        const auto& r = processor.lastImport;
        const auto own = flat::finishImpulse (flat::SoundCurve (s.eq, s.settings, *processor.data), s.match, 48000).gain.total();
        juce::StringArray notes;
        notes.add (r.hasPreamp ? "The file's preamp, " + juce::String (r.preamp, 1) + " dB, isn't used. FlatCheck works out its own from the finished EQ."
                               : juce::String ("The file has no preamp. FlatCheck works out its own from the finished EQ."));
        notes.add ("With your current settings that is " + juce::String (std::abs (own) < .05 ? 0.0 : own, 1) + " dB.");
        if (r.switchedOff > 0) notes.add (juce::String (r.switchedOff) + (r.switchedOff == 1 ? " filter was" : " filters were") + " switched off in the file and left out.");
        notes.add ("One file can have up to " + juce::String (flat::ImportResult::mostFilters) + " filters.");
        float y = 306;
        for (auto& line : notes) { look::text (g, line, { 22, y, 776, 22 }, theme.fg, 14); y += 24; }
        return;
    }
    look::text (g, "Paste a ParametricEQ file from AutoEq, or drop one on the window.", { 22, 76, 776, 20 }, theme.fg, 14);
    if (problem.isNotEmpty())
        look::text (g, problem + " Your current EQ is still on.", { 22, 522, 776, 22 }, theme.fg, 14, true);
}