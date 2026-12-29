// New in 0.2.0: what comes out and when, the levels, the headroom, saved states and Mix.

#include "TestTools.h"

namespace
{
void chooseGate (FlatCheckProcessor& p)     { p.chooseHeadphone (p.data->find ("Truthear Gate")); }

float peakOf (const std::vector<float>& x, size_t from = 0)
{
    float top = 0;
    for (size_t i = from; i < x.size(); ++i) top = std::max (top, std::abs (x[i]));
    return top;
}
double toDb (double v)                      { return 20 * std::log10 (std::max (v, 1e-12)); }

Rec sine (double peakDb, size_t length, double left = 1, double right = 1, double freq = 1000, double rate = 48000)
{
    Rec in { std::vector<float> (length), std::vector<float> (length) };
    const double a = std::pow (10.0, peakDb / 20);
    for (size_t i = 0; i < length; ++i)
    {
        const double v = a * std::sin (2 * pi * freq * (double) i / rate + pi / 2);     // a sample lands on the top
        in[0][i] = (float) (v * left); in[1][i] = (float) (v * right);
    }
    return in;
}

juce::MemoryBlock stateOf (FlatCheckProcessor& p)               { juce::MemoryBlock b; p.getStateInformation (b); return b; }
void open (FlatCheckProcessor& p, const juce::MemoryBlock& b)   { p.setStateInformation (b.getData(), (int) b.getSize()); }
}

//==============================================================================
struct PathTests : juce::UnitTest
{
    PathTests() : juce::UnitTest ("Paths", "paths") {}

