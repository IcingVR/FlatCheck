#include "PluginEditor.h"

using namespace flat;

static const char* const previewNames[] = { "No preview", "Phone", "Car", "Laptop", "Earbuds" };

void PreviewButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown())
    {
        holding = true;
        since = juce::Time::getMillisecondCounter();
        processor.audition (preview);
    }
    InkButton::mouseDown (e);
}

void PreviewButton::mouseUp (const juce::MouseEvent& e)
{
    // A quick click chooses it. After a hold, or a drag away, everything goes back.
    if (holding && juce::Time::getMillisecondCounter() - since < holdTime && getLocalBounds().contains (e.getPosition()))
        processor.setParam ("preview", (float) preview);
    letGo();
    byMouse = true;                                     // already dealt with, a hold must not turn into a click
    InkButton::mouseUp (e);
    byMouse = false;
}

void PreviewButton::letGo()
{
    if (std::exchange (holding, false)) processor.audition (-1);
}

//==============================================================================
MainPage::MainPage (FlatCheckProcessor& p)
    : pick (p), settings (p), import (p), update (p), processor (p),
      amount (p, "amount", "Correction amount", true), bass (p, "bass", "Bass", false), treble (p, "treble", "Treble", false),
      trebleStrength (p, "trebleStrength", "Above 8 kHz"), meters (p)
{
    setSize (820, 600);
    setOpaque (true);
    setLookAndFeel (&menuStyle);
    setWantsKeyboardFocus (false);

    page.setSize (820, 600);
    page.setOpaque (true);
    page.setFocusContainerType (FocusContainerType::keyboardFocusContainer);
    addAndMakeVisible (page);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &graph, &name, &back, &next, &import_, &settings_, &old, &aim, &estimate, &bass, &treble, &amount, &autoEq, &mix, &trebleStrength, &details, &meters, &phase, &exportOff, &withGain, &unity, &compare })
        page.addAndMakeVisible (c);

    brand.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&) { look::text (g, "FlatCheck", r, theme.fg, 15, true, juce::Justification::centredRight); };
    brand.setInterceptsMouseClicks (false, false);
    brand.setWantsKeyboardFocus (false);
    brand.setBounds (698, 0, 100, 40);
    page.addAndMakeVisible (brand);

    source.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b) { look::text (g, b.getButtonText(), r, theme.soft, 13); };
    source.setInterceptsMouseClicks (false, false);
    source.setWantsKeyboardFocus (false);
    source.setBounds (22, 35, 430, 17);
    page.addAndMakeVisible (source);

    for (Panel* q : std::initializer_list<Panel*> { &pick, &settings, &import, &update })
    {
        addChildComponent (q);
        q->onClose = [this] { closePanels(); };
    }

    // The parts of the page that never move.
    leftWall = look::wavyDown (231, 267, 537, 1);
    rightWall = look::wavyDown (440, 267, 537, 2);
    topWave = look::wavyAcross (56, 1);
    for (float y = 267; y <= 537; y += 9)
    {
        const juce::Point<float> q (231 + look::wobble (y * 1.6f, 1), y);
        if (y == 267) floorShape.startNewSubPath (q); else floorShape.lineTo (q);
    }
    for (float y = 537; y >= 267; y -= 9) floorShape.lineTo (440 + look::wobble (y * 1.6f, 2), y);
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
        const auto c = theme.fg.withAlpha (now.settings.mix ? .35f : 1.0f);      // only the old Mix takes this over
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
        const bool on = processor.mixOn();
        const auto shape = look::patch (r.reduced (1.5f));
        if (on) { g.setColour (accent); g.fillPath (shape); }
        look::stroke (g, shape, on ? look::ink : theme.fg, 1.8f);
        look::text (g, b.getButtonText(), r, on ? look::ink : theme.fg, 16, true, juce::Justification::centred);
    };
    mix.onClick = [this] { processor.setMix (! processor.mixOn()); };
    mix.setTooltip ("A starting point for mixing: Less bass, and half of the correction above 8 kHz. Amount stays yours, and you can change any of it. Off puts back what you had.");
    autoEq.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b)
    {
        look::stroke (g, look::patch (r.reduced (1.5f)), theme.fg, 1.8f);
        look::text (g, b.getButtonText(), r, theme.fg, 16, true, juce::Justification::centred);
    };
    autoEq.setTitle ("Back to AutoEq's own correction, all of it");
    autoEq.setTooltip ("AutoEq's own correction, all of it: Amount 100%, its own target, 100% above 8 kHz. Your bass and treble stay.");
    autoEq.onClick = [this] { processor.useAutoEq(); };
    trebleStrength.setTooltip ("How much of the headphone correction is left above 8 kHz. It eases in from 6 kHz, where measurements get less reliable.");
    estimate.onClick = [this] { processor.setEstimateBass (! now.settings.estimateBass); };
    estimate.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&)
    {
        look::text (g, "target unknown, guess bass:", r, theme.soft, 12);
        look::text (g, now.settings.estimateBass ? "on" : "off", r, theme.fg, 12, true, juce::Justification::centredRight);
    };
    estimate.setTooltip ("Nobody wrote down how much bass this EQ was made to add. Less bass and Flat bass need to know. On guesses it from the EQ's own bass, 6 dB at most.");
    old.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b) { look::text (g, b.getButtonText(), r, theme.fg, 13, true, juce::Justification::centredRight); };
    old.onClick = [this] { cameFrom = &old; openPanel (update); };

    const auto rowOf = [this] (const char* label, auto value)
    {
        return [this, label, value] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&)
        {
            look::text (g, label, r, theme.fg, 14);
            look::text (g, value(), r, theme.fg, 14, true, juce::Justification::centredRight);
        };
    };
    phase.painter = rowOf ("Phase", [this]
    {
        const auto want = juce::String (processor.param ("phase") > .5f ? "Linear" : "Low delay");
        if (status.phasePending) return want + ", once you stop playback";
        if (! status.ready()) return want;
        return (status.gain.phase == Phase::linear ? "Linear, " : "Low delay, ") + juce::String (status.gain.latency) + " samples, "
             + juce::String (status.gain.latency / status.sampleRate * 1000, status.gain.latency > 0 ? 1 : 0) + " ms";
    });
    phase.setTooltip ("Linear keeps the timing between frequencies but is late, and your DAW has to make up for that. So it only changes while playback is stopped.");
    phase.onClick = [this] { processor.setParam ("phase", processor.param ("phase") > .5f ? 0.0f : 1.0f); };
    exportOff.painter = rowOf ("Turn off for exports", [this] { return juce::String (processor.param ("exportOff") > .5f ? "yes, offline ones" : "no"); });
    exportOff.onClick = [this] { processor.setParam ("exportOff", processor.param ("exportOff") > .5f ? 0.0f : 1.0f); };
    exportOff.setTooltip ("Works when your DAW says it's rendering offline: the export is your mix, untouched. A real-time export looks just like playback, so turn on Unity bypass before one.");
    details.onClick = [this] { processor.prefs->set ("why", showing ("why", false) ? "no" : "yes"); };
    details.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& b) { look::text (g, b.getButtonText(), r, theme.fg, 13, true, juce::Justification::centredRight); };
    withGain.onClick = [this] { processor.prefs->set ("withGain", showing ("withGain", false) ? "no" : "yes"); };
    withGain.size = 12;
    withGain.setTooltip ("Whether the solid line moves down by the gain that's applied. The strips never do.");
    meters.setTooltip ("Largest samples, in dBFS. Mix in is your mix as it reaches FlatCheck. Monitor out is what leaves it, which is also what your DAW's meter shows after it.");

    // The bottom row. The big words say what it is, the small ones what it does to the level.
    const auto bottom = [this] (InkButton& b, juce::Colour colour, auto isOn, auto small)
    {
        b.painter = [this, colour, isOn, small] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& self)
        {
            const bool on = isOn();
            const float w = r.getWidth();
            juce::Path shape;
            shape.startNewSubPath (0, 2);
            shape.cubicTo (w * .3f, 0, w * .7f, 5, w - 2, 2);
            shape.lineTo (w, 64); shape.lineTo (0, 64);
            shape.closeSubPath();
            g.setColour (on ? look::cream : colour);
            g.fillPath (shape);
            look::stroke (g, shape, theme.paper ? look::ink : theme.bg, 2);
            const auto ink = on || colour != theme.dim ? look::ink : theme.fg;
            if (on) { g.setColour (look::ink); g.fillRect (12.0f, 57.0f, w - 24, 3.0f); }
            look::text (g, self.getButtonText() + (on ? ": on" : ""), { 12, 9, w - 14, 24 }, ink, 15, true);
            look::text (g, small(), { 12, 32, w - 14, 18 }, ink, 12);
        };
    };
    const auto gainWords = [] (double v) { return juce::String (v > .05 ? "+" : "") + juce::String (std::abs (v) < .05 ? 0.0 : v, 1) + " dB"; };
    unity.onClick = [this] { processor.setParam ("unity", now.unity ? 0.0f : 1.0f); };
    unity.setTooltip ("Your mix exactly as it came in, at 0 dB. For real-time exports. Not the same as your DAW's device switch, which takes FlatCheck out completely.");
    compare.onClick = [this] { processor.setParam ("bypass", now.compare ? 0.0f : 1.0f); };
    compare.setTooltip ("Your mix without the EQ, turned down to about the same loudness so you can compare fairly. The match is estimated from pink noise, not measured. Don't export with it.");
    mono.onClick = [this] { processor.setParam ("mono", now.mono ? 0.0f : 1.0f); };
    mono.setTooltip ("Left and right together. Works with any preview and never narrows twice. Doesn't change Compare dry or Unity bypass.");
    // Pressing it jumps by the gain that goes away, so say how much before it happens.
    bottom (unity, juce::Colour (0xfff3c03c), [this] { return now.unity; }, [this, gainWords]
    {
        if (now.unity) return juce::String ("0.0 dB, untouched");
        const double jump = -status.gainDb();
        return jump > .05 ? "jumps " + gainWords (jump) : juce::String ("0.0 dB, no jump");
    });
    bottom (compare, look::blue, [this] { return now.compare; }, [this, gainWords]
    {
        return now.compare && now.unity ? juce::String ("waits for Unity") : "est. match " + gainWords (status.gain.compare);
    });

    for (int i = 0; i < 5; ++i)
    {
        auto* b = previews.add (new PreviewButton (processor, i, previewNames[i]));
        b->setTooltip (i == 0 ? "No small speaker, just your headphones corrected."
                              : juce::String ("A rough stand-in, not a measurement. Click to keep it on, or hold to hear it only while you press."));
        b->painter = [this, i] (juce::Graphics& g, juce::Rectangle<float> r, InkButton& self)
        {
            const bool on = (int) now.settings.preview == i;
            const float w = r.getWidth();
            juce::Path shape, edge;
            if (on) { shape.startNewSubPath (1, 2);  shape.cubicTo (w * .3f, 0, w * .7f, 5, w, 2); }
            else    { shape.startNewSubPath (0, 51); shape.cubicTo (w * .3f, 48, w * .7f, 53, w, 50); }
            shape.lineTo (w, 64); shape.lineTo (0, 64);
            shape.closeSubPath();
            g.setColour (i > 0 ? look::accent (i) : on ? (theme.paper ? look::grey : look::cream) : theme.dim);
            g.fillPath (shape);
            edge.startNewSubPath ((float) ((i + 1) % 2), 2);
            edge.cubicTo (-1, 20, 3, 42, 0, 64);
            look::stroke (g, edge, theme.fg, 1.8f);
            look::text (g, self.getButtonText(), { 10, 9, w - 10, 24 }, on ? look::ink : theme.fg, 14, on);
            const bool narrows = processor.param ("narrow") > .5f;
            const juce::String small = on && processor.auditioning() == i ? "held" : i == 1 && narrows ? "mono" : i == 3 && narrows ? "40% side" : "";
            look::text (g, small, { 10, 30, w - 10, 18 }, on ? look::ink : theme.soft, 12);
        };
        page.addAndMakeVisible (b);
    }
    mono.painter = [this] (juce::Graphics& g, juce::Rectangle<float> r, InkButton&)
    {
        const bool on = now.mono;
        juce::Path shape, edge;
        shape.startNewSubPath (1, on ? 2.0f : 51.0f); shape.lineTo (r.getWidth(), on ? 3.0f : 50.0f); shape.lineTo (r.getWidth(), 64); shape.lineTo (0, 64);
        shape.closeSubPath();
        g.setColour (on ? (theme.paper ? look::grey : look::cream) : theme.dim);
        g.fillPath (shape);
        edge.startNewSubPath (1, 2); edge.cubicTo (-1, 20, 3, 42, 0, 64);
        look::stroke (g, edge, theme.fg, 1.8f);
        look::text (g, on ? "Mono: on" : "Mono", { 10, 9, r.getWidth() - 10, 24 }, on ? look::ink : theme.fg, 14, on);
    };
    page.addAndMakeVisible (mono);

    everyButton = { &brand, &source, &name, &back, &next, &import_, &settings_, &old, &aim, &autoEq, &mix, &estimate, &phase, &exportOff, &unity, &compare, &mono, &details, &withGain };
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
    old.setBounds (798 - 260, 35, 260, 18);
    withGain.setBounds (560, 246, 150, 18);

    aim.setBounds (18, 298, 206, 30);
    estimate.setBounds (22, 328, 200, 18);
    bass.setBounds (18, 352, 100, 100);
    treble.setBounds (118, 402, 100, 100);

    amount.setBounds (253, 298, 164, 164);
    autoEq.setBounds (244, 466, 86, 36);
    mix.setBounds (338, 466, 92, 36);
    trebleStrength.setBounds (244, 506, 186, 28);

    meters.setBounds (458, 306, 342, 92);
    details.setBounds (752, 400, 48, 18);
    phase.setBounds (458, 488, 342, 22);
    exportOff.setBounds (458, 511, 342, 22);

    unity.setBounds (0, 536, 138, 64);
    compare.setBounds (138, 536, 138, 64);
    for (int i = 0; i < 5; ++i) previews[i]->setBounds (276 + 92 * i, 536, 92, 64);
    mono.setBounds (736, 536, 84, 64);
    for (auto* b : { &back, &next, &import_, &settings_ }) b->setSize (b->idealWidth(), 40);
}

