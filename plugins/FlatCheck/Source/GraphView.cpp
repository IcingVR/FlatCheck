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
        // A very narrow band can hide between two points. Look around each one for it.
        for (int k : { -2, -1, 1, 2 })
        {
            const double g = freqAt ((double) i * 5 + k);
            if (const double v = c.correctionDb (g); std::abs (v) > std::abs (headphone[i]) + 0.4) headphone[i] = v;
            if (off) continue;
            if (const double v = c.db (g); std::abs (v) > std::abs (full[i]) + 0.4) full[i] = v;
        }
    }

    juce::String words;
    for (size_t i = 0; i < ranges.size(); ++i)
    {
        averages[i] = off ? 0 : c.averageDb (ranges[i].low, ranges[i].high);
        if (Strip::from (averages[i], off).lit > 0)
            words << ranges[i].name << (averages[i] > 0 ? " up " : " down ") << juce::String (std::abs (averages[i]), 1) << " dB. ";
    }
    setDescription (off ? "The EQ isn't in the sound right now" : words.isEmpty() ? "Barely touched" : words);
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
    repaint (0, 58, 820, 30);
}

void GraphView::setGain (double dB)
{
    if (std::abs (gain - dB) < 0.005) return;
    gain = dB;
    makeShapes();
    repaint();
}

