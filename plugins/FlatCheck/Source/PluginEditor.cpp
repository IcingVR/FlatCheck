#include "PluginEditor.h"

using namespace flat;

static const char* const previewNames[] = { "No preview", "Phone", "Car", "Laptop", "Earbuds" };

MainPage::MainPage (FlatCheckProcessor& p)
    : pick (p), settings (p), import (p), processor (p),
      amount (p, "amount", "Correction amount", true), bass (p, "bass", "Bass", false), treble (p, "treble", "Treble", false)
{
    setSize (820, 600);
    setOpaque (true);
    setLookAndFeel (&menuStyle);
    setWantsKeyboardFocus (false);

    page.setSize (820, 600);
    page.setOpaque (true);
    page.setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible (page);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &graph, &name, &back, &next, &import_, &settings_, &aim, &bass, &treble, &mix, &amount, &estimate, &meter, &phase, &exportOff, &bypass })
        page.addAndMakeVisible (c);

    brand.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&) { look::text (g, "FlatCheck", r, theme.fg, 15, true, juce::Justification::centredRight); };
    brand.setInterceptsMouseClicks (false, false);
    brand.setWantsKeyboardFocus (false);
    brand.setBounds (698, 0, 100, 40);
    page.addAndMakeVisible (brand);

    source.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b) { look::text (g, b.getButtonText(), r, theme.soft, 13); };
    source.setInterceptsMouseClicks (false, false);
    source.setWantsKeyboardFocus (false);
    source.setBounds (22, 35, 630, 17);
    page.addAndMakeVisible (source);

    for (Panel* q : std::initializer_list<Panel*> { &pick, &settings, &import })
    {
        addChildComponent (q);
        q->onClose = [this] { closePanels(); };
    }

    // The parts of the page that never move.
    leftWall = look::wavyDown (231, 267, 537, 1);
    rightWall = look::wavyDown (589, 267, 537, 2);
    topWave = look::wavyAcross (56, 1);
    for (float y = 267; y <= 537; y += 9)
    {
        const juce::Point<float> q (231 + look::wobble (y * 1.6f, 1), y);
        if (y == 267) floorShape.startNewSubPath (q); else floorShape.lineTo (q);
    }
    for (float y = 537; y >= 267; y -= 9) floorShape.lineTo (589 + look::wobble (y * 1.6f, 2), y);
    floorShape.closeSubPath();

    name.size = 25; name.heavy = true;
    name.setTitle ("Choose headphones");
    name.onClick = [this] { cameFrom = &name; openPanel (pick); };
    back.onClick = [this] { pick.step (-1); };
    next.onClick = [this] { pick.step (1); };
    import_.onClick = [this] { cameFrom = &import_; openPanel (import); };
    settings_.onClick = [this] { cameFrom = &settings_; openPanel (settings); };

    aim.setTitle ("Aim for");
    aim.onClick = [this] { chooseAim(); };
    aim.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b)
    {
        const auto c = theme.fg.withAlpha (now.settings.mix ? .35f : 1.0f);
        look::text (g, b.getButtonText(), r.withTrimmedLeft (4).withTrimmedRight (18), c, 17, true);
        juce::Path arrow;
        arrow.startNewSubPath (r.getRight() - 14, r.getCentreY() - 2);
        arrow.lineTo (r.getRight() - 9, r.getCentreY() + 3.5f);
        arrow.lineTo (r.getRight() - 4, r.getCentreY() - 2.5f);
        look::stroke (g, arrow, c, 2);
    };

    mix.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b)
    {
        // Filled when on, only an outline when off, and it says which in words too.
        const bool on = now.settings.mix;
        const auto shape = look::patch (r.reduced (1.5f));
        if (on) { g.setColour (accent); g.fillPath (shape); }
        look::stroke (g, shape, on ? look::ink : theme.fg, 1.8f);
        look::text (g, b.getButtonText(), r, on ? look::ink : theme.fg, 17, true, juce::Justification::centred);
    };
    mix.onClick = [this] { processor.setMix (! now.settings.mix); };
    estimate.onClick = [this] { processor.setEstimateBass (! now.settings.estimateBass); };
    estimate.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&)
    {
        look::text (g, "target unknown, bass estimated", r.withTrimmedRight (30), theme.soft, 13);
        look::text (g, now.settings.estimateBass ? "on" : "off", r, theme.fg, 13, true, juce::Justification::centredRight);
    };

    const auto rowOf = [this] (const char* label, auto value)
    {
        return [this, label, value] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&)
        {
            look::text (g, label, r, theme.fg, 14);
            look::text (g, value(), r, theme.fg, 14, true, juce::Justification::centredRight);
        };
    };
    phase.painter = rowOf ("Phase", [this] { return juce::String (processor.param ("phase") > .5f ? "Linear" : "Low delay"); });
    phase.onClick = [this] { processor.setParam ("phase", processor.param ("phase") > .5f ? 0.0f : 1.0f); };
    exportOff.painter = rowOf ("Turn off for exports", [this] { return juce::String (processor.param ("exportOff") > .5f ? "yes" : "no"); });
    exportOff.onClick = [this] { processor.setParam ("exportOff", processor.param ("exportOff") > .5f ? 0.0f : 1.0f); };
    exportOff.setTooltip ("Real-time exports can't be detected. For those, hit Bypass by hand.");

    bypass.onClick = [this] { processor.setParam ("bypass", now.compare ? 0.0f : 1.0f); };
    bypass.painter = [this] (juce::Graphics& g, juce::Rectangle<float>, InkButton&)
    {
        juce::Path shape;
        shape.startNewSubPath (0, 2);
        shape.cubicTo (60, 0, 130, 5, 188, 2);
        shape.lineTo (190, 64); shape.lineTo (0, 64);
        shape.closeSubPath();
        g.setColour (now.compare ? look::cream : juce::Colour (0xfff3c03c));
        g.fillPath (shape);
        if (theme.paper) look::stroke (g, shape, look::ink, 2.2f);
        look::text (g, now.compare ? "Bypassed" : "Bypass", { 22, 0, 166, 64 }, look::ink, 23, true);
    };

    for (int i = 0; i < 5; ++i)
    {
        auto* b = previews.add (new InkButton (previewNames[i]));
        b->onClick = [this, i] { processor.setParam ("preview", (float) i); };
        b->painter = [this, i] (juce::Graphics& g, juce::Rectangle<float>, InkButton& self)
        {
            const bool on = (int) now.settings.preview == i;
            juce::Path shape, edge;
            if (on) { shape.startNewSubPath (1, 2);  shape.cubicTo (40, 0, 90, 5, 126, 2); }
            else    { shape.startNewSubPath (0, 51); shape.cubicTo (40, 48, 90, 53, 126, 50); }
            shape.lineTo (126, 64); shape.lineTo (0, 64);
            shape.closeSubPath();
            g.setColour (i > 0 ? look::accent (i) : on ? (theme.paper ? look::grey : look::cream) : theme.dim);
            g.fillPath (shape);
            // the HTML counts the bypass button first, so odd ones start at 2
            edge.startNewSubPath ((float) ((i + 1) % 2), 2);
            edge.cubicTo (-1, 20, 3, 42, 0, 64);
            look::stroke (g, edge, theme.fg, 1.8f);
            look::text (g, self.getButtonText(), { 16, 0, 110, on ? 64.0f : 54.0f }, on ? look::ink : theme.fg, 15, on);
        };
        page.addAndMakeVisible (b);
    }

    layout();
    processor.prefs->addChangeListener (this);
    refresh();
}

