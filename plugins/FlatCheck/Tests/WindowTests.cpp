#include "PluginEditor.h"

// Draws the window into memory. Nothing appears on the screen.

struct WindowTests : juce::UnitTest
{
    WindowTests() : juce::UnitTest ("Window", "window") {}

    static juce::Image shot (juce::Component& c, float scale = 1)
    {
        juce::Image im (juce::Image::RGB, juce::roundToInt (820 * scale), juce::roundToInt (600 * scale), true, juce::SoftwareImageType());
        juce::Graphics g (im);
        g.addTransform (juce::AffineTransform::scale (scale));
        c.paintEntireComponent (g, true);
        return im;
    }

    static void save (const juce::Image& im, const juce::String& name)
    {
        const auto folder = juce::SystemStats::getEnvironmentVariable ("FLATCHECK_PICTURES", {});
        if (folder.isEmpty()) return;
        auto f = juce::File (folder).getChildFile (name + ".png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (im, out);
    }

    static bool same (const juce::Image& a, const juce::Image& b)
    {
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) return false;
        return true;
    }

    void runTest() override
    {
        beginTest ("Strip colours and counts");
        {
            const auto is = [&] (double v, bool off, Strip::Kind k, int lit) { const auto s = Strip::from (v, off); expect (s.kind == k && s.lit == lit, juce::String (v)); };
            is (0, false, Strip::barely, 0);    is (0.99, false, Strip::barely, 0);  is (-0.99, false, Strip::barely, 0);
            is (1, false, Strip::up, 1);        is (2.99, false, Strip::up, 1);      is (3, false, Strip::up, 2);
            is (5.99, false, Strip::up, 2);     is (6, false, Strip::up, 3);         is (20, false, Strip::up, 3);
            is (-1, false, Strip::down, 1);     is (-3, false, Strip::down, 2);      is (-6, false, Strip::down, 3);
            is (9, true, Strip::off, 0);
        }

        FlatCheckProcessor p;
        p.resetEverything();
        p.chooseHeadphone (p.data->find ("Truthear Gate"));
        p.setParam ("amount", 80); p.setParam ("bass", 1.5f); p.setParam ("treble", -1);

        beginTest ("Strips show the average of the real curve, preamp left out");
        {
            GraphView v;
            auto s = p.snapshot();
            const flat::SoundCurve c (s.eq, s.settings, *p.data);
            v.setSound (c, false);
            for (int i = 0; i < 10; ++i)
            {
                double sum = 0;
                for (int k = 0; k < 500; ++k) sum += c.db (ranges[(size_t) i].low * std::pow (ranges[(size_t) i].high / ranges[(size_t) i].low, (k + .5) / 500));
                expectWithinAbsoluteError (v.average (i), sum / 500, 0.03);
            }
            s.settings.headroom = 3;
            GraphView w;
            w.setSound (flat::SoundCurve (s.eq, s.settings, *p.data), false);
            for (int i = 0; i < 10; ++i) expectEquals (w.average (i), v.average (i));
            v.setSound (c, true);
            for (int i = 0; i < 10; ++i) expectEquals (v.average (i), 0.0);
        }

        beginTest ("Pictures of every page in both themes");
        MainPage m (p);
        for (auto* theme : { "dark", "paper" })
        {
            p.prefs->set ("theme", theme);
            const juce::String t (theme);
            p.setParam ("bypass", 0); p.setParam ("preview", 0); p.setMix (false);
            m.closePanels(); m.refresh();
            save (shot (m), t + "-main");
            m.graph.setHot (3); save (shot (m), t + "-hover"); m.graph.setHot (-1);
            p.setMix (true); m.refresh(); save (shot (m), t + "-mix");
            p.importEq ("Filter 1: ON LSC Fc 105 Hz Gain 5 dB Q 0.7\nFilter 2: ON PK Fc 3000 Hz Gain -4 dB Q 1", "My import");
            m.refresh(); save (shot (m), t + "-mix-unknown");
            p.setMix (false); p.chooseHeadphone (p.data->find ("Truthear Gate"));
            p.setParam ("preview", 1); m.refresh(); save (shot (m, 1.5f), t + "-phone-150");
            p.setParam ("preview", 0); p.setParam ("bypass", 1); m.refresh(); save (shot (m), t + "-bypassed");
            p.setParam ("bypass", 0); m.refresh();
            m.openPanel (m.pick); m.pick.search ("aria"); m.pick.showVersions (1); save (shot (m), t + "-pick"); m.pick.search ({});
            m.openPanel (m.settings); save (shot (m), t + "-settings");
            m.import.clear(); m.openPanel (m.import); save (shot (m), t + "-import");
            m.import.load ("Filter 1: ON PK Fc 100 Hz", "x"); save (shot (m), t + "-import-error");
            m.import.load ("Filter 1: ON PK Fc 100 Hz Gain 2 dB Q 1", "My import"); save (shot (m), t + "-import-target");
            m.closePanels();
            p.chooseHeadphone (p.data->find ("Truthear Gate"));
        }
        {
            // Every drawn piece has to be there: an empty path once hid all the dials.
            const auto d = look::dial (112, -135, 81, 1);
            for (auto* q : { &d.disc, &d.hub, &d.fill, &d.cuts, &d.hand }) expect (q->getLength() > 50 && ! q->getBounds().isEmpty());
            expect (look::patch ({ 0, 0, 50, 20 }).getBounds().getWidth() > 49);
            expect (look::wavyAcross (56, 1).getLength() > 800 && look::wavyDown (231, 267, 537, 1).getLength() > 260);
        }
        p.prefs->set ("theme", "dark");
        m.refresh();
        expect (same (shot (m), shot (m)), "the wobble never changes between two drawings");

        beginTest ("Nothing is redrawn while nothing changes, and a frame is quick");
        {
            const int before = m.refreshes;
            for (int i = 0; i < 300; ++i) m.frame (1.0 / 60);
            expectEquals (m.refreshes, before);

            juce::Image im (juce::Image::RGB, 1230, 900, true, juce::SoftwareImageType());
            double worst = 0, total = 0;
            for (int i = 0; i < 60; ++i)
            {
                p.setParam ("amount", (float) (i + 20));
                const auto t = juce::Time::getMillisecondCounterHiRes();
                m.frame (1.0 / 60);
                {
                    juce::Graphics g (im);
                    g.addTransform (juce::AffineTransform::scale (1.5f));
                    m.paintEntireComponent (g, true);
                }
                const double ms = juce::Time::getMillisecondCounterHiRes() - t;
                worst = std::max (worst, ms); total += ms;
            }
            logMessage ("  turning Amount, whole window at 150%, drawn without a graphics card: average " + juce::String (total / 60, 1) + " ms, slowest " + juce::String (worst, 1) + " ms (60 FPS allows 16.7)");
            expect (total / 60 < 16.7);
        }

        beginTest ("Knobs work from the keyboard and snap back on double-click");
        {
            Knob k (p, "bass", "Bass", false);
            k.setSize (100, 100);
            p.setParam ("bass", 0);
            k.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (p.param ("bass"), 0.5f, 1e-4f);
            k.keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0));
            expectWithinAbsoluteError (p.param ("bass"), 0.4f, 1e-4f);
            k.keyPressed (juce::KeyPress (juce::KeyPress::homeKey));
            expectWithinAbsoluteError (p.param ("bass"), -6.0f, 1e-4f);

            const auto event = [&] (float x, float y, juce::ModifierKeys mods)
            {
                const auto t = juce::Time::getCurrentTime();
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, y }, mods, 0, 0, 0, 0, 0, &k, &k, t, { 50, 50 }, t, 1, true);
            };
            k.mouseDoubleClick (event (50, 50, {}));
            expectWithinAbsoluteError (p.param ("bass"), 0.0f, 1e-4f);
            k.mouseDown (event (50, 50, juce::ModifierKeys::leftButtonModifier));
            k.mouseDrag (event (50, 22, juce::ModifierKeys::leftButtonModifier));
            expectWithinAbsoluteError (p.param ("bass"), 2.0f, 1e-4f);
            k.mouseDrag (event (50, 22, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier)));
            k.mouseDrag (event (50, -6, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier)));
            expectWithinAbsoluteError (p.param ("bass"), 2.2f, 1e-4f);
            k.mouseUp (event (50, -6, {}));
        }
    }
};
static WindowTests windowTests;