    void runTest() override
    {
        FlatCheckProcessor p;
        p.resetEverything();
        chooseGate (p);

        beginTest ("The old settings keep their place, and the host's bypass is Unity");
        {
            const char* const ids[] = { "amount", "aim", "bass", "treble", "preview", "bypass", "phase", "headroom", "narrow", "exportOff", "unity", "mono", "trebleStrength", "guessBass" };
            const auto& all = p.getParameters();
            expectEquals (all.size(), 14);
            for (int i = 0; i < all.size(); ++i)
                expectEquals (dynamic_cast<juce::AudioProcessorParameterWithID*> (all[i])->paramID, juce::String (ids[i]));
            expect (p.getBypassParameter() == p.apvts.getParameter ("unity"));
            const auto range = [&] (const char* id) { return p.apvts.getParameter (id)->getNormalisableRange().getRange(); };
            expect (range ("amount") == juce::Range<float> (0, 100) && range ("bass") == juce::Range<float> (-6, 6) && range ("aim") == juce::Range<float> (0, 3)
                    && range ("preview") == juce::Range<float> (0, 4) && range ("headroom") == juce::Range<float> (0, 2));
        }

        beginTest ("Unity, on before playback: the exact input from the first sample, whatever is on underneath");
        for (float phase : { 0.0f, 1.0f })
            for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            {
                p.setParam ("phase", phase); p.setParam ("preview", 1); p.setParam ("bass", 5); p.setParam ("mono", 1); p.setParam ("bypass", 1);
                p.setParam ("headroom", 2); p.setMix (true); p.setParam ("unity", 1);
                p.prepareToPlay (rate, 512);
                const auto in = noise (rate > 100000 ? 50000 : 30000, 3);
                expect (isCopy (play (p, in), in, p.getLatencySamples()), juce::String (rate) + ", phase " + juce::String (phase));
                const auto s = p.status();
                expect (s.path == Path::unity && s.settled && s.gainDb() == 0.0);
            }

        beginTest ("Unity, switched during playback: no click, says so while it moves, exact once it's there");
        for (float phase : { 0.0f, 1.0f })
        {
            p.setParam ("phase", phase); p.setParam ("unity", 0); p.setParam ("bypass", 0); p.setMix (false); p.setParam ("mono", 0); p.setParam ("preview", 0);
            p.prepareToPlay (48000, 512);
            const auto in = noise (60000, 4);
            size_t switched = 0;
            bool sawMoving = false;
            const auto out = play (p, in, [&] (size_t at)
            {
                if (at > 20000 && switched == 0) { switched = at; p.setParam ("unity", 1); }
                if (switched > 0 && at > switched && at < switched + 900) sawMoving = sawMoving || ! p.status().settled;
            });
            expect (isCopy (out, in, p.getLatencySamples(), switched + 961), "sample-exact 20 ms after the switch");
            expect (sawMoving && p.status().settled);
        }
        {
            p.setParam ("phase", 0); p.setParam ("unity", 0); p.prepareToPlay (48000, 512);
            const auto in = sine (-6, 200000, 1, 1, 100);
            size_t next = 20000; int n = 0;
            const auto out = play (p, in, [&] (size_t at) { if (at >= next) { p.setParam ("unity", (float) (++n % 2)); next += 9000; } });
            double bend = 0;
            for (size_t i = 12000; i < out[0].size(); ++i) bend = std::max (bend, (double) std::abs (out[0][i] - 2 * out[0][i - 1] + out[0][i - 2]));
            logMessage ("  largest bend while switching " + juce::String (bend, 6));
            expect (n > 15 && bend < 0.0015);
        }

        beginTest ("Protected export: exact from the first sample, even in the middle of a fade");
        for (float phase : { 0.0f, 1.0f })
        {
            p.setParam ("phase", phase); p.setParam ("exportOff", 1); p.setParam ("preview", 1); p.setParam ("unity", 0); p.setParam ("mono", 1); p.setMix (true);
            p.prepareToPlay (48000, 512);
            const auto in = noise (50000, 6);
            const auto late = (size_t) p.getLatencySamples();
            size_t started = 0;
            const auto out = play (p, in, [&] (size_t at)
            {
                // Everything is moving at once when the render starts.
                if (started == 0 && at > 15000 && at < 16500) { p.setParam ("unity", (float) (at % 2)); p.setParam ("bypass", 1); p.setParam ("amount", 50); p.buildNow(); }
                if (started == 0 && at > 16500) { started = at; p.setNonRealtime (true); }
                if (started > 0 && at > 30000) p.setParam ("bypass", (float) (at % 2));     // automation during the render
            });
            expect (started > 0 && isCopy (out, in, (int) late, started), "phase " + juce::String (phase));
            expect (p.status().path == Path::protectedExport && p.status().settled);

            // Loading a project and changing the phase in the middle of a render don't get through either.
            const auto kept = stateOf (p);
            p.prepareToPlay (48000, 512);
            int moves = 0;
            const auto rough = play (p, in, [&] (size_t at)
            {
                if (at < 5000) return;
                if (++moves % 7 == 0) p.setStateInformation (kept.getData(), (int) kept.getSize());
                p.setParam ("phase", (float) (moves % 2)); p.setParam ("amount", (float) (moves % 100)); p.setMix (moves % 3 == 0);
                p.buildNow();
            });
            expect (moves > 50 && isCopy (rough, in, (int) late));
            open (p, kept);

            // The very end too: silence pushes the last of the delayed input out.
            Rec tail = in;
            for (auto& c : tail) { std::fill (c.begin(), c.end(), 0.0f); std::copy_n (in[0].begin(), 1000, c.begin()); }
            p.prepareToPlay (48000, 512);
            expect (isCopy (play (p, tail), tail, (int) late));

            // Off: Unity still beats Compare, and otherwise the EQ is printed.
            p.setParam ("exportOff", 0); p.setParam ("unity", 1); p.setParam ("bypass", 1);
            p.prepareToPlay (48000, 512);
            expect (isCopy (play (p, in), in, (int) late) && p.status().path == Path::unity);
            p.setParam ("unity", 0);
            p.prepareToPlay (48000, 512);
            const auto g = juce::Decibels::decibelsToGain ((float) p.status().gain.compare);
            expect (isCopy (play (p, in), in, (int) late, 0, g) && p.status().path == Path::compare);
            p.setParam ("bypass", 0);
            p.prepareToPlay (48000, 512);
            expect (! isCopy (play (p, in), in, (int) late) && p.status().path == Path::monitor);
            p.setNonRealtime (false); p.setParam ("exportOff", 1); p.setParam ("amount", 100);
        }

        beginTest ("Protected export and Unity at every rate, with tiny, odd, huge and changing buffers");
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            for (int size : { 1, 3, 127, 129, 4096, 20000, 0 })
                for (bool unity : { false, true })
                {
                    p.setParam ("phase", size % 2 == 0 ? 1.0f : 0.0f); p.setParam ("unity", unity ? 1.0f : 0.0f); p.setNonRealtime (! unity);
                    p.prepareToPlay (rate, std::max (1, size));
                    const size_t length = size > 0 && size < 100 ? 3000 : 40000;
                    const auto in = noise (length, size + 1);
                    Rec out = in;
                    juce::MidiBuffer midi;
                    juce::Random r (5);
                    for (size_t at = 0; at < length;)
                    {
                        const int n = (int) std::min (length - at, (size_t) (size > 0 ? size : 1 + r.nextInt (6000)));
                        float* where[] = { out[0].data() + at, out[1].data() + at };
                        juce::AudioBuffer<float> b (where, 2, n);
                        p.processBlock (b, midi);
                        at += (size_t) n;
                    }
                    expect (isCopy (out, in, p.getLatencySamples()), juce::String (rate) + ", " + juce::String (size));
                }
        p.setNonRealtime (false); p.setParam ("unity", 0); p.setParam ("phase", 0);

        beginTest ("Switches made while stopped are complete when playback starts");
        {
            PlayButton button;
            p.setPlayHead (&button);
            p.setParam ("phase", 0); p.setMix (false); p.setParam ("mono", 0); p.setParam ("preview", 0); p.setParam ("unity", 0);
            p.prepareToPlay (48000, 512);
            play (p, noise (4000));
            p.setParam ("unity", 1);
            button.on = true;
            const auto in = noise (4000, 8);
            expect (isCopy (play (p, in), in, 0));
            p.setParam ("unity", 0);

            beginTest ("A new phase waits until playback stops, then changes without mixing two delays");
            p.prepareToPlay (48000, 512);
            play (p, noise (4000));
            p.setParam ("phase", 1); p.buildNow();
            play (p, noise (20000));
            auto s = p.status();
            expect (s.phasePending && s.gain.phase == Phase::lowDelay && s.gain.latency == 0 && p.getLatencySamples() == 0);
            p.setParam ("bass", 3); p.buildNow();                       // other changes still go through, in the old phase
            play (p, noise (20000));
            expect (p.status().phasePending && p.status().gain.phase == Phase::lowDelay && ! p.status().pending);
            button.on = false;
            play (p, noise (1000));
            p.buildNow();
            const auto x = noise (60000, 9);
            const auto out = play (p, x);
            s = p.status();
            expect (! s.phasePending && s.settled && s.gain.phase == Phase::linear && s.gain.latency == 8192);
            size_t silentAt = 0;
            for (size_t i = 100; i < 20000 && silentAt == 0; ++i) if (out[0][i] == 0 && out[1][i] == 0) silentAt = i;
            expect (silentAt > 0, "it goes through silence");
            p.setPlayHead (nullptr);
            p.setParam ("phase", 0); p.setParam ("bass", 0);
        }

        beginTest ("Switches that need no new filter don't build one");
        {
            p.prepareToPlay (48000, 512);
            play (p, noise (5000)); p.buildNow();
            const int before = p.filtersBuilt.load();
            for (auto* id : { "bypass", "unity", "mono", "narrow", "exportOff" })
                for (int i = 0; i < 4; ++i) { p.setParam (id, (float) (i % 2)); play (p, noise (600)); p.buildNow(); juce::Thread::sleep (20); }
            for (int i = 0; i < 20; ++i) { p.mixIn.takeLive (0); p.monitorOut.clear(); p.status(); }
            expectEquals (p.filtersBuilt.load(), before);
            p.setParam ("narrow", 1); p.setParam ("exportOff", 1); p.setParam ("bypass", 0); p.setParam ("unity", 0);

            // Many quick edits turn into far fewer builds, and the last one wins.
            for (int i = 0; i <= 200; ++i) p.setParam ("amount", (float) (i % 100));
            p.setParam ("amount", 42); p.buildNow();
            logMessage ("  202 quick edits made " + juce::String (p.filtersBuilt.load() - before) + " filters");
            expect (p.filtersBuilt.load() - before < 60);
            play (p, noise (12000)); play (p, noise (12000));
            expect (! p.status().pending);
            expectWithinAbsoluteError (p.status().gain.total(), gains (p).total(), 1e-9);
            p.setParam ("amount", 100);
        }

        beginTest ("Mono: opposite sides cancel, and it never narrows twice");
        {
            const auto side = [&] (float preview, float mono)
            {
                p.setParam ("preview", preview); p.setParam ("mono", mono);
                p.prepareToPlay (48000, 512);
                const auto out = play (p, sine (-6, 20000, 1, -1));
                return std::max (peakOf (out[0], 8000), peakOf (out[1], 8000));
            };
            const auto normal = side (0, 0);
            expect (normal > 0.1f && side (0, 1) < 1e-6f && side (1, 0) < 1e-6f && side (3, 1) < 1e-6f);
            const auto laptop = side (3, 0);
            p.setParam ("narrow", 0);
            expectWithinAbsoluteError (laptop / side (3, 0), 0.4f, 0.001f);
            p.setParam ("narrow", 1); p.setParam ("mono", 0); p.setParam ("preview", 0);
        }

        beginTest ("Holding a preview: plays while held, saves nothing, and goes back");
        {
            const auto before = stateOf (p);
            p.audition (2);
            expect (p.snapshot().settings.preview == Preview::car && p.param ("preview") == 0.0f);
            expect (stateOf (p) == before);
            p.audition (-1);
            expect (p.snapshot().settings.preview == Preview::none);
        }

        beginTest ("The audio thread allocates nothing");
        expectEquals (allocations.load(), 0);
    }
};
static PathTests pathTests;

