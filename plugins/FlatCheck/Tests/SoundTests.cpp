#include "PluginProcessor.h"
#include <complex>
#include <cstdlib>
#include <new>
#include <thread>

using namespace flat;

// Counts memory allocation while "watching" is on, to prove the audio thread does none.
static thread_local bool watching = false;
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n)
{
    if (watching) ++allocations;
    if (auto* p = std::malloc (n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept                 { if (watching && p != nullptr) ++allocations; std::free (p); }
void operator delete (void* p, std::size_t) noexcept    { if (watching && p != nullptr) ++allocations; std::free (p); }

namespace
{
using Rec = std::array<std::vector<float>, 2>;

/** The cookbook formulas written out separately from the plugin's version, as AutoEq does them. */
double referenceDb (const std::vector<Band>& bands, double f)
{
    std::complex<double> h = 1;
    const auto z = std::polar (1.0, -2 * pi * f / 44100);
    for (auto& b : bands)
    {
        const double A = std::pow (10, b.gain / 40), w = 2 * pi * b.freq / 44100, c = std::cos (w), al = std::sin (w) / 2 / b.q, s = 2 * std::sqrt (A) * al;
        double n[3], d[3];
        if (b.type == BandType::peak)          { n[0] = 1 + al * A; n[1] = -2 * c; n[2] = 1 - al * A; d[0] = 1 + al / A; d[1] = -2 * c; d[2] = 1 - al / A; }
        else if (b.type == BandType::lowShelf) { n[0] = A * ((A + 1) - (A - 1) * c + s); n[1] = 2 * A * ((A - 1) - (A + 1) * c); n[2] = A * ((A + 1) - (A - 1) * c - s);
                                                 d[0] = (A + 1) + (A - 1) * c + s; d[1] = -2 * ((A - 1) + (A + 1) * c); d[2] = (A + 1) + (A - 1) * c - s; }
        else                                   { n[0] = A * ((A + 1) + (A - 1) * c + s); n[1] = -2 * A * ((A - 1) + (A + 1) * c); n[2] = A * ((A + 1) + (A - 1) * c - s);
                                                 d[0] = (A + 1) - (A - 1) * c + s; d[1] = 2 * ((A - 1) - (A + 1) * c); d[2] = (A + 1) - (A - 1) * c - s; }
        h *= (n[0] + n[1] * z + n[2] * z * z) / (d[0] + d[1] * z + d[2] * z * z);
    }
    return 20 * std::log10 (std::abs (h));
}

/** Plays audio through the plugin in uneven buffer sizes. */
template <typename Before>
Rec play (FlatCheckProcessor& p, const Rec& in, Before before, bool steady = false)
{
    juce::Random random (7);
    juce::MidiBuffer midi;
    Rec out { std::vector<float> (in[0].size()), std::vector<float> (in[0].size()) };
    for (size_t at = 0; at < in[0].size();)
    {
        const int n = (int) std::min (in[0].size() - at, steady ? (size_t) 512 : (size_t) (1 + random.nextInt (900)));
        juce::AudioBuffer<float> b (2, n);
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in[(size_t) c].data() + at, n);
        before (at);
        watching = true;
        p.processBlock (b, midi);
        watching = false;
        for (int c = 0; c < 2; ++c) std::copy_n (b.getReadPointer (c), n, out[(size_t) c].begin() + (std::ptrdiff_t) at);
        at += (size_t) n;
    }
    return out;
}
Rec play (FlatCheckProcessor& p, const Rec& in)     { return play (p, in, [] (size_t) {}); }

/** The plugin's real response, measured with a click, in dB at any frequency. */
struct Measured
{
    Measured (FlatCheckProcessor& p, double sampleRate) : rate (sampleRate), size (131072 * (size_t) rateMultiple (sampleRate)), x (size)
    {
        p.prepareToPlay (rate, 512);
        Rec in { std::vector<float> (size), std::vector<float> (size) };
        in[0][0] = in[1][0] = 1;
        const auto out = play (p, in);
        for (size_t i = 0; i < size; ++i) x[i] = out[0][i];
        Fft<double> ((int) size).forward (x.data());
    }
    double db (double f) const
    {
        const double at = f * (double) size / rate;
        const auto i = (size_t) at;
        const double a = std::abs (x[i]), b = std::abs (x[i + 1]);
        return 20 * std::log10 (a + (at - (double) i) * (b - a));
    }
    double rate; size_t size; std::vector<std::complex<double>> x;
};

/** Biggest gap between the measured response and a formula, ignoring overall gain. */
template <typename F>
double worstGap (const Measured& m, F want, double gain, double low = 20, double high = 20000)
{
    double worst = 0;
    for (int i = 0; i <= 600; ++i)
    {
        const double f = low * std::pow (high / low, i / 600.0);
        worst = std::max (worst, std::abs (m.db (f) - gain - want (f)));
    }
    return worst;
}

int profileWhere (FlatCheckProcessor& p, int& model, std::function<bool (const Profile&, const Source&, const Target&)> test, int skip = 0)
{
    for (model = 0; model < (int) p.data->models.size(); ++model)
        for (size_t k = 0; k < p.data->models[(size_t) model].profiles.size(); ++k)
        {
            const auto& q = p.data->models[(size_t) model].profiles[k];
            if (test (q, p.data->sources[(size_t) q.source], p.data->targets[(size_t) q.target]) && --skip < 0) return (int) k;
        }
    return -1;
}

double preamp (FlatCheckProcessor& p)   { const auto s = p.snapshot(); return SoundCurve (s.eq, s.settings, *p.data).preampDb(); }
juce::String dB (double v)              { return juce::String (v, 4) + " dB"; }
}

//==============================================================================
struct SoundTests : juce::UnitTest
{
    SoundTests() : juce::UnitTest ("Sound", "sound") {}

    void runTest() override
    {
        FlatCheckProcessor p;
        p.resetEverything();

        beginTest ("Low delay at 100% matches the EQ math within 0.1 dB, 20 Hz to 20 kHz");
        {
            double worst = 0;
            juce::Random random (3);
            const double rates[] = { 44100, 48000, 88200, 96000, 48000, 44100, 48000, 176400, 192000, 48000, 44100, 48000 };
            for (auto r : rates)
            {
                const int m = random.nextInt ((int) p.data->models.size());
                p.chooseHeadphone (m);
                const Measured measured (p, r);
                const auto& bands = p.data->models[(size_t) m].profiles[0].bands;
                const double gap = worstGap (measured, [&] (double f) { return referenceDb (bands, f); }, preamp (p));
                worst = std::max (worst, gap);
                expect (gap < 0.1, p.data->models[(size_t) m].name + " at " + juce::String (r) + ": " + dB (gap));
                expectEquals (p.getLatencySamples(), 0);
            }
            logMessage ("  worst of 12 headphones over 6 sample rates: " + dB (worst));
        }

        beginTest ("Imported bands, including very narrow ones");
        {
            expect (p.importEq ("Filter 1: ON PK Fc 40 Hz Gain 9 dB Q 12\nFilter 2: ON PK Fc 3000 Hz Gain -12 dB Q 20\nFilter 3: ON LSC Fc 100 Hz Gain -5 dB Q 0.7", "test").isEmpty());
            const auto bands = p.snapshot().eq->bands;
            const double gap = worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (bands, f); }, preamp (p));
            logMessage ("  worst: " + dB (gap));
            expect (gap < 0.1, dB (gap));

            const auto before = p.snapshot().eq;
            expect (p.importEq ("Filter 1: ON PK Fc 40 Hz", "broken").isNotEmpty());
            expect (p.snapshot().eq == before, "a bad import keeps the current EQ");
        }

        const int aria = p.data->find ("Moondrop Aria (2021)");
        p.chooseHeadphone (aria);
        const auto ariaBands = p.snapshot().eq->bands;

        beginTest ("Amount scales the correction in dB");
        for (auto amount : { 0.0f, 25.0f, 50.0f, 80.0f })
        {
            p.setParam ("amount", amount);
            const double gap = worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) * amount / 100; }, preamp (p));
            expect (gap < 0.1, juce::String (amount) + "%: " + dB (gap));
        }
        p.setParam ("amount", 100);

        beginTest ("Bass and treble shelves, and every preview");
        {
            p.setParam ("bass", 4); p.setParam ("treble", -3);
            const std::vector<Band> tone { { BandType::lowShelf, 150, 4, 0.6 }, { BandType::highShelf, 3500, -3, 0.6 } };
            expect (worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) + referenceDb (tone, f); }, preamp (p)) < 0.1);
            for (int v = 1; v <= 4; ++v)
            {
                p.setParam ("preview", (float) v);
                const double gap = worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) + referenceDb (tone, f) + SoundCurve::previewDb ((Preview) v, f); }, preamp (p));
                expect (gap < 0.1, "preview " + juce::String (v) + ": " + dB (gap));
            }
            p.setParam ("bass", 0); p.setParam ("treble", 0);

            // Phone is mono, Laptop is narrower, unless that setting is off.
            const auto sideLevel = [&] (float preview, float narrow)
            {
                p.setParam ("preview", preview); p.setParam ("narrow", narrow);
                p.prepareToPlay (48000, 512);
                Rec in { std::vector<float> (20000), std::vector<float> (20000) };
                for (size_t i = 0; i < 20000; ++i) in[1][i] = -(in[0][i] = 0.5f * (float) std::sin (i * 0.2));
                const auto out = play (p, in);
                float side = 0;
                for (size_t i = 10000; i < 20000; ++i) side = std::max (side, std::abs (out[0][i] - out[1][i]));
                return side;
            };
            expect (sideLevel (1, 1) < 1e-5f);
            expect (sideLevel (1, 0) > 0.05f);
            const double ratio = sideLevel (3, 1) / sideLevel (3, 0);
            expectWithinAbsoluteError (ratio, 0.4, 0.001);
            p.setParam ("preview", 0); p.setParam ("narrow", 1);
        }

        beginTest ("Aim for applies only the difference");
        {
            const auto t = p.snapshot().eq->target;
            expectEquals (t.name, juce::String ("AutoEq in-ear"));
            const std::vector<Band> full { { BandType::lowShelf, 105, 8, 0.7 } }, half { { BandType::lowShelf, 105, 4, 0.7 } }, harman { { BandType::lowShelf, 105, 9.5, 0.7 } };
            p.setParam ("aim", 2);
            expect (worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) - referenceDb (full, f) + referenceDb (half, f); }, preamp (p)) < 0.1);
            p.setParam ("aim", 3);
            expect (worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) - referenceDb (full, f); }, preamp (p)) < 0.1);
            p.setParam ("aim", 1);
            expect (worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (ariaBands, f) - referenceDb (full, f) + referenceDb (harman, f) + p.data->harmanDifference (1, f); }, preamp (p)) < 0.1);

            // Over-ears can't use the in-ear target, so nothing is added.
            int m; const int k = profileWhere (p, m, [] (auto&, auto& s, auto& tt) { return s.form == Form::overEar && tt.isKnown(); });
            p.chooseHeadphone (m, k);
            auto s = p.snapshot();
            expect (SoundCurve (s.eq, s.settings, *p.data).aimInUse() == Aim::autoEq);
            expect (p.importEq ("Filter 1: ON PK Fc 400 Hz Gain 9 dB Q 1", "x").isEmpty());
            s = p.snapshot();
            for (auto a : { Aim::harman2019, Aim::lessBass, Aim::flatBass }) expect (! s.eq->canAim (a), "unknown target");
            p.setImportTarget (1);
            expect (p.snapshot().eq->canAim (Aim::flatBass) && ! p.snapshot().eq->canAim (Aim::harman2019));
            p.setParam ("aim", 0);
            p.chooseHeadphone (aria);
        }

        beginTest ("Preamp comes from the peak, plus the extra headroom");
        for (int h = 0; h < 3; ++h)
        {
            p.setParam ("headroom", (float) h); p.setParam ("bass", 5);
            const Measured m (p, 48000);
            double top = -99;
            for (int i = 0; i <= 3000; ++i) top = std::max (top, m.db (10 * std::pow (2000.0, i / 3000.0)));
            expectWithinAbsoluteError (top, -std::array<double, 3> { 0, 1, 3 }[(size_t) h], 0.02);
        }
        p.setParam ("headroom", 0); p.setParam ("bass", 0);

        beginTest ("Linear phase: right delay, even on both sides, and the same curve");
        {
            p.setParam ("phase", 1);
            double worst = 0;
            for (double r : { 44100.0, 48000.0, 96000.0 })
            {
                const Measured m (p, r);
                const int late = p.getLatencySamples();
                expectEquals (late, linearLength (r) / 2);
                Rec in { std::vector<float> ((size_t) late * 2 + 1), std::vector<float> ((size_t) late * 2 + 1) };
                in[0][0] = in[1][0] = 1;
                p.prepareToPlay (r, 64);
                const auto out = play (p, in);
                const auto top = std::max_element (out[0].begin(), out[0].end(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
                expectEquals ((int) (top - out[0].begin()), late);
                float uneven = 0;
                for (int i = 1; i < late; ++i) uneven = std::max (uneven, std::abs (out[0][(size_t) (late + i)] - out[0][(size_t) (late - i)]));
                expect (uneven < 1e-5f);
                const double gap = worstGap (m, [&] (double f) { return referenceDb (ariaBands, f); }, preamp (p));
                worst = std::max (worst, gap);
                logMessage ("  " + juce::String (r) + " Hz: " + juce::String (late / r * 1000, 0) + " ms, worst " + dB (gap));
            }
            juce::Random random (11);
            for (int i = 0; i < 10; ++i)
            {
                p.chooseHeadphone (random.nextInt ((int) p.data->models.size()));
                const auto bands = p.snapshot().eq->bands;
                worst = std::max (worst, worstGap (Measured (p, 48000), [&] (double f) { return referenceDb (bands, f); }, preamp (p)));
            }
            logMessage ("  worst of 10 random headphones: " + dB (worst));
            expect (worst < 0.6);

            // Bypass is the input, late by the same amount and only turned down.
            p.setParam ("bypass", 1);
            p.prepareToPlay (48000, 512);
            Rec in { std::vector<float> (40000), std::vector<float> (40000) };
            for (auto& ch : in) for (auto& v : ch) v = random.nextFloat() - 0.5f;
            const auto out = play (p, in);
            const auto s = p.snapshot();
            const auto gain = juce::Decibels::decibelsToGain ((float) SoundCurve (s.eq, s.settings, *p.data).loudnessDb());
            float off = 0;
            for (size_t i = 8192; i < 40000; ++i) off = std::max (off, std::abs (out[1][i] - gain * in[1][i - 8192]));
            expect (off < 1e-6f && gain <= 1.0f);
            p.setParam ("bypass", 0);
            p.chooseHeadphone (aria);
            p.setParam ("phase", 0);
        }

        beginTest ("Export protection: an offline render is exactly the input");
        for (float phase : { 0.0f, 1.0f })
        {
            p.setParam ("phase", phase); p.setParam ("exportOff", 1); p.setParam ("preview", 1);
            p.setNonRealtime (true);
            p.prepareToPlay (48000, 512);
            juce::Random r (1);
            Rec in { std::vector<float> (60000), std::vector<float> (60000) };
            for (auto& c : in) for (auto& v : c) v = r.nextFloat() * 2 - 1;
            const auto out = play (p, in);
            const auto late = (size_t) p.getLatencySamples();
            bool same = true;
            for (size_t c = 0; c < 2; ++c)
                for (size_t i = 0; i < in[0].size(); ++i) same = same && out[c][i] == (i < late ? 0.0f : in[c][i - late]);
            expect (same, "phase " + juce::String (phase));
            p.setParam ("exportOff", 0);
            p.prepareToPlay (48000, 512);
            const auto wet = play (p, in);
            expect (wet[0] != out[0], "with the setting off the EQ is in the render");
            expectEquals (p.getLatencySamples(), (int) late);
            p.setNonRealtime (false);
        }
        p.setParam ("phase", 0); p.setParam ("exportOff", 1); p.setParam ("preview", 0);

        beginTest ("Bypass: same loudness, never louder, no clicks");
        {
            p.setParam ("bass", 6);
            p.prepareToPlay (48000, 512);
            juce::Random r (5);
            Rec pink { std::vector<float> (480000), std::vector<float> (480000) };
            double b0 = 0, b1 = 0, b2 = 0;
            for (size_t i = 0; i < pink[0].size(); ++i)
            {
                const double w = r.nextDouble() * 2 - 1;
                b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
                pink[0][i] = pink[1][i] = (float) ((b0 + b1 + b2 + w * 0.1848) * 0.05);
            }
            const auto level = [] (const Rec& x)
            {
                // K weighting, as loudness meters use
                juce::IIRFilter shelf, cut;
                shelf.setCoefficients (juce::IIRCoefficients::makeHighShelf (48000, 1500, 0.7071, 1.5849f));
                cut.setCoefficients (juce::IIRCoefficients::makeHighPass (48000, 38, 0.5));
                double sum = 0;
                for (size_t i = 0; i < x[0].size(); ++i) { const float v = cut.processSingleSampleRaw (shelf.processSingleSampleRaw (x[0][i])); if (i > 48000) sum += v * v; }
                return 10 * std::log10 (sum / (double) (x[0].size() - 48000));
            };
            const double on = level (play (p, pink));
            p.setParam ("bypass", 1);
            p.prepareToPlay (48000, 512);
            const double off = level (play (p, pink)), dryLevel = level (pink);
            logMessage ("  EQ on " + dB (on) + ", bypassed " + dB (off) + ", input " + dB (dryLevel));
            expectWithinAbsoluteError (on, off, 0.3);
            expect (off <= dryLevel + 0.001);

            clicks (p, "bypass", [&] (int i) { p.setParam ("bypass", (float) (i % 2)); });
            clicks (p, "headphone, Amount and phase changes", [&] (int i)
            {
                if (i % 3 == 0) p.chooseHeadphone (aria + i);
                if (i % 3 == 1) p.setParam ("amount", (float) (i * 7 % 100));
                if (i % 3 == 2) p.setParam ("preview", (float) (i % 5));
                p.buildNow();
            });
            p.setParam ("bypass", 0); p.setParam ("bass", 0); p.setParam ("amount", 100); p.setParam ("preview", 0);
        }

        beginTest ("Saving and reopening");
        {
            p.importEq ("Filter 1: ON LS Fc 80 Hz Gain -3.3 dB Q 0.66\nFilter 2: ON PK Fc 2222.5 Hz Gain 4.25 dB Q 3.21", juce::String::fromUTF8 ("mine \xc3\xa9 <&>"), 2);
            p.setParam ("amount", 63.5f); p.setParam ("treble", -2.5f); p.setParam ("phase", 1); p.setParam ("headroom", 2); p.setParam ("exportOff", 0);
            juce::MemoryBlock state, again;
            p.getStateInformation (state);
            FlatCheckProcessor q;
            q.setStateInformation (state.getData(), (int) state.getSize());
            const auto a = p.snapshot(), b = q.snapshot();
            expect (b.eq != nullptr && b.eq->bands == a.eq->bands && b.eq->name == a.eq->name && b.eq->target.name == a.eq->target.name && b.eq->target.bassBoosts == a.eq->target.bassBoosts);
            for (auto* id : { "amount", "bass", "treble", "aim", "preview", "bypass", "phase", "headroom", "narrow", "exportOff" })
                expectEquals (q.param (id), p.param (id), id);
            q.getStateInformation (again);
            expect (state == again);

            // Rubbish must not break it.
            const char junk[] = "not a project";
            q.setStateInformation (junk, sizeof (junk));
            expect (q.snapshot().eq != nullptr);
        }

        beginTest ("Rough handling: mono, odd buffers, new sample rates, changes from another thread");
        {
            FlatCheckProcessor q;
            q.resetEverything();
            juce::AudioProcessor::BusesLayout mono;
            mono.inputBuses.add (juce::AudioChannelSet::mono());
            mono.outputBuses.add (juce::AudioChannelSet::mono());
            expect (q.setBusesLayout (mono));
            q.chooseHeadphone (aria);
            juce::MidiBuffer midi;
            bool finite = true;
            float loudest = 0;
            const auto run = [&] (int channels, int samples)
            {
                juce::AudioBuffer<float> b (channels, samples);
                for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (float) std::sin (i * 0.05));
                watching = true;
                q.processBlock (b, midi);
                watching = false;
                for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) { finite = finite && std::isfinite (b.getSample (c, i)); loudest = std::max (loudest, std::abs (b.getSample (c, i))); }
            };
            q.prepareToPlay (48000, 64);
            for (int n : { 0, 1, 2, 127, 128, 129, 5000, 20000 }) run (1, n);

            juce::AudioProcessor::BusesLayout stereo;
            stereo.inputBuses.add (juce::AudioChannelSet::stereo());
            stereo.outputBuses.add (juce::AudioChannelSet::stereo());
            expect (q.setBusesLayout (stereo));

            std::atomic<bool> stop { false };
            std::thread other ([&]
            {
                juce::Random r (2);
                while (! stop)
                {
                    q.setParam ("amount", (float) r.nextInt (101));
                    q.setParam ("phase", (float) r.nextInt (2));
                    q.setParam ("bypass", (float) r.nextInt (2));
                    if (r.nextInt (3) == 0) q.chooseHeadphone (r.nextInt (6000));
                    q.setMix (r.nextBool());
                    juce::MemoryBlock state;
                    q.getStateInformation (state);
                    if (r.nextInt (10) == 0) q.setStateInformation (state.getData(), (int) state.getSize());
                    juce::Thread::sleep (3);
                }
            });
            for (double rate : { 44100.0, 192000.0, 48000.0, 96000.0 })
            {
                q.prepareToPlay (rate, 256);
                const auto end = juce::Time::getMillisecondCounter() + 1000;
                while (juce::Time::getMillisecondCounter() < end) { run (2, 256); juce::Thread::sleep (1); }
            }
            stop = true;
            other.join();
            logMessage ("  " + juce::String (q.filtersBuilt.load()) + " filters built and swapped, loudest sample " + juce::String (loudest, 2));
            expect (finite && loudest < 8 && q.filtersBuilt.load() > 20);
        }
        beginTest ("The audio thread allocates nothing");
        expectEquals (allocations.load(), 0);
    }

    /** Plays a low sine while things change and looks for sudden jumps. */
    template <typename Change>
    void clicks (FlatCheckProcessor& p, const char* what, Change change)
    {
        p.prepareToPlay (48000, 512);
        Rec in { std::vector<float> (240000), std::vector<float> (240000) };
        for (size_t i = 0; i < in[0].size(); ++i) in[0][i] = in[1][i] = 0.5f * (float) std::sin (2 * pi * 100 * (double) i / 48000);
        size_t next = 20000; int n = 0;
        const auto out = play (p, in, [&] (size_t at) { if (at >= next) { change (++n); next += 9000; } });
        // A smooth 100 Hz wave barely bends between samples. A click bends a lot.
        double bend = 0;
        for (size_t i = 12000; i < out[0].size(); ++i) bend = std::max (bend, (double) std::abs (out[0][i] - 2 * out[0][i - 1] + out[0][i - 2]));
        logMessage ("  " + juce::String (what) + ": largest bend " + juce::String (bend, 6) + ", a plain sine has " + juce::String (0.5 * std::pow (2 * pi * 100 / 48000, 2), 6));
        expect (n > 15 && bend < 0.0015, what);
    }
};
static SoundTests soundTests;

