#include "Look.h"
#include "FlatCheckData.h"

namespace look
{
juce::Font font (float size, bool heavy)
{
    // Kept for as long as any window needs it, and shared between them.
    struct Faces
    {
        juce::Typeface::Ptr bold  = juce::Typeface::createSystemTypefaceFor (FlatCheckData::ZenMaruGothicBold_ttf,  (size_t) FlatCheckData::ZenMaruGothicBold_ttfSize);
        juce::Typeface::Ptr black = juce::Typeface::createSystemTypefaceFor (FlatCheckData::ZenMaruGothicBlack_ttf, (size_t) FlatCheckData::ZenMaruGothicBlack_ttfSize);
    };
    static juce::SharedResourcePointer<Faces> faces;
    return juce::Font (juce::FontOptions (heavy ? faces->black : faces->bold).withPointHeight (size));
}

float textWidth (const juce::String& s, float size, bool heavy)
{
    return juce::GlyphArrangement::getStringWidth (font (size, heavy), s);
}

void text (juce::Graphics& g, const juce::String& s, Rectangle<float> r, Colour c, float size, bool heavy, juce::Justification j)
{
    g.setColour (c);
    g.setFont (font (size, heavy));
    g.drawText (s, r.translated (0, -.75f), j, true);       // browsers sit text a touch higher
}

float wobble (float x, float s)     { return 1.7f * std::sin (x / 67 + s) + 1.1f * std::sin (x / 29 + s * 2.3f); }

static void add (Path& p, float x, float y)
{
    // Path::isEmpty() stays true until there's a line, so ask for the size instead.
    if (juce::Path::Iterator (p).next()) p.lineTo (x, y); else p.startNewSubPath (x, y);
}

Path wavyAcross (float y, float seed, float from, float to)
{
    Path p;
    for (float x = from; x <= to; x += 10) add (p, x, y + wobble (x, seed));
    return p;
}

Path wavyDown (float x, float from, float to, float seed)
{
    Path p;
    for (float y = from; y <= to; y += 9) add (p, x + wobble (y * 1.6f, seed), y);
    return p;
}

void stroke (juce::Graphics& g, const Path& p, Colour c, float width)
{
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved));
}

Path patch (Rectangle<float> r)
{
    Path p;
    const float points[][2] = { { 0, .04f }, { .48f, 0 }, { 1, .05f }, { .985f, .97f }, { .45f, 1 }, { .01f, .95f } };
    for (auto& q : points) add (p, r.getX() + q[0] * r.getWidth(), r.getY() + q[1] * r.getHeight());
    p.closeSubPath();
    return p;
}

Dial dial (float r, float from, float to, float seed)
{
    const auto rad = [] (float d) { return juce::degreesToRadians (d); };
    const auto edge = [&] (float d)
    {
        const float a = rad (d);
        return r * (1 + .022f * std::sin (2 * a + seed) + .014f * std::sin (3 * a + seed * 2) + .007f * std::sin (5 * a + seed));
    };
    const auto at = [&] (Path& p, float d, float k) { add (p, k * std::sin (rad (d)), -k * std::cos (rad (d))); };
    const auto loop = [&] (float k)
    {
        Path p;
        for (float d = 0; d < 360; d += 5) at (p, d, edge (d) * k);
        p.closeSubPath();
        return p;
    };

    Dial out;
    out.disc = loop (1);
    out.hub = loop (.42f);

    const float a = std::min (from, to), b = std::max (from, to);
    if (b - a >= .5f)
    {
        out.fill.startNewSubPath (0, 0);
        for (float d = a; d < b; d += 3) at (out.fill, d, edge (d));
        at (out.fill, b, edge (b));
        out.fill.closeSubPath();
    }
    for (int i = 0; i <= 10; ++i)
    {
        const float d = -135.0f + (float) i * 27, o = i % 10 != 0 ? 3 * std::sin ((float) i * 2.3f) : 0;
        Path cut;
        at (cut, d + o * 1.5f, r * .3f);
        at (cut, d + o, edge (d + o));
        out.cuts.addPath (cut);
    }
    at (out.hand, to, r * .08f);
    at (out.hand, to, r * .8f);
    return out;
}

//==============================================================================
void Style::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&)
{
    g.fillAll (theme.bg);
    g.setColour (theme.fg);
    g.drawRect (0, 0, w, h, 2);
}

void Style::getIdealPopupMenuItemSize (const juce::String& s, bool, int, int& w, int& h)
{
    h = 32;
    w = (int) textWidth (s, 15, true) + 32;
}

void Style::drawPopupMenuItem (juce::Graphics& g, const Rectangle<int>& area, bool, bool active, bool highlighted, bool ticked, bool,
                               const juce::String& s, const juce::String&, const juce::Drawable*, const Colour*)
{
    auto r = area.toFloat().reduced (4, 1);
    if (highlighted && active)
    {
        g.setColour (accentNow);
        g.fillPath (patch (r));
    }
    text (g, s, r.reduced (10, 0), highlighted && active ? look::ink : active ? theme.fg : theme.soft.withAlpha (.55f), 15, ticked);
}

static juce::TextLayout tipLayout (const juce::String& s, Colour c)
{
    juce::AttributedString a;
    a.append (s, font (13), c);
    juce::TextLayout t;
    t.createLayoutWithBalancedLineLengths (a, 300);
    return t;
}

Rectangle<int> Style::getTooltipBounds (const juce::String& s, juce::Point<int> at, Rectangle<int> area)
{
    const auto t = tipLayout (s, theme.fg);
    const int w = (int) std::ceil (t.getWidth()) + 24, h = (int) std::ceil (t.getHeight()) + 16;
    return Rectangle<int> (at.x > area.getCentreX() ? at.x - w - 12 : at.x + 18, at.y > area.getCentreY() ? at.y - h - 8 : at.y + 18, w, h).constrainedWithin (area);
}

void Style::drawTooltip (juce::Graphics& g, const juce::String& s, int w, int h)
{
    g.fillAll (theme.bg);
    g.setColour (theme.fg);
    g.drawRect (0, 0, w, h, 2);
    tipLayout (s, theme.fg).draw (g, { 12, 8, (float) w - 20, (float) h - 12 });
}

void Style::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size, bool, bool)
{
    g.setColour (theme.soft);
    if (vertical) g.fillRect (x + 3, y + start, w - 5, size);
    else          g.fillRect (x + start, y + 3, size, h - 5);
}

void Style::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& t)
{
    if (! t.isMultiLine()) return;
    g.setColour (theme.fg);
    g.drawRect (0, 0, w, h, 2);
}
}