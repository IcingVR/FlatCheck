#include "PluginEditor.h"
#include "TestTools.h"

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

    /** The visible button with these words, wherever it is. */
    static InkButton* button (juce::Component& c, const juce::String& words)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible()) continue;
            if (auto* b = dynamic_cast<InkButton*> (child); b != nullptr && b->getButtonText() == words) return b;
            if (auto* b = button (*child, words)) return b;
        }
        return nullptr;
    }

    static Rec sine12() { Rec x { std::vector<float> (4800), std::vector<float> (4800) }; for (size_t i = 0; i < 4800; ++i) x[0][i] = 1.3f * (float) std::sin (i * 0.13); return x; }
    static juce::MemoryBlock stateNow (FlatCheckProcessor& p) { juce::MemoryBlock b; p.getStateInformation (b); return b; }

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
        p.prepareToPlay (48000, 512);
        const auto music = [] { auto x = noise (24000, 5, 0.85f); for (auto& v : x[1]) v *= 0.8f; return x; } ();
        // Lets the sound catch up with the settings, then draws.
        const auto settle = [&] { p.buildNow(); play (p, music); m.refresh(); m.frame (1.0 / 60); };
        const auto picture = [&] (const juce::String& title, float scale = 1) { settle(); save (shot (m, scale), title); };
        expect (button (m, "from 0.1, sounds like 0.1.  update") == nullptr);
        for (auto* theme : { "dark", "paper" })
        {
            p.prefs->set ("theme", theme); p.prefs->set ("why", "no");
            const juce::String t (theme);
            p.setParam ("bypass", 0); p.setParam ("preview", 0); p.setMix (false);
            m.closePanels();
            p.mixIn.clear(); p.monitorOut.clear(); m.frame (20);        // let the bars fall first
            picture (t + "-main");
            m.graph.point ({ 300, 150 }); save (shot (m), t + "-hover"); m.graph.point ({ -1, -1 });
            p.setMix (true); p.prefs->set ("why", "yes"); picture (t + "-mix");
            p.importEq ("Preamp: -5.3 dB\nFilter 1: ON LSC Fc 105 Hz Gain 5 dB Q 0.7\nFilter 2: ON PK Fc 3000 Hz Gain -4 dB Q 1\nFilter 3: OFF PK Fc 100 Hz Gain 1 dB Q 1", "My import");
            p.setParam ("preview", 3); p.setParam ("mono", 1);
            picture (t + "-unknown-and-preview");
            p.setParam ("mono", 0); p.setMix (false); p.chooseHeadphone (p.data->find ("Truthear Gate"));
            p.setParam ("preview", 1); p.setParam ("phase", 1); picture (t + "-phone-150", 1.5f);
            p.setParam ("preview", 0); p.setParam ("phase", 0); p.setParam ("bypass", 1); picture (t + "-compare");
            p.setParam ("unity", 1); picture (t + "-unity");
            p.setParam ("unity", 0); p.setParam ("bypass", 0);
            p.prefs->set ("range", "6"); p.prefs->set ("withGain", "yes"); p.setParam ("bass", 6);
            for (auto& v : { 1, 2 }) { juce::ignoreUnused (v); play (p, sine12()); }
            picture (t + "-clipped-gain");
            p.prefs->set ("range", "12"); p.prefs->set ("withGain", "no"); p.setParam ("bass", 1.5f);
            {
                const auto now = stateNow (p);
                p.importEq ("Filter 1: ON PK Fc 18000 Hz Gain 12 dB Q 50", "A very long name for an imported EQ that someone typed in by hand");
                makeOld (p); picture (t + "-old-project");
                m.openPanel (m.update); save (shot (m), t + "-update");
                m.closePanels();
                p.setStateInformation (now.getData(), (int) now.getSize());
            }
            settle();
            m.openPanel (m.pick); m.pick.search ("aria"); m.pick.showVersions (1); save (shot (m), t + "-pick"); m.pick.search ({});
            m.openPanel (m.settings); save (shot (m), t + "-settings");
            m.import.clear(); m.openPanel (m.import); save (shot (m), t + "-import");
            m.import.load ("Filter 1: ON PK Fc 100 Hz", "x"); save (shot (m), t + "-import-error");
            m.import.load ("Preamp: -2.4 dB\nFilter 1: ON PK Fc 100 Hz Gain 2 dB Q 1\nFilter 2: OFF PK Fc 200 Hz Gain 2 dB Q 1", "My import"); save (shot (m), t + "-import-target");
            expect (p.lastImport.hasPreamp && p.lastImport.preamp == -2.4 && p.lastImport.switchedOff == 1);
            m.closePanels();
            p.chooseHeadphone (p.data->find ("Truthear Gate"));
        }        {
            // Every drawn piece has to be there: an empty path once hid all the dials.
            const auto d = look::dial (112, -135, 81, 1);
            for (auto* q : { &d.disc, &d.hub, &d.fill, &d.cuts, &d.hand }) expect (q->getLength() > 50 && ! q->getBounds().isEmpty());
            expect (look::patch ({ 0, 0, 50, 20 }).getBounds().getWidth() > 49);
            expect (look::wavyAcross (56, 1).getLength() > 800 && look::wavyDown (231, 267, 537, 1).getLength() > 260);
        }
        p.prefs->set ("theme", "dark");
        settle();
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

        beginTest ("The window says what is really happening");
        {
            const auto finds = [&] (const juce::String& words) { return button (m, words) != nullptr; };
            settle();
            expect (p.status().ready() && ! p.status().pending && p.status().settled);
            expect (finds ("Unity bypass") && finds ("Compare dry") && finds ("Mono") && finds ("AutoEq") && finds ("why?") != finds ("less"));
            button (m, "Unity bypass")->onClick(); settle();
            expect (p.param ("unity") == 1.0f && p.param ("bypass") == 0.0f && button (m, "Unity bypass")->getTitle().endsWith ("on") && p.status().path == Path::unity);
            button (m, "Unity bypass")->onClick();
            button (m, "Compare dry")->onClick(); settle();
            expect (p.param ("unity") == 0.0f && p.param ("bypass") == 1.0f && p.status().path == Path::compare);
            button (m, "Compare dry")->onClick(); button (m, "Mono")->onClick(); settle();
            expect (p.param ("mono") == 1.0f && p.param ("bypass") == 0.0f);
            button (m, "Mono")->onClick();

            expectEquals (LevelMeters::words (0), juce::String ("silent")); expectEquals (LevelMeters::words (0.0001f), juce::String ("under -60"));
            expectEquals (LevelMeters::words (1), juce::String ("0.0")); expectEquals (LevelMeters::words (0.47315f), juce::String ("-6.5"));
            expect (LevelMeters::words (1.001f).startsWith ("+0.0") && LevelMeters::words (1.001f) != "+0.0", "a little over never reads as zero");
            expect (LevelMeters::xFor (6) == 340 && LevelMeters::xFor (-60) == 16 && LevelMeters::xFor (0) < 340);
            p.mixIn.clear(); play (p, music);
            expect (p.mixIn.highest (0) > 0.5f);
            LevelMeters meters (p);
            button (meters, "clear")->onClick();
            expectEquals (p.mixIn.highest (0), 0.0f); expect (p.monitorOut.highest (0) > 0);

            expectWithinAbsoluteError (GraphView::yExact (0, 12), 146.0, 1e-9); expectWithinAbsoluteError (GraphView::yExact (12, 12), 90.0, 1e-9); expectWithinAbsoluteError (GraphView::yExact (-6, 12), 174.0, 1e-9);
        }

        beginTest ("Holding a preview button: a click keeps it, a hold, a drag away or closing the window doesn't");
        {
            settle();
            auto* car = dynamic_cast<PreviewButton*> (button (m, "Car"));
            expect (car != nullptr);
            const auto event = [&] (float x)
            {
                const auto t = juce::Time::getCurrentTime();
                return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, 30 }, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, car, car, t, { 30, 30 }, t, 1, false);
            };
            const auto heard = [&] { return p.snapshot().settings.preview; };
            car->mouseDown (event (30));
            expect (heard() == flat::Preview::car && p.param ("preview") == 0.0f, "plays at once");
            car->mouseUp (event (30));
            expect (heard() == flat::Preview::car && p.param ("preview") == 2.0f && p.auditioning() < 0, "a click keeps it");
            p.setParam ("preview", 0);

            car->mouseDown (event (30)); juce::Thread::sleep (400); car->mouseUp (event (30));
            expect (heard() == flat::Preview::none && p.param ("preview") == 0.0f, "a hold goes back");
            car->mouseDown (event (30)); car->mouseUp (event (500));
            expect (heard() == flat::Preview::none, "so does dragging away");
            car->mouseDown (event (30)); m.frame (1.0 / 60);
            expect (heard() == flat::Preview::none, "and losing the mouse, or the focus");
            car->mouseDown (event (30)); m.openPanel (m.settings);
            expect (heard() == flat::Preview::none); m.closePanels();
            {
                MainPage second (p);
                auto* phone = dynamic_cast<PreviewButton*> (button (second, "Phone"));
                phone->mouseDown (event (30));
                expect (heard() == flat::Preview::phone);
            }
            expect (heard() == flat::Preview::none, "and closing the window");
        }

        beginTest ("Updating an old project from the window");
        {
            const auto now = stateNow (p);
            makeOld (p); settle();
            auto* old = button (m, "from 0.1, sounds like 0.1.  update");
            expect (old != nullptr);
            if (old != nullptr) old->onClick();
            expect (m.update.isVisible() && p.isLegacy());
            button (m, "keep the old sound")->onClick();
            expect (p.isLegacy() && ! m.update.isVisible());
            button (m, "from 0.1, sounds like 0.1.  update")->onClick();
            button (m, "update this project")->onClick(); settle();
            expect (! p.isLegacy() && button (m, "from 0.1, sounds like 0.1.  update") == nullptr);
            p.setStateInformation (now.getData(), (int) now.getSize());
        }

        beginTest ("The new slider works from the keyboard");
        {
            WordSlider k (p, "trebleStrength", "Above 8 kHz");
            p.setParam ("trebleStrength", 50);
            k.keyPressed (juce::KeyPress (juce::KeyPress::upKey)); expectWithinAbsoluteError (p.param ("trebleStrength"), 55.0f, 1e-3f);
            k.keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0)); expectWithinAbsoluteError (p.param ("trebleStrength"), 54.0f, 1e-3f);
            k.keyPressed (juce::KeyPress (juce::KeyPress::endKey)); expectWithinAbsoluteError (p.param ("trebleStrength"), 100.0f, 1e-3f);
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

        beginTest ("Back and next only visit saved headphones, and an import can come back");
        {
            const auto original = p.prefs->get ("saved", {});
            p.prefs->set ("saved", {});
            const auto& d = *p.data;
            const juce::String gate ("Truthear Gate"), aria ("Moondrop Aria"), other ("KZ ZS10 Pro");
            const auto onNow = [&] { return p.snapshot().eq->name; };
            const auto check = [&] (bool enabled) { m.closePanels(); m.refresh(); expect (button (m, "back")->isEnabled() == enabled && button (m, "next")->isEnabled() == enabled); };
            const auto press = [&] (const char* which) { button (m, which)->onClick(); m.refresh(); };

            p.chooseHeadphone (d.find (gate));
            check (false);
            press ("next"); expectEquals (onNow(), gate);
            p.prefs->toggleSaved (gate); check (false);         // the only saved one is already on
            p.prefs->toggleSaved ("Not a headphone"); check (false);
            p.prefs->toggleSaved (aria); check (true);
            p.prefs->toggleSaved (other); check (true);

            // Whatever was last searched for makes no difference.
            m.openPanel (m.pick); m.pick.search ("sennheiser"); m.closePanels();
            juce::StringArray visited;
            for (int i = 0; i < 3; ++i) { press ("next"); visited.add (onNow()); }
            expect (visited.contains (aria) && visited.contains (other) && visited[2] == gate, visited.joinIntoString (", "));
            press ("back"); expectEquals (onNow(), visited[1]);

            // From one that isn't saved, both still land on a saved one.
            p.chooseHeadphone (d.find ("Sennheiser HD 600")); press ("next");
            expect (p.prefs->isSaved (onNow()));

            for (auto* way : { "back", "next", "picker", "another import" })
            {
                expect (p.importEq ("Filter 1: ON PK Fc 1234 Hz Gain 2.5 dB Q 1.5", gate, 2).isEmpty());    // same name as a saved headphone
                const auto mine = p.snapshot().eq;
                check (true);
                const juce::String w (way);
                if (w == "picker") p.chooseHeadphone (d.find (aria));
                else if (w == "another import") p.importEq ("Filter 1: ON PK Fc 500 Hz Gain 1 dB Q 1", "second");
                else press (way);
                expect (p.snapshot().eq != mine && p.replacedImport() == mine, w);

                // It's kept in the project too.
                juce::MemoryBlock state;
                p.getStateInformation (state);
                FlatCheckProcessor q;
                q.setStateInformation (state.getData(), (int) state.getSize());
                q.bringBackImport();
                const auto again = q.snapshot().eq;
                expect (again != nullptr && again->imported && again->bands == mine->bands && again->name == mine->name && again->target.name == mine->target.name && q.importTarget() == 2, w);

                m.openPanel (m.import);
                if (w == "next") save (shot (m), "dark-import-back");
                auto* undo = button (m, "bring back " + gate);
                expect (undo != nullptr, w);
                if (undo != nullptr) undo->onClick();
                expect (p.snapshot().eq == mine && p.importTarget() == 2, w);
                expect ((p.replacedImport() != nullptr) == (w == "another import"), w);
            }
            // With nothing saved there is nowhere to go, so an import can't be stepped away from.
            p.prefs->set ("saved", {}); check (false);
            const auto still = p.snapshot().eq; press ("next"); expect (p.snapshot().eq == still);
            p.prefs->set ("saved", original);
            p.chooseHeadphone (d.find (gate));
        }

        beginTest ("A new copy opens without preview or bypass, a saved project restores both");
        {
            p.setParam ("amount", 70); p.setMix (true);
            for (int bypass : { 0, 1 }) for (int preview = 0; preview < 5; ++preview)
            {
                p.setParam ("preview", (float) preview); p.setParam ("bypass", (float) bypass);
                p.rememberSetup();
                juce::MemoryBlock project;
                p.getStateInformation (project);

                FlatCheckProcessor fresh;
                expectEquals (fresh.param ("preview"), 0.0f); expectEquals (fresh.param ("bypass"), 0.0f);
                expectEquals (fresh.param ("amount"), 70.0f);
                expect (fresh.snapshot().eq != nullptr && fresh.snapshot().eq->name == "Truthear Gate" && fresh.mixOn());

                fresh.setStateInformation (project.getData(), (int) project.getSize());
                expectEquals (fresh.param ("preview"), (float) preview); expectEquals (fresh.param ("bypass"), (float) bypass);
            }
            p.setParam ("preview", 0); p.setParam ("bypass", 0); p.setParam ("amount", 80); p.setMix (false);
        }

        beginTest ("The Mix button is big and always says on or off, and Mix off is one click");
        {
            {
                p.prefs->set ("keep", "no");
                FlatCheckProcessor fresh;
                expect (! fresh.mixOn());
                p.prefs->set ("keep", "yes");

                // A project from before Mix existed has no word about it, and stays off.
                juce::ValueTree old (p.apvts.state.getType());
                juce::MemoryBlock block;
                juce::AudioProcessor::copyXmlToBinary (*old.createXml(), block);
                fresh.setMix (true);
                fresh.setStateInformation (block.getData(), (int) block.getSize());
                expect (! fresh.mixOn());
            }
            m.closePanels(); m.refresh();
            auto* b = button (m, "Mix off");
            expect (b != nullptr && button (m, "Mix on") == nullptr);
            if (b != nullptr)
            {
                expect (b->getWidth() >= 80 && b->getHeight() >= 36);
                b->onClick(); m.refresh();
                expect (p.mixOn() && button (m, "Mix on") == b && b->getTitle().endsWith ("on"));
                b->onClick(); m.refresh();
                expect (! p.mixOn() && button (m, "Mix off") == b && b->getTitle().endsWith ("off"));
            }
        }

        beginTest ("The measurement source is shown, and the picker marks the version that is on");
        {
            const auto& d = *p.data;
            // Where one source is listed twice, the right one of the two is marked, after reopening too.
            for (int at = 0; at < (int) d.models.size(); ++at)
            {
                const auto& model = d.models[(size_t) at];
                juce::StringArray names;
                bool twice = false;
                for (auto& q : model.profiles) twice = ! names.addIfNotAlreadyThere (d.sources[(size_t) q.source].fullName()) || twice;
                if (! twice) continue;
                logMessage ("  same source twice: " + model.name + " (" + names.joinIntoString ("; ") + ")");
                for (int i = 0; i < (int) model.profiles.size(); ++i)
                {
                    p.chooseHeadphone (at, i);
                    juce::MemoryBlock state;
                    p.getStateInformation (state); p.setStateInformation (state.getData(), (int) state.getSize());
                    m.closePanels(); m.openPanel (m.pick);
                    expectEquals (m.pick.activeVersion (at), i);
                }
            }

            const int aria = d.find ("Moondrop Aria");
            for (int i = 0; i < (int) d.models[(size_t) aria].profiles.size(); ++i)
            {
                p.chooseHeadphone (aria, i);
                m.closePanels(); m.refresh();
                const auto from = d.sources[(size_t) d.models[(size_t) aria].profiles[(size_t) i].source].fullName();
                expect (button (m, "measured by " + from) != nullptr, from);
                m.openPanel (m.pick);
                expectEquals (m.pick.activeVersion (aria), i);
                expectEquals (m.pick.activeVersion (d.find ("Truthear Gate")), -1);
            }
            for (auto* theme : { "dark", "paper" })
            {
                p.prefs->set ("theme", theme);
                p.chooseHeadphone (aria, 3); m.closePanels(); m.refresh();
                save (shot (m), juce::String (theme) + "-version");
                m.openPanel (m.pick); m.pick.search ("aria"); m.pick.showVersions (1);
                save (shot (m), juce::String (theme) + "-pick-version");
                m.pick.search ({});
            }
            p.prefs->set ("theme", "dark");
            p.importEq ("Filter 1: ON PK Fc 100 Hz Gain 2 dB Q 1", "Moondrop Aria");
            m.closePanels(); m.refresh();
            expect (button (m, "imported EQ") != nullptr);
            m.openPanel (m.pick);
            expectEquals (m.pick.activeVersion (aria), -1);
            m.closePanels();
        }

        beginTest ("Reset everything asks first");
        {
            p.chooseHeadphone (p.data->find ("Truthear Gate")); p.setParam ("bass", 3); p.prefs->set ("range", "18");
            const auto original = p.prefs->get ("saved", {});
            p.prefs->set ("saved", "Moondrop Aria");
            const auto untouched = [&] { return p.snapshot().eq != nullptr && p.param ("bass") == 3.0f && p.prefs->get ("range", {}) == "18"; };
            for (auto* theme : { "dark", "paper" })
            {
                p.prefs->set ("theme", theme); m.refresh();
                m.openPanel (m.settings);
                button (m, "Reset everything")->onClick();
                expect (untouched() && button (m, "Reset everything") == nullptr);
                save (shot (m), juce::String (theme) + "-reset");
                button (m, "cancel")->onClick();
                expect (untouched() && button (m, "Reset everything") != nullptr && button (m, "yes, reset") == nullptr);
            }
            button (m, "Reset everything")->onClick();
            m.settings.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));     // Escape is a no, and stays on the page
            expect (untouched() && m.settings.isVisible() && button (m, "Reset everything") != nullptr);
            button (m, "Reset everything")->onClick();
            m.closePanels(); m.openPanel (m.settings);                              // so is leaving
            expect (untouched() && button (m, "yes, reset") == nullptr);
            button (m, "Reset everything")->onClick();
            button (m, "yes, reset")->onClick();
            expect (p.snapshot().eq == nullptr && p.param ("bass") == 0.0f && p.prefs->get ("range", {}) == "12");
            expectEquals (p.prefs->get ("saved", {}), juce::String ("Moondrop Aria"));
            expect (button (m, "Reset everything") != nullptr);
            p.prefs->set ("saved", original);
        }
    }
};
static WindowTests windowTests;