void GraphView::point (juce::Point<float> p)
{
    const int r = rangeAt (p);
    const float x = r < 0 ? -1 : std::round (p.x);
    if (x == mouseX) return;
    mouseX = x;
    if (r == hot) repaint (0, 86, 820, 180);
    else setHot (r);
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

void GraphView::makeShapes()
{
    fullLine.clear(); dashedLine.clear();
    juce::Path dashes;
    for (size_t i = 0; i < full.size(); ++i)
    {
        const float x = (float) i * 5;
        if (i == 0) { fullLine.startNewSubPath (x, yFor (shownAt (i))); dashes.startNewSubPath (x, yFor (headphone[i])); }
        else        { fullLine.lineTo (x, yFor (shownAt (i)));      dashes.lineTo (x, yFor (headphone[i])); }
    }
    const float pattern[] = { 7, 5 };
    juce::PathStrokeType (1.5f).createDashedStroke (dashedLine, dashes, pattern, 2);

    // Six wavy cuts between the curve and y = 242, the same formula as the HTML.
    const auto curveY = [&] (float x)
    {
        const float at = juce::jlimit (0.0f, 163.999f, x / 5);
        const auto i = (size_t) at;
        return juce::jmap (at - (float) i, yFor (bypassed ? 0.0 : full[i]), yFor (bypassed ? 0.0 : full[i + 1]));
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

    paintScale (g);                                     // under the lines, so it never hides the top octave
    g.setColour (theme.fg);
    if (showDashed) g.fillPath (dashedLine);
    look::stroke (g, fullLine, theme.fg, 3.6f);
    look::stroke (g, topLine, theme.fg, 1.9f);
    look::stroke (g, bottomLine, theme.fg, 1.9f);

    paintArrows (g);
    if (mouseX >= 0) paintReading (g);

    const std::pair<const char*, float> labels[] = { { "20 Hz", 22.f }, { "100", 182.f }, { "1k", 460.f }, { "10k", 728.f } };
    for (auto& l : labels) look::text (g, l.first, { l.second, 246, 60, 18 }, theme.fg, 12);
}

static juce::String signedDb (double v, int digits = 1)
{
    const auto s = juce::String (std::abs (v) < (digits > 0 ? .05 : .5) ? 0.0 : v, digits);
    return (v > (digits > 0 ? .05 : .5) ? "+" : "") + s;
}

void GraphView::paintScale (juce::Graphics& g)
{
    const auto back = theme.paper ? juce::Colour (0xffe6eef3) : theme.bg;
    for (int k = 2; k >= -2; --k)
    {
        const int db = rangeDb * k / 2;
        const float y = (float) yExact (db, rangeDb);
        const auto words = db == 0 ? juce::String ("0 dB") : signedDb (db, 0);
        const float w = look::textWidth (words, 11) + 6;
        g.setColour (back);
        g.fillRect (803 - w, y - 7, w + 17, 14.0f);
        look::text (g, words, { 700, y - 7.5f, 100, 16 }, theme.fg, 11, false, juce::Justification::centredRight);
        g.setColour (theme.fg);
        g.fillRect (805.0f, y - .75f, 15.0f, 1.5f);
    }
}

/** Where the line leaves the page, say how far it really goes. */
void GraphView::paintArrows (juce::Graphics& g)
{
    const auto back = theme.paper ? juce::Colour (0xffe6eef3) : theme.bg;
    for (size_t i = 0; i < full.size(); ++i)
    {
        if (std::abs (shownAt (i)) <= rangeDb + .05) continue;
        const bool up = shownAt (i) > 0;
        size_t most = i, end = i;
        for (; end < full.size() && (shownAt (end) > 0) == up && std::abs (shownAt (end)) > rangeDb + .05; ++end)
            if (std::abs (shownAt (end)) > std::abs (shownAt (most))) most = end;
        const float x = juce::jlimit (24.0f, 740.0f, (float) most * 5), y = up ? 90.0f : 202.0f, d = up ? -1.0f : 1.0f;
        juce::Path arrow;
        arrow.addTriangle (x - 6, y - d * 3, x + 6, y - d * 3, x, y + d * 5);
        g.setColour (up ? accent : look::blue);
        g.fillPath (arrow);
        look::stroke (g, arrow, theme.paper ? look::ink : theme.fg, 1);
        const auto words = signedDb (shownAt (most)) + " dB";
        const float w = look::textWidth (words, 11, true) + 6;
        g.setColour (back);
        g.fillRect (x + 9, up ? 92.0f : 188.0f, w, 14.0f);
        look::text (g, words, { x + 12, up ? 91.0f : 187.0f, w, 16 }, theme.fg, 11, true);
        i = end;
    }
}

void GraphView::paintReading (juce::Graphics& g)
{
    const float at = juce::jlimit (0.0f, 163.999f, mouseX / 5);
    const auto i = (size_t) at;
    const auto between = [&] (double a, double b) { return a + (at - (float) i) * (b - a); };
    const double f = freqAt (mouseX), now = between (shownAt (i), shownAt (i + 1)), original = between (headphone[i], headphone[i + 1]);

    auto words = (f < 1000 ? juce::String (juce::roundToInt (f)) + " Hz  " : juce::String (f / 1000, 2) + " kHz  ") + signedDb (now) + " dB" + (gain != 0 ? " with gain" : "");
    if (showDashed) words << ",  original " << signedDb (original);
    const float w = look::textWidth (words, 12, true) + 14;
    const float x = mouseX + 8 + w > 760 ? mouseX - 8 - w : mouseX + 8;
    g.setColour (theme.fg);
    g.fillRect (mouseX - .5f, 88.0f, 1.0f, 154.0f);
    g.fillEllipse (mouseX - 4, yFor (now) - 4, 8, 8);
    g.fillRect (x, 222.0f, w, 18.0f);
    look::text (g, words, { x, 222, w, 18 }, theme.bg, 12, true, juce::Justification::centred);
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
        say (notice.isEmpty() ? "strips: what FlatCheck changes, not what's in your song" : "strips: FlatCheck's changes", theme.soft);
    }
    else
    {
        const auto& r = ranges[(size_t) hot];
        const auto hz = [] (double f) { return f < 1000 ? juce::String ((int) f) : juce::String ((int) f / 1000) + "k"; };
        const double v = averages[(size_t) hot];
        say (juce::String (r.name) + ", " + hz (r.low) + " to " + hz (r.high), theme.fg, true);
        say (bypassed ? "not applied" : std::abs (v) < 1 ? "barely touched, " + juce::String (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"
                                                      : (v > 0 ? "turned up " : "turned down ") + juce::String (std::abs (v), 1) + " dB", theme.fg);
        say (r.about, theme.soft);
    }
    if (notice.isNotEmpty())
        look::text (g, notice, { 538, 62, 260, 22 }, theme.fg, 13, true, juce::Justification::centredRight);
}