//==============================================================================
struct LevelTests : juce::UnitTest
{
    LevelTests() : juce::UnitTest ("Levels", "levels") {}

    void runTest() override
    {
        FlatCheckProcessor p;
        p.resetEverything();
        const auto in = [&] (int c) { return toDb (p.mixIn.highest (c)); };
        const auto out = [&] (int c) { return toDb (p.monitorOut.highest (c)); };

        beginTest ("A sine at -6.50 dBFS reads the same in and out when nothing is on");
        for (int channels : { 2, 1 })
        {
            juce::AudioProcessor::BusesLayout l;
            const auto set = channels == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::mono();
            l.inputBuses.add (set); l.outputBuses.add (set);
            expect (p.setBusesLayout (l));
            p.prepareToPlay (48000, 512);
            const auto x = sine (-6.5, 48000);
            juce::MidiBuffer midi;
            for (int at = 0; at + 480 <= 48000; at += 480)
            {
                juce::AudioBuffer<float> b (channels, 480);
                for (int c = 0; c < channels; ++c) b.copyFrom (c, 0, x[(size_t) c].data() + at, 480);
                p.processBlock (b, midi);
            }
            expectEquals (p.mixIn.numChannels(), channels);
            expectEquals (p.monitorOut.numChannels(), channels);
            for (int c = 0; c < channels; ++c) { expectWithinAbsoluteError (in (c), -6.5, 0.05); expectWithinAbsoluteError (out (c), -6.5, 0.05); }
            if (channels == 1) expectEquals (p.mixIn.highest (1), 0.0f);
        }
        {
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::stereo()); l.outputBuses.add (juce::AudioChannelSet::stereo());
            expect (p.setBusesLayout (l));
        }

