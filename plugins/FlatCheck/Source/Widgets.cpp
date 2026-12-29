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
        look::text (g, juce::String (shown, std::abs (shown - std::round (shown)) > .04f ? 1 : 0) + "%", getLocalBounds().toFloat(), look::cream, 29, true, juce::Justification::centred);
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
void Meter::update (float newPeak, double seconds)
{
    const double now = newPeak > 0 ? 20 * std::log10 ((double) newPeak) : -100;
    level = std::max (now, level - 24 * seconds);
    redFor = newPeak > 1.0f ? 1.5 : std::max (0.0, redFor - seconds);

    // The number holds each peak for a moment so it can be read.
    heldFor -= seconds;
    if (now >= held || heldFor <= 0) { held = std::max (now, level); heldFor = .5; }

    const int bar = juce::roundToInt (juce::jlimit (0.0, 1.0, (level + 36) / 36) * 188);
    const auto w = held < -72 ? juce::String ("silent") : juce::String (held, 1) + " dB";
    const bool isRed = redFor > 0;
    if (bar == barShown && w == words && isRed == redShown) return;
    barShown = bar; words = w; redShown = isRed;
    repaint();
}

void Meter::paint (juce::Graphics& g)
{
    look::text (g, "Output", { 0, 0, 90, 26 }, theme.fg, 14);
    look::text (g, words, { 82, 0, 110, 26 }, redShown ? look::red : theme.fg, 14, redShown, juce::Justification::centredRight);

    const auto shape = [] (float end)
    {
        juce::Path p;
        p.startNewSubPath (2, 29);
        if (end > 62) { p.lineTo (60, 28); p.lineTo (end, 29); p.lineTo (end - 1, 39); p.lineTo (70 > end ? end - 1 : 70, 40); }
        else          { p.lineTo (end, 28.5f); p.lineTo (end, 39.5f); }
        p.lineTo (2, 39);
        p.closeSubPath();
        return p;
    };
    if (barShown > 0)
    {
        g.setColour (redShown ? look::red : theme.fg);
        g.fillPath (shape (2 + (float) barShown));
    }
    look::stroke (g, shape (190), theme.fg, 1.7f);
}