void MainPage::frame (double seconds)
{
    meters.update (seconds);

    // Whatever took the mouse away, a held preview can't stay on by itself.
    for (auto* b : previews)
        if (b->isHolding() && (! juce::ModifierKeys::getCurrentModifiersRealtime().isLeftButtonDown() || ! juce::Process::isForegroundProcess()))
            b->letGo();

    if (seen != processor.changeCount() || prefsChanged)
    {
        refresh();
        unsaved = true;
        sinceChange = 0;
    }
    else
    {
        refreshStatus (false);
        if (unsaved && (sinceChange += seconds) > 1.0)
        {
            unsaved = false;                            // things have settled, remember them for next time
            processor.rememberSetup();
        }
    }
}

static juce::String signedDb (double v)     { return juce::String (v > .05 ? "+" : "") + juce::String (std::abs (v) < .05 ? 0.0 : v, 1) + " dB"; }

/** Everything about the level comes from the filter that is playing, never from what was asked for. */
void MainPage::refreshStatus (bool force)
{
    const auto s = processor.status();
    const auto same = [] (const FlatCheckProcessor::Status& a, const FlatCheckProcessor::Status& b)
    {
        return a.gain.id == b.gain.id && a.path == b.path && a.settled == b.settled && a.pending == b.pending
            && a.phasePending == b.phasePending && a.unusable == b.unusable && a.sampleRate == b.sampleRate;
    };
    if (! force && same (s, status)) return;
    status = s;
    const auto& g = s.gain;

    juce::String words;
    switch (s.path)
    {
        case Path::protectedExport: words = "Protected export, your mix untouched"; break;
        case Path::unity:           words = "Unity bypass, your mix untouched"; break;
        case Path::compare:         words = "Compare dry, no EQ"; break;
        case Path::monitor:
            words = "Monitor";
            if (now.settings.preview != Preview::none) words << ", " << previewNames[(int) now.settings.preview] << " preview";
            if (now.mono) words << ", mono";
            break;
    }
    if (! s.ready())       words = "Waiting for audio";
    else if (! s.settled)  words = "Switching: " + words;
    hearing = words;
    hearingGain = s.ready() ? signedDb (s.gainDb()) : juce::String();

    const auto freq = g.loudestFreq < 20 ? juce::String ("under 20 Hz") : g.loudestFreq < 1000 ? "at " + juce::String (juce::roundToInt (g.loudestFreq)) + " Hz"
                                                                                               : "at " + juce::String (g.loudestFreq / 1000, 1) + " kHz";
    const bool trims = g.trim < -.05;
    if (s.unusable)                    reason = "That EQ can't be played. The last one is still on.";
    else if (s.pending)                reason = "A change is on its way...";
    else if (! s.ready())              reason = "Play something to see the levels.";
    else if (s.path == Path::compare)  reason = "Matched by estimate, not measured.";
    else if (s.path != Path::monitor)  reason = "Same samples out as in, only delayed.";
    else if (g.legacy && g.loudestNow > .05) reason = "0.1's gain leaves this EQ " + signedDb (g.loudestNow) + " over " + freq + ".";
    else if (trims)                    reason = juce::String (-g.total(), 1) + " dB down: room for the EQ " + freq + ".";
    else                               reason = g.total() < -.05 ? "Turned down by your extra headroom." : "Nothing is turned down.";

    breakdown.clear();
    if (showing ("why", false) && s.ready())
    {
        breakdown.push_back ({ trims && ! (g.legacy && g.loudestNow > .05) ? "EQ trim, " + signedDb (-g.trim) + " " + freq : juce::String ("EQ trim"), signedDb (g.trim) });
        breakdown.push_back ({ "Extra headroom, from Settings", signedDb (g.headroom) });
        if (g.legacy) breakdown.push_back ({ "Old Mix match", signedDb (g.match) });
        breakdown.push_back ({ "Monitor gain, all together", signedDb (g.total()) });
        breakdown.push_back ({ "Gain on what you hear now", signedDb (s.gainDb()) });
    }
    details.setButtonText (showing ("why", false) ? "less" : "why?");
    details.setTitle ("Show where the gain comes from");
    graph.setGain (showing ("withGain", false) && s.path == Path::monitor ? g.total() : 0.0);
    page.repaint (445, 270, 375, 36);
    page.repaint (445, 398, 375, 90);
    phase.repaint(); unity.repaint(); compare.repaint();
}