MainPage::~MainPage()
{
    processor.prefs->removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void MainPage::layout()
{
    graph.setBounds (0, 0, 820, 270);
    aim.setBounds (18, 300, 196, 32);
    bass.setBounds (18, 352, 100, 100);
    treble.setBounds (118, 402, 100, 100);
    amount.setBounds (288, 281, 244, 244);
    mix.setBounds (581 - 84, 274, 84, 38);
    meter.setBounds (608, 368, 192, 44);
    phase.setBounds (608, 446, 192, 38);
    exportOff.setBounds (608, 484, 192, 38);
    bypass.setBounds (0, 536, 190, 64);
    for (int i = 0; i < 5; ++i) previews[i]->setBounds (190 + 126 * i, 536, 126, 64);
    estimate.setBounds (798 - 232, 62, 232, 22);
    for (auto* b : { &back, &next, &import_, &settings_ }) b->setSize (b->idealWidth(), 40);
}

void MainPage::frame (double seconds)
{
    meter.update (processor.monitorOut.takeLive (0), seconds);

    if (seen != processor.changeCount() || prefsChanged)
    {
        refresh();
        unsaved = true;
        sinceChange = 0;
    }
    else if (unsaved && (sinceChange += seconds) > 1.0)
    {
        unsaved = false;                                // things have settled, remember them for next time
        processor.rememberSetup();
    }
}

void MainPage::refresh()
{
    ++refreshes;
    seen = processor.changeCount();
    prefsChanged = false;
    auto s = processor.snapshot();
    const auto t = look::Theme::make (processor.prefs->get ("theme", "dark") == "paper");
    const auto a = look::accent ((int) s.settings.preview);
    const bool newLook = first || t.paper != theme.paper || a != accent;
    struct { bool bypassed; } dummy; (void) dummy; const bool mixChanged = first || s.settings.mix != now.settings.mix;
    const bool previewChanged = first || s.settings.preview != now.settings.preview, bypassChanged = first || s.compare != now.compare;
    now = s;
    theme = t; accent = a;

    // One curve for the graph, strips and preamp.
    const SoundCurve curve (s.eq, s.settings, *processor.data);
    graph.setLook (theme, accent, juce::jlimit (6, 18, processor.prefs->get ("range", "12").getIntValue()), processor.prefs->get ("orig", "show") == "show");
    graph.setSound (curve, s.compare);

    const bool unknown = s.settings.mix && s.eq != nullptr && ! s.eq->target.isKnown() && ! s.compare;
    estimate.setVisible (unknown);
    estimate.setTitle ("Target unknown, bass estimated: " + juce::String (s.settings.estimateBass ? "on" : "off"));
    estimate.repaint();
    graph.setNotice (s.compare ? "bypassed" : unknown || s.settings.preview == Preview::none ? juce::String()
                                             : juce::String (previewNames[(int) s.settings.preview]) + " preview is on");

    const auto title = s.eq != nullptr ? s.eq->name : juce::String ("Choose headphones");
    if (first || title != name.getButtonText())
    {
        name.setButtonText (title);
        name.setBounds (22, 4, std::min (350, name.idealWidth()), 32);
        int x = name.getRight() + 18;
        for (auto* b : { &back, &next, &import_, &settings_ }) { b->setTopLeftPosition (x, 0); x += b->getWidth() + 18; }
    }

    const auto aimName = processor.apvts.getParameter ("aim")->getText (processor.apvts.getParameter ("aim")->convertTo0to1 ((float) SoundCurve (s.eq, [&] { auto q = s.settings; q.mix = false; return q; }(), *processor.data).aimInUse()), 40);
    aim.setButtonText (aimName);
    if (mixChanged)
    {
        mix.setButtonText (s.settings.mix ? "Mix on" : "Mix off");
        mix.setTitle (juce::String ("Mix, a version of the headphone EQ for mixing: ") + (s.settings.mix ? "on" : "off"));
        mix.repaint();
    }
    const bool canStep = pick.canStep();
    back.setEnabled (canStep); next.setEnabled (canStep);
    if (mixChanged)
    {
        amount.setAlpha (s.settings.mix ? .35f : 1.0f);
        aim.repaint();
        page.repaint (0, 270, 590, 30);
    }

    amount.refresh(); bass.refresh(); treble.refresh();
    const auto put = [this] (juce::String& words, const juce::String& to, juce::Rectangle<int> area)
    {
        if (words == to) return;
        words = to;
        page.repaint (area);
    };
    const auto signedDb = [] (float v) { return juce::String (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < .05f ? 0.0f : v, 1); };
    put (bassWords, "Bass " + signedDb (processor.param ("bass")), { 18, 455, 100, 24 });
    put (trebleWords, "Treble " + signedDb (processor.param ("treble")), { 118, 505, 112, 24 });
    const double pre = s.compare ? 0.0 : curve.preampDb() + s.match;
    put (preamp, (pre < -.05 ? juce::String (pre, 1) : juce::String ("0.0")) + " dB", { 604, 298, 200, 38 });
    source.setButtonText (s.eq == nullptr ? juce::String() : s.eq->imported ? juce::String ("imported EQ")
                                           : s.eq->source.isEmpty() ? juce::String() : "measured by " + s.eq->source);
    phase.repaint(); exportOff.repaint();
    if (bypassChanged) bypass.repaint();
    if (previewChanged) for (auto* b : previews) b->repaint();

    if (newLook)
    {
        menuStyle.theme = theme; menuStyle.accentNow = accent;
        for (auto* b : { &brand, &source, &name, &back, &next, &import_, &settings_, &aim, &mix, &estimate, &phase, &exportOff, &bypass }) b->style (theme, accent);
        for (auto* b : previews) b->style (theme, accent);
        for (auto* k : { &amount, &bass, &treble }) k->style (theme, accent);
        for (Panel* q : std::initializer_list<Panel*> { &pick, &settings, &import }) q->style (theme, accent);
        meter.style (theme);
        repaint();
    }
    if (open == &settings) settings.refresh();
    first = false;
}

void MainPage::paintPage (juce::Graphics& g)
{
    g.fillAll (theme.bg);
    if (theme.paper) { g.setColour (look::grey); g.fillPath (floorShape); }
    look::stroke (g, leftWall, theme.fg, 1.9f);
    look::stroke (g, rightWall, theme.fg, 1.9f);

    const auto faded = theme.fg.withAlpha (now.settings.mix ? .35f : 1.0f);
    look::text (g, "Aim for", { 22, 282, 120, 18 }, faded, 13);
    look::text (g, bassWords, { 22, 457, 96, 19 }, theme.fg, 14);
    look::text (g, trebleWords, { 122, 507, 106, 19 }, theme.fg, 14);
    look::text (g, "Amount", { 248, 282, 80, 22 }, faded, 16);
    look::text (g, "Preamp", { 608, 282, 100, 18 }, theme.fg, 13);
    look::text (g, preamp, { 608, 300, 192, 34 }, theme.fg, 25, true);
}

void MainPage::chooseAim()
{
    if (now.settings.mix) return;                       // Mix has its own target, these values just wait
    const auto using_ = (int) SoundCurve (now.eq, now.settings, *processor.data).aimInUse();
    const char* const names[] = { "AutoEq default", "Harman IEM 2019", "Less bass", "Flat bass" };
    juce::PopupMenu m;
    for (int i = 0; i < 4; ++i)
    {
        const bool can = i == 0 || (now.eq != nullptr && now.eq->canAim ((Aim) i));
        if (i == 1 && ! can) continue;                  // only listed for in-ears it's made for
        m.addItem (i + 1, names[i], can, i == using_);
    }
    m.setLookAndFeel (&menuStyle);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (aim).withParentComponent (this).withMinimumWidth (196),
                     [safe = juce::Component::SafePointer<MainPage> (this)] (int r) { if (safe != nullptr && r > 0) safe->processor.setParam ("aim", (float) (r - 1)); });
}

