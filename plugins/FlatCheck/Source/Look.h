#pragma once

// FlatCheck - colours, font and the hand-drawn shapes. Sizes are the ones in the
// approved flatcheck-ui.html, on its 820 x 600 page. The wobble comes from fixed
// sine waves, so a line has the same shape every time it's drawn.

#include <juce_gui_basics/juce_gui_basics.h>

namespace look
{
using juce::Colour;
using juce::Path;
using juce::Rectangle;

const Colour ink { 0xff1c1b1a }, cream { 0xfff3f0e8 }, blue { 0xff8fc4ec }, red { 0xffe5483a }, grey { 0xffb7b8bc };

struct Theme
{
    bool paper = false;
    Colour bg, fg, dim, soft;
    static Theme make (bool paper)
    {
        return paper ? Theme { true,  Colour (0xfff6f5f1), ink,   Colour (0xffd6d5d0), Colour (0xff5b5955) }
                     : Theme { false, ink,                 cream, Colour (0xff3b3936), Colour (0xffb5b1a8) };
    }
};

/** One colour per preview, "No preview" first. */
inline Colour accent (int preview)
{
    const Colour c[] = { red, Colour (0xfff29abb), Colour (0xfff3c03c), Colour (0xff5dae74), Colour (0xfff08a46) };
    return c[juce::jlimit (0, 4, preview)];
}

juce::Font font (float size, bool heavy = false);
float textWidth (const juce::String&, float size, bool heavy = false);
void text (juce::Graphics&, const juce::String&, Rectangle<float>, Colour, float size, bool heavy = false,
           juce::Justification = juce::Justification::centredLeft);

float wobble (float x, float seed);
Path wavyAcross (float y, float seed, float from = 0, float to = 820);
Path wavyDown (float x, float from, float to, float seed);
void stroke (juce::Graphics&, const Path&, Colour, float width);

/** The uneven patch behind a chosen option. */
Path patch (Rectangle<float>);

/** The pieces of a hand-cut dial of radius r, centred on 0, 0. Angles in degrees, 0 is up. */
struct Dial { Path disc, hub, fill, cuts, hand; };
Dial dial (float r, float from, float to, float seed);

/** Menus and scroll bars in the same flat style. */
class Style : public juce::LookAndFeel_V4
{
public:
    Theme theme;
    Colour accentNow = red;
    juce::Font getPopupMenuFont() override                      { return font (15); }
    int getPopupMenuBorderSize() override                       { return 6; }
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int, int, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItem (juce::Graphics&, const Rectangle<int>&, bool, bool, bool, bool, bool, const juce::String&,
                            const juce::String&, const juce::Drawable*, const Colour*) override;
    void getIdealPopupMenuItemSize (const juce::String&, bool, int, int&, int&) override;
    int getMenuWindowFlags() override                           { return 0; }       // no shadow
    Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int, int) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override;
    int getDefaultScrollbarWidth() override                     { return 10; }
    void fillTextEditorBackground (juce::Graphics&, int, int, juce::TextEditor&) override {}
    void drawTextEditorOutline (juce::Graphics&, int, int, juce::TextEditor&) override;
};
}