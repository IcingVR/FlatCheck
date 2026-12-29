#include "Widgets.h"

Knob::Knob (FlatCheckProcessor& p, const char* paramId, const juce::String& title, bool isBig)
    : processor (p), id (paramId), parameter (*p.apvts.getParameter (paramId)), big (isBig)
{
    setTitle (title);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
    refresh();
}

void Knob::style (const look::Theme& t, juce::Colour a)
{
    if (t.paper == theme.paper && a == accent) return;
    theme = t; accent = a;
    repaint();
}

void Knob::refresh()
{
    const float v = processor.param (id);
    if (v == shown) return;
    shown = v;
    if (big) shape = look::dial (112, -135, v * 2.7f - 135, 1);
    else     shape = look::dial (46, 0, v * 22.5f, juce::String (id) == "bass" ? 2.4f : 4.1f);
    repaint();
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

void Knob::paint (juce::Graphics& g)
{
    {
        const juce::Graphics::ScopedSaveState save (g);
        const float half = big ? 118.0f : 50.0f;
        g.addTransform (juce::AffineTransform::translation (half, half).scaled ((float) getWidth() / (2 * half)));
        const auto fill = [&] (const juce::Path& p, juce::Colour c) { g.setColour (c); g.fillPath (p); };

        fill (shape.disc, look::cream);
        if (big)
        {
            fill (shape.fill, accent);
            look::stroke (g, shape.cuts, look::ink, 2.4f);
            if (theme.paper) look::stroke (g, shape.disc, look::ink, 2.2f);
            fill (shape.hub, look::ink);
        }
        else
        {
            if (theme.paper) look::stroke (g, shape.disc, look::ink, 2.2f);
            fill (shape.fill, shown < 0 ? look::blue : accent);
            look::stroke (g, shape.fill, look::ink, 1.6f);
            g.setColour (look::ink);
            g.strokePath (shape.hand, juce::PathStrokeType (5, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
    if (big)
        look::text (g, juce::String (shown, std::abs (shown - std::round (shown)) > .04f ? 1 : 0) + "%", getLocalBounds().toFloat(), look::cream, 29 * (float) getWidth() / 236, true, juce::Justification::centred);
    focus.paint (g, *this, theme.fg);
}

bool Knob::hitTest (int x, int y)
{
    return getLocalBounds().toFloat().getCentre().getDistanceFrom ({ (float) x, (float) y }) <= (float) getWidth() * .5f;
}

void Knob::put (double value, double step)
{
    value = juce::jlimit (low(), high(), std::round (value / step) * step);
    if (std::abs (value - processor.param (id)) > .001)
        parameter.setValueNotifyingHost (parameter.convertTo0to1 ((float) value));
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    parameter.beginChangeGesture();
    turning = true;
    wasFine = e.mods.isShiftDown();
    from = e.position;
    fromValue = processor.param (id);
    if (big && ! wasFine && e.getNumberOfClicks() < 2) mouseDrag (e);
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! turning) return;
    const bool fine = e.mods.isShiftDown();
    if (fine != wasFine)
    {
        wasFine = fine;                                 // carry on from here, no jump
        from = e.position;
        fromValue = processor.param (id);
    }
    const double moved = (e.position.x - from.x) - (e.position.y - from.y);
    if (fine)       put (fromValue + moved / (big ? 10 : 140), .1);
    else if (! big) put (fromValue + moved / 14, .5);
    else
    {
        const auto d = e.position - getLocalBounds().toFloat().getCentre();
        const double angle = juce::radiansToDegrees (std::atan2 (d.x, -d.y));
        put ((juce::jlimit (-135.0, 135.0, angle) + 135) / 2.7, 1);
    }
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    if (turning) parameter.endChangeGesture();
    turning = false;
}

void Knob::mouseDoubleClick (const juce::MouseEvent&)   { put (big ? 100 : 0, .1); }

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const double step = e.mods.isShiftDown() ? .1 : big ? 1 : .5;
    parameter.beginChangeGesture();
    put (processor.param (id) + (w.deltaY > 0 ? step : w.deltaY < 0 ? -step : 0), .1);
    parameter.endChangeGesture();
}

bool Knob::keyPressed (const juce::KeyPress& k)
{
    const double step = k.getModifiers().isShiftDown() ? .1 : big ? 1 : .5;
    const int code = k.getKeyCode();
    double v = processor.param (id);
    if      (code == juce::KeyPress::upKey   || code == juce::KeyPress::rightKey)   v += step;
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey)    v -= step;
    else if (code == juce::KeyPress::pageUpKey)     v += big ? 10 : 2;
    else if (code == juce::KeyPress::pageDownKey)   v -= big ? 10 : 2;
    else if (code == juce::KeyPress::homeKey)       v = low();
    else if (code == juce::KeyPress::endKey)        v = high();
    else if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) v = big ? 100 : 0;
    else return false;
    parameter.beginChangeGesture();
    put (v, .1);
    parameter.endChangeGesture();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> Knob::createAccessibilityHandler()
{
    struct Value : juce::AccessibilityRangedNumericValueInterface
    {
        explicit Value (Knob& k) : knob (k) {}
        bool isReadOnly() const override                { return false; }
        double getCurrentValue() const override         { return knob.processor.param (knob.id); }
        void setValue (double v) override               { knob.put (v, .1); }
        AccessibleValueRange getRange() const override  { return { { knob.low(), knob.high() }, knob.big ? 1 : .5 }; }
        Knob& knob;
    };
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

//==============================================================================
WordSlider::WordSlider (FlatCheckProcessor& p, const char* paramId, const juce::String& words)
    : processor (p), id (paramId), parameter (*p.apvts.getParameter (paramId)), label (words)
{
    setTitle (words);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void WordSlider::refresh()
{
    const float v = processor.param (id);
    if (v == shown) return;
    shown = v;
    repaint();
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
}

void WordSlider::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : .35f;
    look::text (g, label, r.withHeight (20), theme.fg.withAlpha (alpha), 14);
    look::text (g, juce::String (shown, std::abs (shown - std::round (shown)) > .04f ? 1 : 0) + "%", r.withHeight (20), theme.fg.withAlpha (alpha), 14, true, juce::Justification::centredRight);
    const auto bar = r.withTrimmedTop (21).withHeight (6);
    g.setColour (theme.dim);
    g.fillRect (bar);
    g.setColour (theme.fg.withAlpha (alpha));
    g.fillRect (bar.withWidth (bar.getWidth() * shown / 100));
    focus.paint (g, *this, theme.fg);
}

void WordSlider::put (double v)
{
    v = juce::jlimit (0.0, 100.0, v);
    if (std::abs (v - processor.param (id)) > .001) parameter.setValueNotifyingHost (parameter.convertTo0to1 ((float) v));
}

void WordSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    parameter.beginChangeGesture();
    dragging = true;
    if (e.getNumberOfClicks() < 2) mouseDrag (e);
}
void WordSlider::mouseDrag (const juce::MouseEvent& e)
{
    const double step = e.mods.isShiftDown() ? 1 : 5;
    if (dragging) put (std::round (e.position.x / (float) getWidth() * 100 / step) * step);
}
void WordSlider::mouseUp (const juce::MouseEvent&)
{
    if (dragging) parameter.endChangeGesture();
    dragging = false;
}
void WordSlider::mouseDoubleClick (const juce::MouseEvent&)     { if (isEnabled()) put (100); }

bool WordSlider::keyPressed (const juce::KeyPress& k)
{
    if (! isEnabled()) return false;
    const double step = k.getModifiers().isShiftDown() ? 1 : 5;
    const int code = k.getKeyCode();
    double v = processor.param (id);
    if      (code == juce::KeyPress::upKey   || code == juce::KeyPress::rightKey)   v += step;
    else if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey)    v -= step;
    else if (code == juce::KeyPress::homeKey)                                       v = 0;
    else if (code == juce::KeyPress::endKey || code == juce::KeyPress::deleteKey)   v = 100;
    else return false;
    parameter.beginChangeGesture();
    put (v);
    parameter.endChangeGesture();
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> WordSlider::createAccessibilityHandler()
{
    struct Value : juce::AccessibilityRangedNumericValueInterface
    {
        explicit Value (WordSlider& s) : slider (s) {}
        bool isReadOnly() const override                { return ! slider.isEnabled(); }
        double getCurrentValue() const override         { return slider.processor.param (slider.id); }
        void setValue (double v) override               { slider.put (v); }
        AccessibleValueRange getRange() const override  { return { { 0, 100 }, 1 }; }
        WordSlider& slider;
    };
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

//==============================================================================
LevelMeters::LevelMeters (FlatCheckProcessor& p) : rows { Row { p.mixIn, "Mix in", 0 }, Row { p.monitorOut, "Monitor out", 52 } }
{
    setTitle ("Levels, sample peaks in dBFS");
    for (auto& r : rows)
    {
        r.tap.dropLive();                               // whatever peaked while the window was closed is over
        r.clear.setTitle (juce::String ("Clear the maximum of ") + r.name);
        r.clear.size = 12;
        r.clear.onClick = [&r] { r.tap.clear(); for (auto& b : r.bars) b = {}; };
        r.clear.setBounds (308, (int) r.y, 34, 17);
        addAndMakeVisible (r.clear);
    }
}

void LevelMeters::style (const look::Theme& t, juce::Colour a)
{
    theme = t;
    for (auto& r : rows) r.clear.style (t, a);
    repaint();
}

juce::String LevelMeters::words (float highest)
{
    if (! (highest > 0)) return "silent";
    const double db = 20 * std::log10 ((double) highest);
    if (db < lowest) return "under -60";
    // Never show "0.0" for something that did go over.
    const auto s = juce::String (std::abs (db) < .05 && highest <= 1 ? 0.0 : db, db > 0 && db < .05 ? 2 : 1);
    return db > 0 ? "+" + s : s;
}

void LevelMeters::update (double seconds)
{
    juce::String all;
    bool any = false;
    for (auto& r : rows)
    {
        juce::Array<int> now;
        now.add (r.channels = juce::jlimit (1, 2, r.tap.numChannels()));
        bool changed = false;
        for (int c = 0; c < 2; ++c)
        {
            r.bars[(size_t) c].update (r.tap.takeLive (c), seconds);
            now.add (juce::roundToInt (xFor (r.bars[(size_t) c].level) * 2));
            const auto w = words (r.tap.highest (c));
            const bool o = r.tap.wentOver (c);
            changed = changed || w != r.text[c] || o != r.over[c];
            r.text[c] = w; r.over[c] = o;
            if (c < r.channels) all << r.name << (r.channels == 1 ? " " : c == 0 ? " left " : " right ") << "maximum " << w << (o ? ", went over. " : ". ");
        }
        if (now != r.shown || changed)
        {
            r.shown = now;
            repaint (0, (int) r.y, getWidth(), 38);
        }
        any = any || changed;
    }
    if (any) setDescription (all);
}

void LevelMeters::paint (juce::Graphics& g)
{
    for (auto& r : rows)
    {
        look::text (g, r.name, { 0, r.y, 90, 17 }, theme.fg, 14, true);
        float x = 92;
        for (int c = 0; c < r.channels; ++c)
        {
            const auto say = [&] (const juce::String& s, juce::Colour colour, bool heavy)
            {
                const float w = look::textWidth (s, 13, heavy) + 4;
                look::text (g, s, { x, r.y, w, 17 }, colour, 13, heavy);
                x += w;
            };
            say ((c == 0 ? "max " : "") + juce::String (r.channels == 1 ? "" : c == 0 ? "L " : "R ") + r.text[c], theme.fg, true);
            if (r.over[c])
            {
                const float w = look::textWidth ("over", 12, true) + 10;
                g.setColour (look::red);
                g.fillPath (look::patch ({ x, r.y + 1.5f, w, 14 }));
                look::text (g, "over", { x, r.y, w, 17 }, look::ink, 12, true, juce::Justification::centred);
                x += w;
            }
            x += 8;
        }

        const float high = r.channels == 1 ? 17.0f : 8.0f;
        for (int c = 0; c < r.channels; ++c)
        {
            const float y = r.y + 19 + (float) c * 9;
            if (r.channels == 2) look::text (g, c == 0 ? "L" : "R", { 0, y - 2, 14, 12 }, theme.soft, 10);
            g.setColour (theme.dim);
            g.fillRect (16.0f, y, 324.0f, high);
            const float zero = xFor (0), end = xFor (r.bars[(size_t) c].level);
            if (end > 16.5f)
            {
                g.setColour (theme.fg);
                g.fillRect (16.0f, y, std::min (end, zero) - 16, high);
                if (end > zero) { g.setColour (look::red); g.fillRect (zero, y, end - zero, high); }
            }
            if (const float most = r.tap.highest (c); most > 0.001f)
            {
                g.setColour (most > 1 ? look::red : look::blue);
                g.fillRect (xFor (20 * std::log10 ((double) most)) - 1.5f, y, 3.0f, high);
            }
        }
        g.setColour (theme.fg);
        g.fillRect (xFor (0) - .75f, r.y + 18, 1.5f, 19.0f);
    }
    // One scale for both, between them.
    for (int db : { -60, -48, -36, -24, -12, -6, 0, 6 })
    {
        const float x = xFor (db);
        g.setColour (theme.soft);
        g.fillRect (x - .5f, 37.0f, 1.0f, 3.0f);
        look::text (g, (db > 0 ? "+" : "") + juce::String (db), { juce::jlimit (0.0f, 312.0f, x - 15), 40, 30, 12 }, theme.soft, 10, db == 0, juce::Justification::centred);
    }
}