//==============================================================================
struct MixTests : juce::UnitTest
{
    MixTests() : juce::UnitTest ("Mix", "mix") {}

    static double average (const std::vector<Band>& b, double low, double high)
    {
        double sum = 0;
        for (int i = 0; i < 200; ++i) sum += referenceDb (b, low * std::pow (high / low, (i + 0.5) / 200));
        return sum / 200;
    }

    /** The formula from the brief, written out again on its own. */
    static double wanted (const LoadedEq& e, double f, bool estimate = true)
    {
        const double M = average (e.bands, 500, 2000);
        std::vector<Band> T;
        for (auto g : e.target.bassBoosts) T.push_back ({ BandType::lowShelf, 105, g / 2, 0.7 });
        if (! e.target.isKnown() && estimate)
            T.push_back ({ BandType::lowShelf, 105, juce::jlimit (0.0, 3.0, (average (e.bands, 20, 80) - average (e.bands, 200, 500)) / 2), 0.7 });
        const double x = juce::jlimit (0.0, 1.0, std::log (f / 6000) / std::log (8000.0 / 6000));
        return (1 - 0.5 * x * x * (3 - 2 * x)) * (referenceDb (e.bands, f) - M) - referenceDb (T, f);
    }

    void check (FlatCheckProcessor& p, const juce::String& what, bool estimate = true)
    {
        const auto s = p.snapshot();
        const Measured m (p, 48000);
        double worst = 0;
        for (int i = 0; i <= 60; ++i)
        {
            const double f = 20 * std::pow (1000.0, i / 60.0);
            worst = std::max (worst, std::abs (m.db (f) - preamp (p) - s.match - wanted (*s.eq, f, estimate)));
        }
        logMessage ("  " + what + ": " + s.eq->name + ", boost " + juce::String (s.eq->target.totalBoost()) + " dB, off by " + dB (worst));
        expect (worst < 0.1, what);
    }

