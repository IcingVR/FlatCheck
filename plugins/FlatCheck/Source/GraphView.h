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
    /** Moves the solid line by the gain that is really applied. The strips never include it. */
    void setGain (double dB);

    double average (int range) const    { return averages[(size_t) range]; }
    void setHot (int range);

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override         { point (e.position); }
    void mouseDown (const juce::MouseEvent& e) override         { point (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override         { point (e.position); }
    void mouseExit (const juce::MouseEvent&) override           { mouseX = -1; setHot (-1); }
    void point (juce::Point<float>);
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    static float xFor (double freq)     { return (float) (820 * std::log (freq / 20) / std::log (1000.0)); }
    static double freqAt (double x)     { return 20 * std::pow (1000.0, x / 820); }
    /** The one place dB becomes a height: lines, ticks and labels all use it. */
    static double yExact (double db, int range)     { return 146.0 - db * 56.0 / range; }

private:
    int rangeAt (juce::Point<float>) const;
    float yFor (double db) const        { return (float) juce::jlimit (90.0, 202.0, yExact (db, rangeDb)); }
    double shownAt (size_t i) const     { return bypassed ? 0.0 : full[i] + gain; }
    void paintScale (juce::Graphics&);
    void paintArrows (juce::Graphics&);
    void paintReading (juce::Graphics&);
    void makeShapes();
    void paintWords (juce::Graphics&);

    look::Theme theme = look::Theme::make (false);
    juce::Colour accent = look::red;
    int rangeDb = 12, hot = -1;
    bool showDashed = true, bypassed = false;
    double gain = 0;
    float mouseX = -1;
    juce::String notice;

    std::array<double, 165> full {}, headphone {};              // dB every 5 pixels
    std::array<double, 10> averages {};

    juce::Path fullLine, dashedLine, topLine, bottomLine, zeroLine;
    std::array<std::array<juce::Path, 3>, 10> strips;
};