        beginTest ("Only 3 dB of headroom: in -6.50, monitor -9.50, compare -9.50, unity -6.50");
        {
            p.setParam ("headroom", 2);
            const auto level = [&] (float compare, float unity)
            {
                p.setParam ("bypass", compare); p.setParam ("unity", unity);
                p.prepareToPlay (48000, 512);
                play (p, sine (-6.5, 48000));
                expectWithinAbsoluteError (in (0), -6.5, 0.05);
                return out (0);
            };
            const double monitor = level (0, 0), compare = level (1, 0), unity = level (0, 1);
            logMessage ("  monitor " + dB (monitor) + ", compare " + dB (compare) + ", unity " + dB (unity));
            expectWithinAbsoluteError (monitor, -9.5, 0.05); expectWithinAbsoluteError (compare, -9.5, 0.05); expectWithinAbsoluteError (unity, -6.5, 0.001);
            const auto s = p.status();
            expect (s.gain.trim == 0.0 && s.gain.headroom == -3.0 && s.gain.match == 0.0);
            p.setParam ("unity", 0); p.setParam ("headroom", 0);
        }

        beginTest ("Left only, right only, silence, quiet, over, and clearing");
        {
            p.prepareToPlay (48000, 512);
            play (p, sine (-12, 20000, 1, 0));
            expectWithinAbsoluteError (in (0), -12.0, 0.05); expectEquals (p.mixIn.highest (1), 0.0f); expectEquals (p.monitorOut.highest (1), 0.0f);
            p.prepareToPlay (48000, 512);
            expectEquals (p.mixIn.highest (0), 0.0f, "preparing clears it");
            play (p, sine (-12, 20000, 0, 1));
            expectEquals (p.mixIn.highest (0), 0.0f); expectWithinAbsoluteError (out (1), -12.0, 0.05);

            p.mixIn.clear(); p.monitorOut.clear();
            play (p, sine (-90, 20000));
            expectWithinAbsoluteError (in (0), -90.0, 0.05);
            expect (p.mixIn.highest (0) > 0, "quiet isn't silence");

            p.mixIn.clear();
            play (p, sine (0, 20000));
            expect (! p.mixIn.wentOver (0), "exactly full scale isn't over");
            play (p, sine (3, 20000, 1, 0.1));
            expect (p.mixIn.wentOver (0) && ! p.mixIn.wentOver (1));
            expectWithinAbsoluteError (in (0), 3.0, 0.05);
            play (p, sine (-20, 20000));
            expect (p.mixIn.wentOver (0), "over stays until cleared");
            p.mixIn.clear();
            expect (! p.mixIn.wentOver (0) && p.mixIn.highest (0) == 0.0f);
        }

        beginTest ("One loud sample is caught wherever the blocks are cut");
        for (int size : { 1, 7, 64, 512, 5000 })
            for (int at : { 0, size - 1, size, 2 * size + size / 2 })
            {
                p.prepareToPlay (48000, size);
                juce::MidiBuffer midi;
                for (int start = 0; start < 3 * size; start += size)
                {
                    juce::AudioBuffer<float> b (2, size);
                    b.clear();
                    if (at >= start && at < start + size) b.setSample (0, at - start, 0.75f);
                    p.processBlock (b, midi);
                }
                expectEquals (p.mixIn.highest (0), 0.75f); expectEquals (p.monitorOut.highest (0), 0.75f);
            }

        beginTest ("The window can come and go: nothing old jumps, the maximum stays");
        {
            p.prepareToPlay (48000, 512);
            play (p, sine (-3, 10000));
            p.mixIn.dropLive();                     // what opening the window does
            expectEquals (p.mixIn.takeLive (0), 0.0f);
            expectWithinAbsoluteError (in (0), -3.0, 0.05);
        }

        beginTest ("Bars hold 0.3 s and fall 24 dB a second at any screen rate");
        for (double fps : { 10.0, 30.0, 60.0, 144.0 })
        {
            BarMotion b;
            b.update (1.0f, 1 / fps);
            expectEquals (b.level, 0.0);
            double t = 0;
            while (t < 0.299 - 1 / fps) { b.update (0, 1 / fps); t += 1 / fps; }
            expectEquals (b.level, 0.0, "still held");
            while (t < 1.3 - 1e-9) { const double step = std::min (1 / fps, 1.3 - t); b.update (0, step); t += step; }
            expectWithinAbsoluteError (b.level, -24.0, 0.01, juce::String (fps) + " fps");
        }

        beginTest ("The gain shown is the gain applied");
        {
            chooseGate (p);
            for (int h = 0; h < 3; ++h)
            {
                p.setParam ("headroom", (float) h); p.setParam ("bass", 2);
                const Measured m (p, 48000);
                const auto g = p.status().gain;
                const auto bands = p.snapshot().eq->bands;
                const double real = m.db (1000) - referenceDb (bands, 1000) - referenceDb ({ { BandType::lowShelf, 150, 2, 0.6 } }, 1000);
                expectWithinAbsoluteError (g.total(), real, 0.02);
                expectWithinAbsoluteError (g.trim + g.headroom + g.match, g.total(), 1e-12);
                expectWithinAbsoluteError (m.db (g.loudestFreq), g.headroom, 0.02, "the named frequency really is the loudest");
            }
            p.setParam ("headroom", 0); p.setParam ("bass", 0);
        }
        beginTest ("The audio thread allocates nothing");
        expectEquals (allocations.load(), 0);
    }
};
static LevelTests levelTests;

