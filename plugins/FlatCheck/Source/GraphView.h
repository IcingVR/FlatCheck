#pragma once

// FlatCheck - the EQ graph, the ten ranges and the line of words above them.

#include "Look.h"
#include "PluginProcessor.h"

struct Range { double low, high; const char* name; const char* about; };
extern const std::array<Range, 10> ranges;

/** What the strips say about one range. */
struct Strip
{
    enum Kind { barely, up, down, off };
    Kind kind = barely;
    int lit = 0;
    static Strip from (double averageDb, bool bypassed);
};

class GraphView : public juce::Component
{
public:
    GraphView();

    /** New sound: works out the curve once. Painting only reads the result. */
    void setSound (const flat::SoundCurve&, bool bypassed);
    void setLook (const look::Theme&, juce::Colour accent, int rangeDb, bool showDashed);
    void setNotice (const juce::String&);

    double average (int range) const    { return averages[(size_t) range]; }
    void setHot (int range);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override         { setHot (rangeAt (e.position)); }
    void mouseDown (const juce::MouseEvent& e) override         { setHot (rangeAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override         { setHot (rangeAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override           { setHot (-1); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static float xFor (double freq)     { return (float) (820 * std::log (freq / 20) / std::log (1000.0)); }
    static double freqAt (double x)     { return 20 * std::pow (1000.0, x / 820); }

private:
    int rangeAt (juce::Point<float>) const;
    float yFor (double db) const;
    void makeShapes();
    void paintWords (juce::Graphics&);

    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    int rangeDb = 12, hot = -1;
    bool showDashed = true, bypassed = false;
    juce::String notice;

    std::array<double, 165> full {}, headphone {};              // dB every 5 pixels
    std::array<double, 10> averages {};

    juce::Path fullLine, dashedLine, topLine, bottomLine, zeroLine;
    std::array<std::array<juce::Path, 3>, 10> strips;
};