void MainPage::openPanel (Panel& p)
{
    closePanels();
    open = &p;
    page.setVisible (false);                            // nothing behind a panel gets drawn or focused
    p.opened();
    p.setVisible (true);
    p.resized();
    if (p.isShowing()) p.firstFocus().grabKeyboardFocus();
}

void MainPage::closePanels()
{
    if (open == nullptr) return;
    open->setVisible (false);
    open = nullptr;
    page.setVisible (true);
    if (cameFrom != nullptr && cameFrom->isShowing()) cameFrom->grabKeyboardFocus();
}

//==============================================================================
FlatCheckEditor::FlatCheckEditor (FlatCheckProcessor& p)
    : AudioProcessorEditor (p), main (p), processor (p),
      screen (this, [this] (double now)
      {
          // In step with the screen, 60 times a second at most. Keeping a schedule, instead of
          // waiting 1/60 s after each frame, averages 60 on 75, 144 or 165 Hz screens too.
          if (now < due - 0.002) return;
          due = std::max (due + 1.0 / 60.0, now);
          main.frame (juce::jlimit (0.0, 0.25, now - last));
          last = now;
      })
{
    setOpaque (true);
    addAndMakeVisible (main);
    main.onSizeSetting = [this] { applySizeSetting(); };
    setResizable (true, false);
    getConstrainer()->setFixedAspectRatio (820.0 / 600.0);
    getConstrainer()->setSizeLimits (615, 450, 1230, 900);
    applySizeSetting();
}

FlatCheckEditor::~FlatCheckEditor()
{
    processor.rememberSetup();
    processor.prefs->flush();
    processor.editorBeingDeleted (this);
}

void FlatCheckEditor::applySizeSetting()
{
    const auto wanted = processor.prefs->get ("size", "100");
    if (wanted == sizeShown || sizing) return;
    sizeShown = wanted;
    const int percent = juce::jlimit (75, 150, wanted.getIntValue());
    setSize (820 * percent / 100, 600 * percent / 100);
}

void FlatCheckEditor::resized()
{
    main.setTransform (juce::AffineTransform::scale ((float) getWidth() / 820.0f, (float) getHeight() / 600.0f));
}

void FlatCheckEditor::filesDropped (const juce::StringArray& files, int, int)
{
    main.openPanel (main.import);
    main.import.loadFile (juce::File (files[0]));
}

juce::AudioProcessorEditor* FlatCheckProcessor::createEditor()  { return new FlatCheckEditor (*this); }