//==============================================================================
struct HeadroomTests : juce::UnitTest
{
    HeadroomTests() : juce::UnitTest ("Headroom", "headroom") {}

    /** The largest steady gain, found by a separate sweep: one frequency at a time straight from
        the samples (Goertzel), on a log grid, closely around every band, and at both ends. */
    static std::pair<double, double> sweep (const std::vector<float>& h, const std::vector<Band>& bands, double rate)
    {
        size_t last = h.size();
        while (last > 1 && std::abs (h[last - 1]) < 1e-9f) --last;
        size_t first = 0;
        while (first + 1 < last && std::abs (h[first]) < 1e-9f) ++first;
        const auto at = [&] (double f)
        {
            const double k = 2 * std::cos (2 * pi * f / rate);
            double a = 0, b = 0;
            for (size_t i = first; i < last; ++i) { const double c = h[i] + k * a - b; b = a; a = c; }
            return 10 * std::log10 (std::max (1e-30, a * a + b * b - k * a * b));
        };
        std::pair<double, double> best { -300, 0 };
        const auto test = [&] (double f) { if (f > 0 && f < rate / 2) if (const double v = at (f); v > best.first) best = { v, f }; };
        for (int i = 0; i <= 250; ++i) test (4 * std::pow (rate / 2 / 4, i / 250.0));
        for (auto& b : bands)
        {
            if (b.type != BandType::peak || bands.size() > 12) continue;
            for (int i = -20; i <= 20; ++i) test (b.freq * (1 + i / 20.0 / b.q));
        }
        const double middle = best.second;
        for (int i = -20; i <= 20; ++i) test (middle * (1 + i * 0.0008));
        double dc = 0, edge = 0;
        for (size_t i = 0; i < h.size(); ++i) { dc += h[i]; edge += i % 2 == 0 ? h[i] : -h[i]; }
        for (double v : { dc, edge }) if (toDb (std::abs (v)) > best.first) best = { toDb (std::abs (v)), 0 };
        return best;
    }

    static EqPtr eqOf (std::vector<Band> b) { auto e = std::make_shared<LoadedEq>(); e->bands = std::move (b); e->imported = true; return e; }

