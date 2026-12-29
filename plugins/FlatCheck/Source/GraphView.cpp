#include "GraphView.h"

const std::array<Range, 10> ranges { {
    { 20, 60, "Sub bass", "rumble, 808 tails" },
    { 60, 120, "Bass", "kick and bass weight" },
    { 120, 250, "Low mids", "warmth, can get boomy" },
    { 250, 500, "Mud range", "too much sounds boxy" },
    { 500, 1000, "Mids", "body of vocals and synths" },
    { 1000, 2000, "Upper mids", "can sound nasal" },
    { 2000, 4000, "Presence", "how close vocals feel" },
    { 4000, 6000, "Bite", "snare crack, harshness" },
    { 6000, 10000, "Sizzle", "hats and S sounds" },
    { 10000, 20000, "Air", "shimmer" } } };

Strip Strip::from (double v, bool bypassed)
{
    if (bypassed) return { off, 0 };
    const double m = std::abs (v);
    if (m < 1) return { barely, 0 };
    return { v > 0 ? up : down, m < 3 ? 1 : m < 6 ? 2 : 3 };
}

GraphView::GraphView()
{
    setOpaque (true);
    setTitle ("EQ curve");
    topLine = look::wavyAcross (56, 1);
    bottomLine = look::wavyAcross (267, 4);
    zeroLine = look::wavyAcross (146, 3);
    makeShapes();
}

std::unique_ptr<juce::AccessibilityHandler> GraphView::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::image);
}

void GraphView::setSound (const flat::SoundCurve& c, bool off)
{
    bypassed = off;
    for (size_t i = 0; i < full.size(); ++i)
    {
        const double f = freqAt ((double) i * 5);
        full[i] = off ? 0 : c.db (f);
        headphone[i] = c.correctionDb (f);
    }

    juce::String words;
    for (size_t i = 0; i < ranges.size(); ++i)
    {
        averages[i] = off ? 0 : c.averageDb (ranges[i].low, ranges[i].high);
        if (Strip::from (averages[i], off).lit > 0)
            words << ranges[i].name << (averages[i] > 0 ? " up " : " down ") << juce::String (std::abs (averages[i]), 1) << " dB. ";
    }
    setDescription (off ? "Bypassed" : words.isEmpty() ? "Barely touched" : words);
    makeShapes();
    repaint();
}

void GraphView::setLook (const look::Theme& t, juce::Colour a, int r, bool dashed)
{
    theme = t; accent = a; rangeDb = r; showDashed = dashed;
    makeShapes();
    repaint();
}

void GraphView::setNotice (const juce::String& s)
{
    if (notice == s) return;
    notice = s;
    repaint (0, 60, 820, 26);
}