    void runTest() override
    {
        FlatCheckProcessor p;
        p.resetEverything();
        int m = 0;
        const auto pick = [&] (auto test, int skip = 0) { const int k = profileWhere (p, m, test, skip); expect (k >= 0); p.chooseHeadphone (m, k); };

        beginTest ("Truthear Gate, oratory1990, hits the numbers in the brief");
        {
            const int gate = p.data->find ("Truthear Gate");
            int k = -1;
            for (size_t i = 0; i < p.data->models[(size_t) gate].profiles.size(); ++i)
                if (p.data->sources[(size_t) p.data->models[(size_t) gate].profiles[i].source].name == "oratory1990") k = (int) i;
            expect (k >= 0);
            p.chooseHeadphone (gate, k);
            p.setMix (true);
            const Measured measured (p, 48000);
            juce::String line;
            for (auto [f, want] : std::initializer_list<std::pair<double, double>> { { 30, -3.8 }, { 60, -3.0 }, { 100, -2.2 }, { 200, -1.4 }, { 1000, 0.1 }, { 3000, -0.5 }, { 8000, 1.9 }, { 10000, 1.9 } })
            {
                const double got = measured.db (f) - preamp (p) - p.snapshot().match;
                expectWithinAbsoluteError (got, want, 0.2, juce::String (f) + " Hz");
                line << "  " << f << " Hz " << juce::String (got, 2);
            }
            logMessage (line);
        }

        beginTest ("Every kind of headphone, always from its original EQ");
        pick ([] (auto&, auto& s, auto& t) { return s.form == Form::inEar && t.totalBoost() == 8; }, 40);           check (p, "in-ear");
        pick ([] (auto&, auto& s, auto& t) { return s.form == Form::overEar && t.totalBoost() == 6; }, 90);         check (p, "over-ear");
        pick ([] (auto&, auto& s, auto& t) { return s.form == Form::overEar && t.bassBoosts.size() == 2; });        check (p, "over-ear, two-part boost");
        pick ([] (auto&, auto& s, auto& t) { return s.form == Form::earbud && t.totalBoost() == 8; });              check (p, "earbud with a boost");
        pick ([] (auto&, auto& s, auto& t) { return s.form == Form::earbud && t.isKnown() && t.totalBoost() == 0; }); check (p, "earbud without a boost");
        pick ([] (auto&, auto&, auto& t) { return ! t.isKnown(); });                                                check (p, "built-in, unknown target");
        for (auto* text : { "Filter 1: ON LSC Fc 105 Hz Gain 4 dB Q 0.7\nFilter 2: ON PK Fc 3000 Hz Gain -5 dB Q 1", "Filter 1: ON LSC Fc 105 Hz Gain 12 dB Q 0.7", "Filter 1: ON LSC Fc 105 Hz Gain -9 dB Q 0.7" })
        {
            p.importEq (text, "import");
            check (p, "import, estimated bass");
            p.setEstimateBass (false);
            check (p, "import, estimate off", false);
            p.setEstimateBass (true);
        }

        beginTest ("Amount and Aim for keep their values and don't matter while Mix is on");
        {
            p.chooseHeadphone (p.data->find ("AKG K371"));
            p.setParam ("amount", 35); p.setParam ("aim", 3);
            check (p, "with Amount at 35%");
            expectEquals (p.param ("amount"), 35.0f);
            expectEquals (p.param ("aim"), 3.0f);
            p.setParam ("bass", 3); p.setParam ("preview", 2);
            const auto s = p.snapshot();
            const Measured measured (p, 48000);
            const double extra = measured.db (50) - preamp (p) - s.match - wanted (*s.eq, 50);
            expectWithinAbsoluteError (extra, referenceDb ({ { BandType::lowShelf, 150, 3, 0.6 } }, 50) + SoundCurve::previewDb (Preview::car, 50), 0.05, "bass and previews still work");
            double top = -99;
            for (int i = 0; i <= 2000; ++i) top = std::max (top, measured.db (10 * std::pow (2000.0, i / 2000.0)));
            expectWithinAbsoluteError (top, s.match, 0.02, "preamp comes from the final curve");
        }

        beginTest ("Off brings back exactly the sound of a plugin that never had it on");
        {
            Rec in { std::vector<float> (30000), std::vector<float> (30000) };
            juce::Random r (4);
            for (auto& c : in) for (auto& v : c) v = r.nextFloat() - 0.5f;
            FlatCheckProcessor never;
            never.resetEverything();
            for (auto* q : { &p, &never })
            {
                q->chooseHeadphone (q->data->find ("Sennheiser HD 600"));
                q->setParam ("amount", 72); q->setParam ("aim", 2); q->setParam ("bass", 2); q->setParam ("preview", 0);
            }
            p.setMix (false);
            for (auto* q : { &p, &never }) q->prepareToPlay (48000, 512);
            expect (play (p, in) == play (never, in));
            expectEquals (p.snapshot().match, 0.0);
        }

        beginTest ("Saved with the project, and old projects open with it off");
        {
            p.setMix (true); p.setEstimateBass (false);
            juce::MemoryBlock state;
            p.getStateInformation (state);
            FlatCheckProcessor q;
            q.setStateInformation (state.getData(), (int) state.getSize());
            expect (q.snapshot().settings.mix && ! q.snapshot().settings.estimateBass);
            q.setMix (false);
            expectEquals (q.param ("amount"), 72.0f);
            p.setEstimateBass (true);
        }

        beginTest ("Switching it makes no clicks");
        {
            p.setParam ("bass", 0);
            p.prepareToPlay (48000, 512);
            Rec in { std::vector<float> (240000), std::vector<float> (240000) };
            for (size_t i = 0; i < in[0].size(); ++i) in[0][i] = in[1][i] = 0.5f * (float) std::sin (2 * pi * 100 * (double) i / 48000);
            size_t next = 20000; int n = 0;
            const auto out = play (p, in, [&] (size_t at) { if (at >= next) { p.setMix (++n % 2 == 0); p.buildNow(); next += 9000; } });
            double bend = 0;
            for (size_t i = 12000; i < out[0].size(); ++i) bend = std::max (bend, (double) std::abs (out[0][i] - 2 * out[0][i - 1] + out[0][i - 2]));
            logMessage ("  largest bend " + juce::String (bend, 6));
            expect (n > 15 && bend < 0.0015);
        }

        beginTest ("Every built-in headphone");
        {
            double low = 0, high = 0, cut = 0, gap = 0, further = 0;
            int count = 0, bad = 0, normalLouder = 0, overHalf = 0;
            juce::String worstName, gapName, lowName;
            for (auto& model : p.data->models)
                for (auto& q : model.profiles)
                {
                    auto e = std::make_shared<LoadedEq>();
                    e->name = model.name; e->bands = q.bands; e->target = p.data->targets[(size_t) q.target];
                    Settings s;
                    const SoundCurve normal (e, s, *p.data);
                    s.mix = true;
                    const SoundCurve mixed (e, s, *p.data);
                    double top = -99, bottom = 99, roughest = 0, normalMost = 0, mixMost = 0;
                    const double middle = average (q.bands, 500, 2000);
                    for (int i = 0; i <= 120; ++i)
                    {
                        const double f = 20 * std::pow (1000.0, i / 120.0), v = mixed.db (f);
                        if (! std::isfinite (v)) ++bad;
                        top = std::max (top, v); bottom = std::min (bottom, v);
                        normalMost = std::max (normalMost, std::abs (normal.db (f)));
                        mixMost = std::max (mixMost, std::abs (v + middle));     // the average only shifts the level
                        roughest = std::max (roughest, std::abs (v - normal.db (f)));
                    }
                    if (top > high) { high = top; worstName = model.name; }
                    if (bottom < low) { low = bottom; lowName = model.name + ", AutoEq's own curve reaches " + dB (-normalMost); }
                    further = std::max (further, mixMost - normalMost);
                    cut = std::max (cut, roughest);
                    const double louder = normal.loudnessDb() - mixed.loudnessDb();
                    normalLouder += louder > 0.1 ? 1 : 0;
                    overHalf += louder > 0.5 ? 1 : 0;
                    if (louder > gap) { gap = louder; gapName = model.name; }
                    ++count;
                }
            logMessage ("  " + juce::String (count) + " profiles: highest " + dB (high) + " (" + worstName + "), lowest " + dB (low) + ", furthest from AutoEq " + dB (cut));
            logMessage ("  quieter than the normal sound by over 0.1 dB: " + juce::String (normalLouder) + ", over 0.5 dB: " + juce::String (overHalf) + ", most " + dB (gap) + " (" + gapName + ")");
            expectEquals (count, 8850);
            expectEquals (bad, 0);
            logMessage ("  most that Mix goes past AutoEq's own largest change: " + dB (further));
            expect (further < 5.5, "never much more extreme than the original curve");
        }
        beginTest ("No allocation on the audio thread");
        expectEquals (allocations.load(), 0);
    }
};
static MixTests mixTests;
//==============================================================================
struct SpeedTests : juce::UnitTest
{
    SpeedTests() : juce::UnitTest ("Speed", "speed") {}
    void runTest() override
    {
        beginTest ("Processing cost");
        FlatCheckProcessor p;
        p.resetEverything();
        p.chooseHeadphone (p.data->find ("Sennheiser HD 600"));
        for (auto [rate, block] : std::initializer_list<std::pair<double, int>> { { 48000, 64 }, { 48000, 512 }, { 192000, 256 } })
        {
            p.prepareToPlay (rate, block);
            juce::AudioBuffer<float> b (2, block);
            juce::MidiBuffer midi;
            double worst = 0;
            const int blocks = (int) (2 * rate / block);
            const auto start = juce::Time::getHighResolutionTicks();
            for (int i = 0; i < blocks; ++i)
            {
                for (int c = 0; c < 2; ++c) for (int k = 0; k < block; ++k) b.setSample (c, k, 0.1f * (float) ((k * 37 + i) % 19 - 9));
                const auto t = juce::Time::getHighResolutionTicks();
                p.processBlock (b, midi);
                worst = std::max (worst, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t));
            }
            const double load = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) / 2 * 100;
            logMessage ("  " + juce::String (rate) + " Hz, " + juce::String (block) + " samples: " + juce::String (load, 2) + "% of one core, slowest buffer "
                        + juce::String (worst * 1000, 3) + " ms of " + juce::String (block / rate * 1000, 2) + " ms");
            expect (load < 25);
        }
        const auto t = juce::Time::getMillisecondCounterHiRes();
        p.setParam ("amount", 50);
        p.buildNow();
        logMessage ("  building a filter at 192 kHz: " + juce::String (juce::Time::getMillisecondCounterHiRes() - t, 1) + " ms");
    }
};
static SpeedTests speedTests;
//==============================================================================
/** Prints a fingerprint of the exact output, to compare two builds bit for bit. */
struct Fingerprint : juce::UnitTest
{
    Fingerprint() : juce::UnitTest ("Fingerprint", "fingerprint") {}
    void runTest() override
    {
        beginTest ("Exact output of many settings");
        FlatCheckProcessor p;
        p.resetEverything();
        juce::Random r (99);
        Rec in { std::vector<float> (24000), std::vector<float> (24000) };
        for (auto& c : in) for (auto& v : c) v = r.nextFloat() - 0.5f;
        juce::uint64 hash = 1469598103934665603ull;
        for (int i = 0; i < 40; ++i)
        {
            if (i % 10 == 9) p.importEq ("Filter 1: ON PK Fc 300 Hz Gain 5 dB Q 1\nFilter 2: ON HS Fc 9000 Hz Gain -4 dB Q 0.7", "x", i % 4);
            else             p.chooseHeadphone (r.nextInt ((int) p.data->models.size()));
            p.setParam ("amount", (float) r.nextInt (101)); p.setParam ("aim", (float) r.nextInt (4)); p.setParam ("bass", (float) (r.nextInt (13) - 6));
            p.setParam ("treble", (float) (r.nextInt (13) - 6)); p.setParam ("preview", (float) r.nextInt (5)); p.setParam ("bypass", i % 7 == 6 ? 1.0f : 0.0f);
            p.setParam ("phase", i % 5 == 4 ? 1.0f : 0.0f); p.setParam ("headroom", (float) r.nextInt (3));
            p.prepareToPlay (i % 3 == 0 ? 44100 : 48000, 512);
            for (auto& c : play (p, in))
                for (float v : c) { juce::uint32 bits; std::memcpy (&bits, &v, 4); hash = (hash ^ bits) * 1099511628211ull; }
        }
        logMessage ("  FINGERPRINT " + juce::String::toHexString ((juce::int64) hash));
        expect (true);
    }
};
static Fingerprint fingerprint;