    void runTest() override
    {
        juce::SharedResourcePointer<HeadphoneData> data;

        beginTest ("The case that slipped through: one very narrow peak");
        {
            const auto e = eqOf ({ { BandType::peak, 18000, 12, 50 } });
            Settings s;
            s.phase = Phase::linear;
            auto old = s;
            old.legacy = true;
            const auto before = finishImpulse (SoundCurve (e, old, *data), 0, 48000), after = finishImpulse (SoundCurve (e, s, *data), 0, 48000);
            const auto was = sweep (before.samples, e->bands, 48000), is = sweep (after.samples, e->bands, 48000);
            logMessage ("  0.1.1: trim " + dB (before.gain.trim) + ", loudest " + dB (was.first) + " at " + juce::String (was.second, 0) + " Hz");
            logMessage ("  0.2.0: trim " + dB (after.gain.trim) + ", loudest " + dB (is.first) + " at " + juce::String (is.second, 0) + " Hz");
            expectWithinAbsoluteError (before.gain.trim, -2.14, 0.05);
            expectWithinAbsoluteError (was.first, 9.74, 0.1);
            expect (is.first <= 0.05 && is.first > -0.05);
            expectWithinAbsoluteError (before.gain.loudestNow, was.first, 0.02, "an old project can say how far over it is");
        }

        beginTest ("Nothing goes past the headroom: difficult EQs, both phases, high rates");
        {
            const std::vector<std::pair<const char*, std::vector<Band>>> hard {
                { "5 Hz", { { BandType::peak, 5, 12, 2 } } },
                { "narrow neighbours", { { BandType::peak, 8000, 9, 30 }, { BandType::peak, 8120, 9, 30 }, { BandType::peak, 8250, 9, 30 } } },
                { "narrow bass", { { BandType::peak, 40, 9, 12 }, { BandType::peak, 43, 9, 12 } } },
                { "shelves", { { BandType::lowShelf, 60, 14, 0.7 }, { BandType::highShelf, 15000, 12, 0.7 } } },
                { "near the edge", { { BandType::peak, 21500, 15, 20 } } },
                { "extreme", { { BandType::peak, 1000, 40, 50 }, { BandType::peak, 1000, 40, 50 }, { BandType::lowShelf, 100, -40, 0.7 } } } };
            double worst = -99;
            for (auto& [label, bands] : hard)
                for (auto phase : { Phase::lowDelay, Phase::linear })
                    for (double rate : { 44100.0, 48000.0, 192000.0 })
                    {
                        if (rate > 50000 && std::strcmp (label, "narrow bass") == 0) continue;      // the longest filter: minutes to sweep
                        Settings s;
                        s.phase = phase;
                        s.headroom = 1;
                        const auto h = finishImpulse (SoundCurve (eqOf (bands), s, *data), 0, rate);
                        const juce::String what = juce::String (label) + ", " + juce::String (rate) + (phase == Phase::linear ? ", linear" : ", low delay");
                        expect (h.usable, what);
                        const double top = sweep (h.samples, bands, rate).first;
                        worst = std::max (worst, top + 1);
                        expect (top <= -1 + 0.05, what + ": " + dB (top));
                        expectWithinAbsoluteError (h.gain.loudestNow, -1.0, 1e-6, what);
                    }
            logMessage ("  furthest past the headroom: " + dB (worst));
        }

        beginTest ("Real headphones keep the level they had");
        {
            double most = 0, least = 0;
            juce::String who;
            int count = 0;
            for (size_t i = 0; i < data->models.size(); i += 37)
            {
                auto e = std::make_shared<LoadedEq>();
                e->bands = data->models[i].profiles[0].bands;
                e->target = data->targets[(size_t) data->models[i].profiles[0].target];
                const SoundCurve c (e, {}, *data);
                const double change = finishImpulse (c, 0, 48000).gain.trim - c.preampDb();
                if (std::abs (change) > std::max (most, -least)) who = data->models[i].name;
                most = std::max (most, change); least = std::min (least, change);
                ++count;
            }
            logMessage ("  " + juce::String (count) + " headphones: trim moved by " + dB (least) + " to " + dB (most) + " (" + who + ")");
            expect (count > 150 && most < 0.05 && least > -0.05);
        }

        beginTest ("Numbers that make no sense are turned away, and the last good sound stays");
        {
            const double nan = std::numeric_limits<double>::quiet_NaN();
            expect (! finishImpulse (SoundCurve (eqOf ({ { BandType::peak, 1000, nan, 1 } }), {}, *data), 0, 48000).usable);
            std::vector<Band> many (500, { BandType::peak, 1000, 40, 0.5 });
            const auto h = finishImpulse (SoundCurve (eqOf (many), {}, *data), 0, 48000);
            expect (! h.usable || h.gain.loudestNow <= 0.05, "500 times +40 dB is more than numbers can hold: refused, or safe");
            many.resize (30);
            const auto k = finishImpulse (SoundCurve (eqOf (many), {}, *data), 0, 48000);
            expect (k.usable && std::isfinite (k.gain.trim) && k.gain.loudestNow <= 0.05, "30 times +40 dB");
        }

        beginTest ("Nothing on is exactly nothing");
        {
            for (auto phase : { Phase::lowDelay, Phase::linear })
            {
                Settings s;
                s.phase = phase;
                const auto h = finishImpulse (SoundCurve (nullptr, s, *data), 0, 48000);
                expect (h.gain.total() == 0.0 && h.samples[h.samples.size() / 2] == 1.0f);
            }
            FlatCheckProcessor p;
            p.resetEverything();
            const auto in = noise (30000);
            for (float phase : { 0.0f, 1.0f })
            {
                p.setParam ("phase", phase);
                p.prepareToPlay (48000, 512);
                const auto out = play (p, in);
                const auto late = (size_t) p.getLatencySamples();
                float off = 0;
                for (size_t i = late; i < in[0].size(); ++i) off = std::max (off, std::abs (out[0][i] - in[0][i - late]));
                expect (off < 2e-6f, "off by " + juce::String (off, 9));
            }
        }

        beginTest ("How long building takes");
        {
            const auto gate = std::make_shared<LoadedEq>();
            gate->bands = data->models[(size_t) data->find ("Truthear Gate")].profiles[0].bands;
            const auto time = [&] (const char* what, EqPtr e, double rate, Phase phase)
            {
                Settings s;
                s.phase = phase;
                auto o = s;
                o.legacy = true;
                const auto run = [&] (const Settings& q)
                {
                    double best = 1e9;
                    for (int i = 0; i < 3; ++i)
                    {
                        const auto t = juce::Time::getMillisecondCounterHiRes();
                        const SoundCurve c (e, q, *data);
                        if (q.legacy) makeImpulse (c, c.preampDb(), phase, rate); else finishImpulse (c, 0, rate);
                        best = std::min (best, juce::Time::getMillisecondCounterHiRes() - t);
                    }
                    return best;
                };
                const double was = run (o), is = run (s);
                const auto n = finishImpulse (SoundCurve (e, s, *data), 0, rate).samples.size();
                size_t fft = 1024;
                while (fft < 4 * n) fft *= 2;
                logMessage ("  " + juce::String (what) + ": 0.1.1 " + juce::String (was, 1) + " ms, now " + juce::String (is, 1) + " ms, "
                            + juce::String ((double) fft * 28 / 1048576, 1) + " MB more while measuring");   // samples, twiddles and order table
                expect (is < 2000);
            };
            time ("48 kHz low delay", gate, 48000, Phase::lowDelay);
            time ("48 kHz linear", gate, 48000, Phase::linear);
            time ("192 kHz low delay", gate, 192000, Phase::lowDelay);
            time ("192 kHz, narrow bass (longest)", eqOf ({ { BandType::peak, 40, 9, 12 } }), 192000, Phase::lowDelay);
        }
    }
};
static HeadroomTests headroomTests;

//==============================================================================
struct StateTests : juce::UnitTest
{
    StateTests() : juce::UnitTest ("States", "states") {}