void GraphView::setHot (int r)
{
    if (hot == r) return;
    hot = r;
    setMouseCursor (r >= 0 ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

int GraphView::rangeAt (juce::Point<float> p) const
{
    if (p.y < 88 || p.y > 244 || p.x < 0 || p.x > 820) return -1;
    for (int i = 9; i > 0; --i)
        if (p.x >= xFor (ranges[(size_t) i].low)) return i;
    return 0;
}

float GraphView::yFor (double db) const
{
    return (float) juce::jlimit (90.0, 222.0, 146.0 - db * 66.0 / rangeDb);
}

void GraphView::makeShapes()
{
    fullLine.clear(); dashedLine.clear();
    juce::Path dashes;
    for (size_t i = 0; i < full.size(); ++i)
    {
        const float x = (float) i * 5;
        if (i == 0) { fullLine.startNewSubPath (x, yFor (full[i])); dashes.startNewSubPath (x, yFor (headphone[i])); }
        else        { fullLine.lineTo (x, yFor (full[i]));          dashes.lineTo (x, yFor (headphone[i])); }
    }
    const float pattern[] = { 7, 5 };
    juce::PathStrokeType (1.5f).createDashedStroke (dashedLine, dashes, pattern, 2);

    // Six wavy cuts between the curve and y = 242, the same formula as the HTML.
    const auto curveY = [&] (float x)
    {
        const float at = juce::jlimit (0.0f, 163.999f, x / 5);
        const auto i = (size_t) at;
        return juce::jmap (at - (float) i, yFor (full[i]), yFor (full[i + 1]));
    };
    const auto edge = [&] (int j, float x)
    {
        const float cuts[] = { 0, .2f, .36f, .55f, .68f, .87f, 1 };
        const float c = curveY (x);
        return c + (242 - c) * cuts[j] + look::wobble (x, (float) j * 2.1f) * std::min (1.0f, (242 - c) / 60);
    };

    for (int i = 0; i < 10; ++i)
    {
        const auto& r = ranges[(size_t) i];
        const float x0 = i > 0 ? xFor (r.low) : 0, x1 = i < 9 ? xFor (r.high) : 820, gap = i < 9 ? 3.0f : 0.0f;
        for (int row = 0; row < 3; ++row)
        {
            const int j = row * 2 + 1;
            const auto slant = [&] (int k) { return k == 0 || k == 10 ? 0.0f : 5 * std::sin ((float) k * 2.7f + (float) j); };
            auto& p = strips[(size_t) i][(size_t) row];
            p.clear();
            for (int k = 0; k <= 8; ++k)
            {
                const float x = x0 + (x1 - gap - x0) * (float) k / 8;
                if (k == 0) p.startNewSubPath (x, edge (j, x)); else p.lineTo (x, edge (j, x));
            }
            for (int k = 8; k >= 0; --k)
            {
                const float x = x0 + slant (i) + (x1 - gap + slant (i + 1) - x0 - slant (i)) * (float) k / 8;
                p.lineTo (x, edge (j + 1, x));
            }
            p.closeSubPath();
        }
    }
}

void GraphView::paint (juce::Graphics& g)
{
    g.fillAll (theme.bg);
    if (theme.paper)
    {
        g.setColour (juce::Colour (0xffe6eef3));
        g.fillRect (0, 57, 820, 211);
    }

    if (g.getClipBounds().getY() < 90)
        paintWords (g);

    look::stroke (g, zeroLine, theme.fg.withAlpha (.4f), 1);

    for (int i = 0; i < 10; ++i)
    {
        const auto s = Strip::from (averages[(size_t) i], bypassed);
        const float alpha = hot >= 0 && hot != i ? .35f : 1.0f;
        for (int row = 0; row < 3; ++row)
        {
            const auto c = row < s.lit ? (s.kind == Strip::up ? accent : look::blue)
                         : s.kind == Strip::barely && row == 0 ? (theme.paper ? juce::Colours::white : look::cream) : theme.dim;
            const auto& p = strips[(size_t) i][(size_t) row];
            g.setColour (c.withMultipliedAlpha (alpha));
            g.fillPath (p);
            if (theme.paper) look::stroke (g, p, look::ink.withAlpha (alpha), 1.6f);
        }
    }

    g.setColour (theme.fg);
    if (showDashed) g.fillPath (dashedLine);
    look::stroke (g, fullLine, theme.fg, 3.6f);
    look::stroke (g, topLine, theme.fg, 1.9f);
    look::stroke (g, bottomLine, theme.fg, 1.9f);

    look::text (g, "+" + juce::String (rangeDb / 2) + " dB", { 698, 92, 100, 18 }, theme.fg, 12, false, juce::Justification::centredRight);
    g.fillRect (803.0f, 112.25f, 17.0f, 1.5f);

    const std::pair<const char*, float> labels[] = { { "20 Hz", 22 }, { "100", 182 }, { "1k", 460 }, { "10k", 728 } };
    for (auto& l : labels) look::text (g, l.first, { l.second, 246, 60, 18 }, theme.fg, 12);
}

void GraphView::paintWords (juce::Graphics& g)
{
    float x = 22;
    const auto say = [&] (const juce::String& s, juce::Colour c, bool heavy = false)
    {
        const float w = look::textWidth (s, 13, heavy) + 2;
        look::text (g, s, { x, 62, w, 22 }, c, 13, heavy);
        x += w - 2 + 16;
    };

    if (hot < 0)
    {
        const std::pair<const char*, juce::Colour> key[] = { { "turned up", accent }, { "turned down", look::blue }, { "barely touched", theme.paper ? juce::Colours::white : look::cream } };
        for (auto& k : key)
        {
            juce::Path p;
            const float s = 4.5f * std::tan (juce::degreesToRadians (14.0f));
            p.addQuadrilateral (x + s, 68.5f, x + 18 + s, 68.5f, x + 18 - s, 77.5f, x - s, 77.5f);
            g.setColour (k.second);
            g.fillPath (p);
            x += 24;
            say (k.first, theme.fg);
        }
        say ("more strips = bigger change", theme.soft);
    }
    else
    {
        const auto& r = ranges[(size_t) hot];
        const auto hz = [] (double f) { return f < 1000 ? juce::String ((int) f) : juce::String ((int) f / 1000) + "k"; };
        const double v = averages[(size_t) hot];
        say (juce::String (r.name) + ", " + hz (r.low) + " to " + hz (r.high), theme.fg, true);
        say (bypassed ? "bypassed" : std::abs (v) < 1 ? "barely touched, " + juce::String (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"
                                                      : (v > 0 ? "turned up " : "turned down ") + juce::String (std::abs (v), 1) + " dB", theme.fg);
        say (r.about, theme.soft);
    }
    if (notice.isNotEmpty())
        look::text (g, notice, { 498, 62, 300, 22 }, theme.fg, 13, true, juce::Justification::centredRight);
}