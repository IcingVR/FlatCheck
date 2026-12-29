#pragma once

// FlatCheck - turns the settings into one EQ curve. The sound, the graph, the
// strips and the preamp all read the same curve.

#include "HeadphoneData.h"
#include <memory>

namespace flat
{
enum class Aim     { autoEq = 0, harman2019, lessBass, flatBass };
enum class Preview { none = 0, phone, car, laptop, earbuds };
enum class Phase   { lowDelay = 0, linear };

/** The loaded EQ. Never changed once made, so it can be shared between threads. */
struct LoadedEq
{
    juce::String name;                  // headphone or file name
    juce::String source;                // who measured it, or empty for an import
    bool imported = false, isInEar = false;
    std::vector<Band> bands;
    Target target;                      // unknown unless it was read or chosen
    int harmanPair = 0;

    bool canAim (Aim a) const
    {
        if (a == Aim::autoEq)     return true;
        if (a == Aim::harman2019) return target.isKnown() && isInEar && harmanPair > 0;
        return target.isKnown() && target.totalBoost() > 0;
    }
};
using EqPtr = std::shared_ptr<const LoadedEq>;

struct Settings
{
    double amount = 100, bass = 0, treble = 0, headroom = 0;
    Aim aim = Aim::autoEq;
    Preview preview = Preview::none;
    Phase phase = Phase::lowDelay;
    bool narrowPreviews = true;
    bool mix = false, estimateBass = true;      // the optional Mix version, see SoundCurve::mixDb
};

class SoundCurve
{
public:
    SoundCurve (EqPtr eqToUse, const Settings& s, const HeadphoneData& d)
        : eq (std::move (eqToUse)), settings (s), data (d),
          correction (eq != nullptr ? eq->bands : std::vector<Band>()),
          tone (std::vector<Band> { { BandType::lowShelf, 150, s.bass, 0.6 }, { BandType::highShelf, 3500, s.treble, 0.6 } }),
          boostNow (boostShelves (1.0)), boostWanted (boostShelves (0.5))
    {
        // A choice this headphone can't do quietly falls back to AutoEq's own target.
        if (eq == nullptr || ! eq->canAim (settings.aim))
            settings.aim = Aim::autoEq;
        amount = std::clamp (settings.amount, 0.0, 100.0) / 100.0;

        if (settings.mix) prepareMix();

        // Loudest point of the whole curve, and how loud it makes music overall.
        double sum = 0, weights = 0;
        for (int i = 0; i <= numPoints; ++i)
        {
            const double f = 10.0 * std::pow (2205.0, i / (double) numPoints);
            const double v = db (f), w = loudnessWeight (f);
            peak = std::max (peak, v);
            sum += w * std::pow (10.0, v / 10.0);
            weights += w;
        }
        loudness = 10.0 * std::log10 (sum / weights);
    }

    Aim aimInUse() const                        { return settings.aim; }

    /** The headphone correction alone: the dashed line. */
    double correctionDb (double f) const        { return correction.db (f); }

    /** What "Aim for" adds: the new target minus the one the file was made for. */
    double aimDb (double f) const
    {
        switch (settings.aim)
        {
            case Aim::flatBass:   return -boostNow.db (f);
            case Aim::lessBass:   return boostWanted.db (f) - boostNow.db (f);
            case Aim::harman2019:
            {
                static const BandsCurve harmanBoost ({ { BandType::lowShelf, 105, 9.5, 0.7 } });
                return data.harmanDifference (eq->harmanPair, f) + harmanBoost.db (f) - boostNow.db (f);
            }
            case Aim::autoEq:     break;
        }
        return 0.0;
    }

    /**
        Mix: the same correction made for mixing. Mix = W * (C - M) - T, in dB.
        C is the headphone's EQ, M its average from 500 Hz to 2 kHz, W keeps all of
        it up to 6 kHz and half from 8 kHz, and T is half of the target's bass boost.
    */
    double mixDb (double f) const
    {
        const double x = std::clamp (std::log (std::max (f, 1.0) / 6000.0) / std::log (8000.0 / 6000.0), 0.0, 1.0);
        const double w = 1.0 - 0.5 * x * x * (3.0 - 2.0 * x);
        return w * (correction.db (f) - mixMiddle) - mixBassCut.db (f);
    }