    double response (FlatCheckProcessor& p, double f)   { const auto s = p.snapshot(); return SoundCurve (s.eq, s.settings, *p.data).db (f); }

    void runTest() override
    {
        FlatCheckProcessor p;
        p.resetEverything();
        chooseGate (p);
        const auto bands = p.snapshot().eq->bands;
        const std::vector<Band> eight { { BandType::lowShelf, 105, 8, 0.7 } }, four { { BandType::lowShelf, 105, 4, 0.7 } };
        const auto taper = [] (double f, double k) { const double x = juce::jlimit (0.0, 1.0, std::log (f / 6000) / std::log (8.0 / 6)); return 1 - (1 - k) * x * x * (3 - 2 * x); };

        beginTest ("Mix: Less bass once, half above 8 kHz, and every control still counts");
        {
            expectEquals (p.snapshot().eq->target.totalBoost(), 8.0);
            p.setParam ("amount", 80); p.setMix (true);
            expect (p.mixOn() && ! p.mixIsEdited() && p.param ("aim") == 2.0f && p.param ("trebleStrength") == 50.0f && p.param ("amount") == 80.0f);
            const auto want = [&] (double f, double amount, double strength) { return amount * taper (f, strength) * (referenceDb (bands, f) - referenceDb (eight, f) + referenceDb (four, f)); };
            const double gap = worstGap (Measured (p, 48000), [&] (double f) { return want (f, .8, .5); }, preamp (p));
            logMessage ("  off by " + dB (gap));
            expect (gap < 0.1);
            expectWithinAbsoluteError (taper (6000, .5), 1.0, 1e-12); expectWithinAbsoluteError (taper (8000, .5), 0.5, 1e-12); expectWithinAbsoluteError (taper (20000, .5), 0.5, 1e-12);

            p.setParam ("amount", 40); p.setParam ("trebleStrength", 20);
            expect (p.mixIsEdited() && worstGap (Measured (p, 48000), [&] (double f) { return want (f, .4, .2); }, preamp (p)) < 0.1);
            p.setMix (false);
            expect (! p.mixOn() && p.param ("aim") == 0.0f && p.param ("trebleStrength") == 100.0f && p.param ("amount") == 40.0f);

            p.setParam ("aim", 3); p.setMix (true); p.useAutoEq();
            expect (! p.mixOn() && p.param ("aim") == 0.0f && p.param ("amount") == 100.0f);
            expect (worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (bands, f); }, preamp (p)) < 0.1);
        }

        beginTest ("Amount at 0% removes the headphone part, not your own controls");
        {
            p.setMix (true); p.setParam ("amount", 0);
            for (double f : { 20.0, 105.0, 3000.0, 9000.0 }) expectEquals (response (p, f), 0.0);
            expectEquals (gains (p).total(), 0.0);
            p.setParam ("bass", 4); p.setParam ("preview", 2);
            for (double f : { 30.0, 450.0, 9000.0 })
                expectWithinAbsoluteError (response (p, f), referenceDb ({ { BandType::lowShelf, 150, 4, 0.6 } }, f) + SoundCurve::previewDb (Preview::car, f), 1e-6);
            p.setParam ("bass", 0); p.setParam ("preview", 0); p.setParam ("amount", 100); p.setMix (false);
        }

        beginTest ("An unknown target: nothing is guessed until asked");
        {
            p.importEq ("Filter 1: ON LSC Fc 105 Hz Gain 5 dB Q 0.7\nFilter 2: ON PK Fc 9000 Hz Gain -4 dB Q 1", "x");
            const auto mine = p.snapshot().eq->bands;
            p.setMix (true);
            auto s = p.snapshot();
            expect (SoundCurve (s.eq, s.settings, *p.data).aimInUse() == Aim::autoEq);
            expectWithinAbsoluteError (response (p, 30), referenceDb (mine, 30), 1e-6, "bass untouched");
            expectWithinAbsoluteError (response (p, 9000), referenceDb (mine, 9000) / 2, 1e-6);
            p.setEstimateBass (true);
            s = p.snapshot();
            const SoundCurve guessed (s.eq, s.settings, *p.data);
            logMessage ("  guessed a boost of " + dB (guessed.bassBoost()) + " for a 5 dB shelf");
            expect (guessed.aimInUse() == Aim::lessBass && guessed.bassBoost() > 3 && guessed.bassBoost() <= 6);
            expectWithinAbsoluteError (response (p, 30), referenceDb (mine, 30) - referenceDb ({ { BandType::lowShelf, 105, guessed.bassBoost(), 0.7 } }, 30)
                                                         + referenceDb ({ { BandType::lowShelf, 105, guessed.bassBoost() / 2, 0.7 } }, 30), 1e-6);
            p.setMix (false);
            expectEquals (p.param ("guessBass"), 0.0f);
        }

        beginTest ("New projects come back whole");
        {
            chooseGate (p);
            p.setParam ("amount", 61); p.setParam ("aim", 3); p.setMix (true); p.setParam ("trebleStrength", 33); p.setParam ("mono", 1); p.setParam ("unity", 1); p.setParam ("bypass", 1);
            const auto state = stateOf (p);
            FlatCheckProcessor q;
            open (q, state);
            expect (stateOf (q) == state && ! q.isLegacy() && q.mixOn() && q.mixIsEdited());
            expect (q.param ("unity") == 1.0f && q.param ("mono") == 1.0f && q.param ("bypass") == 1.0f, "a project keeps what it was listening to");
            expect (q.snapshot().settings == p.snapshot().settings);
            q.setMix (false);
            expect (q.param ("aim") == 3.0f && q.param ("trebleStrength") == 100.0f, "Mix off still knows the way back after reopening");
            q.prepareToPlay (48000, 512); q.setParam ("unity", 0); q.setParam ("bypass", 0);
            q.prepareToPlay (48000, 512);
            expect (q.status().gain.total() <= 0 && q.status().gain.loudestNow <= 0.05, "no surprise gain");
        }

        beginTest ("Old projects: recognised, not changed by saving, and nothing leaks in");
        {
            const auto all = juce::parseXML (juce::File (FLATCHECK_FIXTURES).getChildFile ("v011.xml"));
            const auto fixture = [&] (const char* which)
            {
                juce::MemoryBlock b;
                b.fromBase64Encoding (all->getChildByAttribute ("name", which)->getChildByName ("STATE")->getAllSubText());
                return b;
            };
            FlatCheckProcessor q;
            q.resetEverything();
            q.setParam ("unity", 1); q.setParam ("mono", 1); q.setParam ("trebleStrength", 10); q.setParam ("guessBass", 1);
            open (q, fixture ("mix-low-amount"));
            expect (q.isLegacy() && q.mixOn() && q.param ("unity") == 0.0f && q.param ("mono") == 0.0f && q.param ("trebleStrength") == 100.0f && q.param ("guessBass") == 0.0f);
            expect (q.param ("amount") == 35.0f && q.param ("aim") == 3.0f);
            FlatCheckProcessor again;
            open (again, stateOf (q));
            expect (again.isLegacy() && again.snapshot().settings == q.snapshot().settings && again.snapshot().match == q.snapshot().match);

            beginTest ("Old bypass automation means matched dry, Unity is separate, and the host's bypass is Unity");
            open (q, fixture ("bypass-automation"));
            const auto in = noise (20000);
            q.setParam ("bypass", 1); q.prepareToPlay (48000, 512);
            const auto g = juce::Decibels::decibelsToGain ((float) q.status().gain.compare);
            expect (g < 0.9f && isCopy (play (q, in), in, 0, 0, g) && q.status().path == Path::compare);
            q.getBypassParameter()->setValueNotifyingHost (1.0f); q.prepareToPlay (48000, 512);
            expect (isCopy (play (q, in), in, 0) && q.status().path == Path::unity && q.param ("bypass") == 1.0f);

            beginTest ("Converting: says what changes, does that, and Mix off gives the old settings back");
            open (q, fixture ("mix-low-amount"));
            const auto words = q.conversionSummary();
            for (auto& line : words) logMessage ("  " + line);
            expect (words.size() >= 4 && q.isLegacy(), "asking changes nothing");
            q.convertToNew();
            expect (! q.isLegacy() && q.mixOn() && ! q.mixIsEdited() && q.param ("amount") == 100.0f && q.param ("aim") == 2.0f && q.conversionSummary().isEmpty());
            expect (words.joinIntoString (" ").contains (" to " + juce::String (gains (q).total(), 1) + " dB"));
            q.setMix (false);
            expect (q.param ("amount") == 35.0f && q.param ("aim") == 3.0f);
            open (q, fixture ("mix-unknown")); q.convertToNew();
            expect (q.param ("guessBass") == 1.0f);
            open (q, fixture ("normal"));
            const auto before = q.snapshot(); const double was = response (q, 3000);
            q.convertToNew();
            expectWithinAbsoluteError (response (q, 3000), was, 1e-9);
            expect (q.snapshot().eq == before.eq && q.param ("amount") == 80.0f);
        }

        beginTest ("The remembered setup is a new session: converted, and nothing left on by accident");
        {
            const auto all = juce::parseXML (juce::File (FLATCHECK_FIXTURES).getChildFile ("v011.xml"));
            juce::MemoryBlock b;
            b.fromBase64Encoding (all->getChildByAttribute ("name", "mix-low-amount")->getChildByName ("STATE")->getAllSubText());
            auto xml = juce::AudioProcessor::getXmlFromBinary (b.getData(), (int) b.getSize());
            auto t = juce::ValueTree::fromXml (*xml);
            for (auto* id : { "bypass", "preview" }) t.getChildWithProperty ("id", id).setProperty ("value", 1.0f, nullptr);
            p.prefs->set ("lastSetup", t.toXmlString());
            {
                FlatCheckProcessor fresh;
                expect (! fresh.isLegacy() && fresh.mixOn() && fresh.param ("bypass") == 0.0f && fresh.param ("preview") == 0.0f);
            }
            p.setParam ("unity", 1); p.setParam ("mono", 1); p.setParam ("bypass", 1); p.setParam ("preview", 3); p.rememberSetup();
            FlatCheckProcessor fresh;
            for (auto* id : { "unity", "mono", "bypass", "preview" }) expectEquals (fresh.param (id), 0.0f, id);
            p.prefs->set ("lastSetup", {});
        }
    }
};
static StateTests stateTests;
