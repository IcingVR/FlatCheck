#pragma once

// FlatCheck - the small parts the window is made of.

#include "Look.h"
#include "PluginProcessor.h"

/** Remembers whether the keyboard brought us here, so mouse clicks don't draw a focus box. */
struct KeyboardFocus
{
    bool shown = false;
    void gained (juce::Component::FocusChangeType t)    { shown = t == juce::Component::focusChangedByTabKey; }
    void paint (juce::Graphics& g, const juce::Component& c, juce::Colour colour) const
    {
        if (! shown || ! c.hasKeyboardFocus (false)) return;
        g.setColour (colour);
        g.drawRect (c.getLocalBounds(), 2);
    }
};

/** A button that is only words, or words on a flat patch when chosen. */
class InkButton : public juce::Button
{
public:
    std::function<void (juce::Graphics&, juce::Rectangle<float>, InkButton&)> painter;
    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    float size = 14;
    bool heavy = false, isPatch = false;

    explicit InkButton (const juce::String& words = {}) : juce::Button (words)
    {
        setButtonText (words);
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (false);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    int idealWidth() const
    {
        return (int) std::ceil (look::textWidth (getButtonText(), size, heavy || isPatch)) + (isPatch ? 20 : 2);
    }

    void style (const look::Theme& t, juce::Colour a)   { theme = t; accent = a; repaint(); }

    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto r = getLocalBounds().toFloat();
        const bool on = isPatch && getToggleState();
        if (painter) painter (g, r, *this);
        else
        {
            if (on) { g.setColour (accent); g.fillPath (look::patch (r)); }
            look::text (g, getButtonText(), r, on ? look::ink : theme.fg.withMultipliedAlpha (isEnabled() ? 1.0f : .35f), size, heavy || on,
                        isPatch ? juce::Justification::centred : juce::Justification::centredLeft);
        }
        focus.paint (g, *this, theme.fg);
    }
    void focusGained (FocusChangeType t) override       { focus.gained (t); Button::focusGained (t); repaint(); }
    void focusLost (FocusChangeType t) override         { Button::focusLost (t); repaint(); }

private:
    KeyboardFocus focus;
};

/** One of the three dials. */
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (FlatCheckProcessor& p, const char* paramId, const juce::String& title, bool isBig);

    void style (const look::Theme&, juce::Colour accent);
    void refresh();                                     // repaints only if the value moved

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType t) override       { focus.gained (t); repaint(); }
    void focusLost (FocusChangeType) override           { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void put (double value, double step);
    double low() const      { return big ? 0 : -6; }
    double high() const     { return big ? 100 : 6; }

    FlatCheckProcessor& processor;
    const char* id;
    juce::RangedAudioParameter& parameter;
    const bool big;
    float shown = -999;
    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    look::Dial shape;
    KeyboardFocus focus;
    bool turning = false, wasFine = false;
    juce::Point<float> from;
    double fromValue = 0;
};

/** Output level. Only repaints when the bar really moves. */
class Meter : public juce::Component
{
public:
    void style (const look::Theme& t)                   { theme = t; repaint(); }
    void update (float newPeak, double seconds);
    void paint (juce::Graphics&) override;

private:
    look::Theme theme = look::Theme::make (false);
    double level = -100, held = -100, heldFor = 0, redFor = 0;
    int barShown = -1;
    juce::String words { "silent" };
    bool redShown = false;
};