juce::String MainPage::whyNot (Aim a) const
{
    if (a == Aim::autoEq || (now.eq != nullptr && now.eq->canAim (a))) return {};
    if (now.eq == nullptr) return "choose headphones first";
    if (a == Aim::harman2019 && ! now.eq->isInEar) return "in-ears only";
    if (! now.eq->target.isKnown())
        return a == Aim::harman2019 ? "target unknown" : SoundCurve (now.eq, now.settings, *processor.data).bassBoost() > 0 ? "" : "target unknown";
    return a == Aim::harman2019 ? "no Harman data for this one" : "no bass boost to take out";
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
    now = s;
    theme = t; accent = a;

    // One curve for the graph and strips.
    const bool heard = s.path() == Path::monitor;
    const SoundCurve curve (s.eq, s.settings, *processor.data);
    graph.setLook (theme, accent, juce::jlimit (6, 18, processor.prefs->get ("range", "12").getIntValue()), processor.prefs->get ("orig", "show") == "show");
    graph.setSound (curve, ! heard);
    graph.setNotice (s.unity ? "Unity bypass is on" : s.compare ? "Compare dry is on" : s.settings.preview == Preview::none ? juce::String()
                             : juce::String (previewNames[(int) s.settings.preview]) + " preview is on");
    withGain.setButtonText (showing ("withGain", false) ? "solid line: with gain" : "solid line: before gain");

    const auto title = s.eq != nullptr ? s.eq->name : juce::String ("Choose headphones");
    if (first || title != name.getButtonText())
    {
        name.setButtonText (title);
        name.setBounds (22, 4, std::min (350, name.idealWidth()), 32);
        int x = name.getRight() + 18;
        for (auto* b : { &back, &next, &import_, &settings_ }) { b->setTopLeftPosition (x, 0); x += b->getWidth() + 18; }
    }
    source.setButtonText (s.eq == nullptr ? juce::String() : s.eq->imported ? juce::String ("imported EQ")
                                           : s.eq->source.isEmpty() ? juce::String() : "measured by " + s.eq->source);
    old.setVisible (s.settings.legacy);
    old.setTitle ("This project is from FlatCheck 0.1 and sounds like it. See what updating changes.");

    // Aim for shows what is really used. If that isn't what was chosen, the line below says why.
    auto unmixed = s.settings;
    unmixed.mix = false;
    const auto inUse = SoundCurve (s.eq, unmixed, *processor.data).aimInUse();
    const auto chosen = (Aim) juce::roundToInt (processor.param ("aim"));
    const auto nameOf = [this] (Aim x) { auto* q = processor.apvts.getParameter ("aim"); return q->getText (q->convertTo0to1 ((float) x), 40); };
    aim.setButtonText (nameOf (inUse));
    const bool unknown = s.eq != nullptr && ! s.eq->target.isKnown();
    estimate.setVisible (unknown && (! s.settings.legacy || s.settings.mix));
    estimate.setTitle ("Target unknown, guess its bass: " + juce::String (s.settings.estimateBass ? "on" : "off"));
    aimNote = chosen == inUse || estimate.isVisible() ? juce::String() : nameOf (chosen) + ": " + whyNot (chosen);

    const bool mixing = processor.mixOn();
    mix.setButtonText (! mixing ? "Mix off" : processor.mixIsEdited() ? "Mix edited" : "Mix on");
    mix.setTitle (juce::String (s.settings.legacy ? "The old Mix from 0.1: " : "Mix, a preset for mixing: ") + (! mixing ? "off" : processor.mixIsEdited() ? "on, edited" : "on"));
    // Only the old Mix ignores these.
    amount.setAlpha (s.settings.mix ? .35f : 1.0f);
    trebleStrength.setEnabled (! s.settings.legacy);
    const bool canStep = pick.canStep();
    back.setEnabled (canStep); next.setEnabled (canStep);

    amount.refresh(); bass.refresh(); treble.refresh(); trebleStrength.refresh();
    const auto plain = [] (float v) { return juce::String (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < .05f ? 0.0f : v, 1); };
    bassWords = "Bass " + plain (processor.param ("bass"));
    trebleWords = "Treble " + plain (processor.param ("treble"));

    unity.setTitle ("Unity bypass, your mix untouched: " + juce::String (s.unity ? "on" : "off"));
    compare.setTitle ("Compare dry, at an estimated match: " + juce::String (s.compare ? "on" : "off"));
    mono.setTitle ("Mono: " + juce::String (s.mono ? "on" : "off"));

    if (newLook)
    {
        menuStyle.theme = theme; menuStyle.accentNow = accent;
        for (auto* b : everyButton) b->style (theme, accent);
        for (auto* b : previews) b->style (theme, accent);
        for (auto* k : { &amount, &bass, &treble }) k->style (theme, accent);
        for (Panel* q : std::initializer_list<Panel*> { &pick, &settings, &import, &update }) q->style (theme, accent);
        trebleStrength.style (theme, accent);
        meters.style (theme, accent);
        repaint();
    }
    for (auto* b : everyButton) b->repaint();
    for (auto* b : previews) b->repaint();
    page.repaint (0, 270, 440, 266);
    refreshStatus (true);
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
    look::text (g, "Aim for", { 22, 280, 120, 18 }, faded, 13);
    if (aimNote.isNotEmpty()) look::text (g, aimNote, { 22, 328, 206, 18 }, theme.soft, 12);
    look::text (g, bassWords, { 22, 457, 96, 19 }, theme.fg, 14);
    look::text (g, trebleWords, { 122, 507, 106, 19 }, theme.fg, 14);
    look::text (g, "Amount", { 248, 278, 80, 22 }, faded, 15);

    look::text (g, hearing, { 458, 278, 274, 24 }, theme.fg, 16, true);
    look::text (g, hearingGain, { 700, 278, 100, 24 }, theme.fg, 18, true, juce::Justification::centredRight);
    look::text (g, reason, { 458, 400, 292, 18 }, theme.fg, 13);
    if (breakdown.empty())
        look::text (g, "Mix in is your real mix. Monitor out is after FlatCheck.", { 458, 420, 342, 18 }, theme.soft, 12);
    float y = 419;
    for (size_t i = 0; i < breakdown.size(); ++i, y += 13.5f)
    {
        const bool last = i + 1 == breakdown.size();
        look::text (g, breakdown[i].first, { 458, y, 270, 14 }, last ? theme.fg : theme.soft, 12, last);
        look::text (g, breakdown[i].second, { 700, y, 100, 14 }, last ? theme.fg : theme.soft, 12, last, juce::Justification::centredRight);
    }
}

void MainPage::chooseAim()
{
    if (now.settings.mix) return;                       // the old Mix has its own target, these values just wait
    const auto using_ = (int) SoundCurve (now.eq, now.settings, *processor.data).aimInUse();
    const char* const names[] = { "AutoEq default", "Harman IEM 2019", "Less bass", "Flat bass" };
    juce::PopupMenu m;
    for (int i = 0; i < 4; ++i)
    {
        const auto why = whyNot ((Aim) i);
        m.addItem (i + 1, names[i] + (why.isEmpty() ? juce::String() : " (" + why + ")"), why.isEmpty(), i == using_);
    }
    m.setLookAndFeel (&menuStyle);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (aim).withParentComponent (this).withMinimumWidth (196),
                     [safe = juce::Component::SafePointer<MainPage> (this)] (int r) { if (safe != nullptr && r > 0) safe->processor.setParam ("aim", (float) (r - 1)); });
}
void MainPage::openPanel (Panel& p)
{
    for (auto* b : previews) b->letGo();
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