#pragma once

// Shared by the sound tests.

#include "PluginProcessor.h"
#include <complex>

using namespace flat;

// Memory allocation is counted while "watching" is on, to prove the audio thread does none.
extern thread_local bool watching;
extern std::atomic<int> allocations;

using Rec = std::array<std::vector<float>, 2>;

/** The cookbook formulas written out separately from the plugin's version, as AutoEq does them. */
inline double referenceDb (const std::vector<Band>& bands, double f)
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
inline Rec play (FlatCheckProcessor& p, const Rec& in) { return play (p, in, [] (size_t) {}); }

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

inline int profileWhere (FlatCheckProcessor& p, int& model, std::function<bool (const Profile&, const Source&, const Target&)> test, int skip = 0)
{
    for (model = 0; model < (int) p.data->models.size(); ++model)
        for (size_t k = 0; k < p.data->models[(size_t) model].profiles.size(); ++k)
        {
            const auto& q = p.data->models[(size_t) model].profiles[k];
            if (test (q, p.data->sources[(size_t) q.source], p.data->targets[(size_t) q.target]) && --skip < 0) return (int) k;
        }
    return -1;
}

/** What the plugin should do to the level right now, worked out apart from the running copy. */
inline GainInfo gains (FlatCheckProcessor& p, double rate = 48000)
{
    const auto s = p.snapshot();
    return finishImpulse (SoundCurve (s.eq, s.settings, *p.data), s.match, rate).gain;
}
inline double preamp (FlatCheckProcessor& p)   { const auto g = gains (p); return g.trim + g.headroom; }

/** Turns it into a project from 0.1.x, the way opening one does. */
inline void makeOld (FlatCheckProcessor& p)
{
    juce::MemoryBlock state;
    p.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    xml->setAttribute ("format", 1);
    juce::AudioProcessor::copyXmlToBinary (*xml, state);
    p.setStateInformation (state.getData(), (int) state.getSize());
}

inline Rec noise (size_t length, int seed = 1, float size = 0.9f)
{
    juce::Random r (seed);
    Rec in { std::vector<float> (length), std::vector<float> (length) };
    for (auto& c : in) for (auto& v : c) v = size * (r.nextFloat() * 2 - 1);
    return in;
}

/** The input, late by this much and turned by this gain. Exact, not nearly. */
inline bool isCopy (const Rec& out, const Rec& in, int late, size_t from = 0, float gain = 1.0f)
{
    for (size_t c = 0; c < 2; ++c)
        for (size_t i = from; i < in[0].size(); ++i)
            if (out[c][i] != (i < (size_t) late ? 0.0f : in[c][i - (size_t) late] * gain)) return false;
    return true;
}

/** Stands in for a DAW's play button. */
struct PlayButton : juce::AudioPlayHead
{
    bool on = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (on); return i; }
};
inline juce::String dB (double v)              { return juce::String (v, 4) + " dB"; }
