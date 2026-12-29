#pragma once

// FlatCheck - makes the filter that plays a curve, and runs it.
//
// The curve becomes one long "impulse response". That keeps Amount and Aim for
// exact, gives both phase modes the same engine, and lets a finished filter be
// swapped in with a crossfade. Building happens off the audio thread. Running
// one needs no locks, memory allocation or files.

#include "SoundCurve.h"
#include <complex>

namespace flat
{
/** A plain FFT. Tables are made up front, so running it allocates nothing. */
template <typename T>
class Fft
{
public:
    using C = std::complex<T>;

    explicit Fft (int sizePowerOfTwo) : n ((size_t) sizePowerOfTwo), twiddle (n / 2), reversed (n)
    {
        for (size_t i = 0; i < n / 2; ++i)
            twiddle[i] = C ((T) std::cos (2 * pi * (double) i / (double) n), (T) -std::sin (2 * pi * (double) i / (double) n));
        for (size_t i = 1; i < n; ++i)
            reversed[i] = (uint32_t) ((reversed[i >> 1] >> 1) | ((i & 1) != 0 ? n >> 1 : 0));
    }

    void forward (C* x) const   { run<false> (x); }
    /** Not scaled: divide by the size afterwards. */
    void inverse (C* x) const   { run<true> (x); }

private:
    template <bool inv> void run (C* x) const
    {
        for (size_t i = 0; i < n; ++i)
            if (i < reversed[i]) std::swap (x[i], x[reversed[i]]);

        for (size_t half = 1, step = n / 2; half < n; half *= 2, step /= 2)
            for (size_t start = 0; start < n; start += 2 * half)
            {
                auto* a = reinterpret_cast<T*> (x + start);
                auto* b = reinterpret_cast<T*> (x + start + half);
                for (size_t k = 0; k < half; ++k)
                {
                    const T wr = twiddle[k * step].real(), wi = inv ? -twiddle[k * step].imag() : twiddle[k * step].imag();
                    const T br = b[2 * k] * wr - b[2 * k + 1] * wi, bi = b[2 * k] * wi + b[2 * k + 1] * wr;
                    const T ar = a[2 * k], ai = a[2 * k + 1];
                    a[2 * k] = ar + br;  a[2 * k + 1] = ai + bi;
                    b[2 * k] = ar - br;  b[2 * k + 1] = ai - bi;
                }
            }
    }

    size_t n;
    std::vector<C> twiddle;
    std::vector<uint32_t> reversed;
};

/** 1 up to 50 kHz, 2 up to 100 kHz, 4 above: keeps bass accuracy the same everywhere. */
inline int rateMultiple (double sampleRate)     { return sampleRate <= 50000 ? 1 : sampleRate <= 100000 ? 2 : 4; }
inline int linearLength (double sampleRate)     { return 16384 * rateMultiple (sampleRate); }
inline int maxFilterLength (double sampleRate)  { return 65536 * rateMultiple (sampleRate); }

/** Impulse response of (curve + gainDb). Low delay starts at once, linear is centred. */
std::vector<float> makeImpulse (const SoundCurve&, double gainDb, Phase, double sampleRate);

/** Where a filter is loudest: every frequency checked, then the top ones sharpened. */
struct Loudest { double db = -300, freq = 0; };
Loudest findLoudest (const std::vector<float>& impulse, double sampleRate);

/** What was done to the level, and why. Goes to the window with the filter it belongs to. */
struct GainInfo
{
    uint32_t id = 0;
    double trim = 0;                // makes room for the EQ's loudest point, 0 or below
    double headroom = 0;            // extra room asked for in the settings, 0 or below
    double match = 0;               // old projects' Mix only, 0 or below
    double compare = 0;             // gain for the dry sound in Compare, 0 or below
    double loudestFreq = 0;         // the point the trim is for
    double loudestNow = 0;          // the finished filter's real maximum, all gains included
    int latency = 0;
    Phase phase = Phase::lowDelay;
    bool legacy = false;
    double total() const            { return trim + headroom + match; }
};

struct FinishedImpulse { std::vector<float> samples; GainInfo gain; bool usable = false; };

/** Makes the filter, measures its real maximum and turns it down to fit. Unusable if it isn't finite. */
FinishedImpulse finishImpulse (const SoundCurve&, double match, double sampleRate);

/** Numbers for many frequencies, real and imaginary parts apart so the CPU can do 4 or 8 at once. */
struct Spectra
{
    std::vector<float> re, im;
    void resize (size_t n)      { re.assign (n, 0.0f); im.assign (n, 0.0f); }
    void clear()                { std::fill (re.begin(), re.end(), 0.0f); std::fill (im.begin(), im.end(), 0.0f); }
};

/** A finished filter, cut into the pieces the convolver needs. */
struct Filter
{
    static constexpr int smallBlock = 128, largeBlock = 1024;
    static constexpr int smallParts = 15;           // samples 128 to 2048 of the impulse
    static constexpr int largeStart = 2048;         // the rest, worked out one large block ahead

    Filter (const std::vector<float>& impulse, double sampleRate);

    std::vector<float> direct;                      // samples 0 to 128
    Spectra small, large;                           // one block's spectrum after another
    int largeParts = 0;

    // These travel with the filter so everything changes in the same crossfade.
    int latency = 0;
    float width = 1, bypassGain = 1;
    GainInfo gain;
};

/**
    Runs filters on a stereo signal with no added delay at any buffer size.
    Two filters can run side by side, which is what makes crossfading possible.
    Left and right go through the FFT together as one complex signal.
*/
class Convolver
{
public:
    void prepare (double sampleRate);

    /** Starts a filter. "fresh" means the input so far was silent, so it's ready at once. */
    void start (int slot, const Filter*, bool fresh);
    void stop (int slot)                    { slots[slot].filter = nullptr; }
    bool isReady (int slot) const           { return slots[slot].ready; }

    /** Most samples push() accepts right now. */
    int maxChunk() const                    { return Filter::smallBlock - pos % Filter::smallBlock; }
    void push (const float* left, const float* right, int num);
    /** The filtered version of the samples just pushed. */
    void read (int slot, float* left, float* right, int num) const;

private:
    using C = std::complex<float>;
    static constexpr int S = Filter::smallBlock, L = Filter::largeBlock;

    struct Slot
    {
        const Filter* filter = nullptr;
        bool counting = false, ready = false;
        std::vector<C> smallOut, largeOut, largeNext;
        Spectra sum;
    };

    void blockEdge();
    static void addProduct (Spectra& sum, const Spectra& x, size_t xAt, const Spectra& h, size_t hAt, int num);

    Fft<float> smallFft { 2 * S }, largeFft { 2 * L };
    Spectra smallHistory, largeHistory, smallSum;
    int smallHead = 0, largeHead = 0, largeSize = 1;
    Slot slots[2];
    std::vector<C> recent, work;                    // recent: the last 2 L samples
    std::vector<float> lineL, lineR;                // last S samples, then the current chunk
    int pos = 0, chunkStart = 0, largeChunk = 0;
};
}