    /** The whole EQ in dB, without the preamp: the solid line. */
    double db (double f) const
    {
        return (settings.mix ? mixDb (f) : amount * (correction.db (f) + aimDb (f))) + tone.db (f) + previewDb (settings.preview, f);
    }

    double preampDb() const                     { return -(peak + settings.headroom); }     // never above 0
    double loudnessDb() const                   { return loudness + preampDb(); }           // against the untouched sound

    /** How wide the stereo image is: 1 = untouched, 0 = mono. */
    double width() const
    {
        if (! settings.narrowPreviews) return 1.0;
        return settings.preview == Preview::phone ? 0.0 : settings.preview == Preview::laptop ? 0.4 : 1.0;
    }

    /** Average change in one range, the number behind the strips. */
    double averageDb (double low, double high) const
    {
        double sum = 0;
        for (int i = 0; i <= 48; ++i) sum += db (low * std::pow (high / low, i / 48.0));
        return sum / 49.0;
    }

    /** Rough stand-ins for small speakers, built from ordinary filters. Not measurements. */
    static double previewDb (Preview p, double f)
    {
        if (p == Preview::none) return 0.0;
        // 12 dB per octave roll-off that stops falling at "floor", as real rooms do
        const auto lowCut = [f] (double fc, double floor)
        {
            const double r = std::pow (fc / f, 4.0);
            return -10.0 * std::log10 ((1 + r) / (1 + r * std::pow (10.0, floor / 10.0)));
        };
        static const BandsCurve phone   ({ { BandType::peak, 3000, 4, 1.0 },  { BandType::highShelf, 12000, -6, 0.7 } });
        static const BandsCurve car     ({ { BandType::lowShelf, 110, 5, 0.7 }, { BandType::peak, 450, -2.5, 0.8 }, { BandType::highShelf, 8000, -2, 0.7 } });
        static const BandsCurve laptop  ({ { BandType::peak, 1500, 2, 0.8 },  { BandType::highShelf, 11000, -3, 0.7 } });
        static const BandsCurve earbuds ({ { BandType::peak, 3500, 2.5, 1.0 } });
        switch (p)
        {
            case Preview::phone:   return lowCut (420, -36) + phone.db (f);
            case Preview::car:     return car.db (f);
            case Preview::laptop:  return lowCut (240, -36) + laptop.db (f);
            case Preview::earbuds: return lowCut (75, -18) + earbuds.db (f);
            case Preview::none:    break;
        }
        return 0.0;
    }

    static constexpr int numPoints = 700;

private:
    double correctionAverage (double low, double high) const
    {
        double sum = 0;
        for (int i = 0; i <= 96; ++i) sum += correction.db (low * std::pow (high / low, i / 96.0));
        return sum / 97.0;
    }

    void prepareMix()
    {
        mixMiddle = correctionAverage (500, 2000);
        if (eq == nullptr) return;
        if (eq->target.isKnown())
            mixBassCut = BandsCurve (boostShelves (0.5));
        else if (settings.estimateBass)
        {
            // Nobody knows what this EQ was aimed at, so judge by how much bass it adds.
            const double g = std::clamp ((correctionAverage (20, 80) - correctionAverage (200, 500)) / 2, 0.0, 3.0);
            mixBassCut = BandsCurve ({ { BandType::lowShelf, 105, g, 0.7 } });
        }
    }

    std::vector<Band> boostShelves (double part) const
    {
        std::vector<Band> b;
        if (eq != nullptr)
            for (auto g : eq->target.bassBoosts) b.push_back ({ BandType::lowShelf, 105, g * part, 0.7 });
        return b;
    }

    /** Pink noise heard through the standard K loudness weighting (ITU-R BS.1770). */
    static double loudnessWeight (double f)
    {
        const double r = std::pow (38.0 / f, 2.0);
        static const BandsCurve head ({ { BandType::highShelf, 1500, 4, 0.7 } });
        return std::pow (10.0, head.db (f) / 10.0) / ((1 + r) * (1 + r));
    }

    EqPtr eq;
    Settings settings;
    const HeadphoneData& data;
    BandsCurve correction, tone, boostNow, boostWanted;
    BandsCurve mixBassCut { {} };
    double mixMiddle = 0;
    double amount = 1, peak = 0, loudness = 0;
};
}