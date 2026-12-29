#pragma once

// FlatCheck - the EQ formulas. Everything the plugin plays or draws comes from
// these functions, so the graph and the sound can never disagree.
// The filter shapes are the "RBJ cookbook" ones that AutoEq and Equalizer APO use.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace flat
{
constexpr double pi = 3.14159265358979323846;

enum class BandType : uint8_t { peak = 0, lowShelf = 1, highShelf = 2 };

struct Band
{
    BandType type = BandType::peak;
    double freq = 1000.0, gain = 0.0, q = 0.7;

    bool operator== (const Band& o) const
    {
        return type == o.type && freq == o.freq && gain == o.gain && q == o.q;
    }
};

// AutoEq designs its filters at 44.1 kHz. A digital filter bends near the top of
// its range, so using the same rate here keeps the intended curve at every
// project sample rate instead of letting the treble drift.
constexpr double designRate = 44100.0;

/** One band, prepared so its response can be read quickly at many frequencies. */
class BandCurve
{
public:
    explicit BandCurve (const Band& b)
    {
        const double A = std::pow (10.0, b.gain / 40.0);
        const double w = 2.0 * pi * std::min (b.freq, designRate * 0.499) / designRate;
        const double c = std::cos (w), alpha = std::sin (w) / (2.0 * b.q);
        double b0, b1, b2, a0, a1, a2;

        if (b.type == BandType::peak)
        {
            b0 = 1 + alpha * A;  b1 = -2 * c;  b2 = 1 - alpha * A;
            a0 = 1 + alpha / A;  a1 = -2 * c;  a2 = 1 - alpha / A;
        }
        else
        {
            const double s = 2.0 * std::sqrt (A) * alpha;
            const double k = b.type == BandType::lowShelf ? 1.0 : -1.0;   // mirror image
            b0 =     A * ((A + 1) - k * (A - 1) * c + s);
            b1 = k * 2 * A * ((A - 1) - k * (A + 1) * c);
            b2 =     A * ((A + 1) - k * (A - 1) * c - s);
            a0 =          (A + 1) + k * (A - 1) * c + s;
            a1 = -k * 2 * ((A - 1) + k * (A + 1) * c);
            a2 =          (A + 1) + k * (A - 1) * c - s;
        }

        // |b0 + b1 z + b2 z^2|^2 written as a polynomial in cos(w)
        n0 = b0 * b0 + b1 * b1 + b2 * b2 - 2 * b0 * b2;  n1 = 2 * b1 * (b0 + b2);  n2 = 4 * b0 * b2;
        d0 = a0 * a0 + a1 * a1 + a2 * a2 - 2 * a0 * a2;  d1 = 2 * a1 * (a0 + a2);  d2 = 4 * a0 * a2;
    }

    /** Power response (magnitude squared) for cos (2 pi f / designRate). */
    double power (double c) const   { return (n0 + c * (n1 + c * n2)) / (d0 + c * (d1 + c * d2)); }

private:
    double n0, n1, n2, d0, d1, d2;
};

inline double designCos (double freq)
{
    return std::cos (2.0 * pi * std::min (freq, designRate * 0.5) / designRate);
}

/** Total response of a list of bands, in dB. */
class BandsCurve
{
public:
    explicit BandsCurve (const std::vector<Band>& bands)
    {
        for (auto& b : bands)
            if (b.gain != 0.0)
                curves.emplace_back (b);
    }

    double dbAtCos (double c) const
    {
        double p = 1.0;
        for (auto& b : curves)
            p *= b.power (c);
        return curves.empty() ? 0.0 : 10.0 * std::log10 (std::max (p, 1e-30));
    }

    double db (double freq) const   { return dbAtCos (designCos (freq)); }

private:
    std::vector<BandCurve> curves;
};
}