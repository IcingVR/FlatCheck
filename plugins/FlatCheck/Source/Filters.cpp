#include "Filters.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace flat
{
static std::vector<float> makeImpulse (const SoundCurve& curve, double gainDb, Phase phase, double sampleRate, bool extraLong)
{
    const int multiple = rateMultiple (sampleRate);
    const int size = (extraLong ? 262144 : 65536) * multiple;
    const Fft<double> fft (size);
    using C = std::complex<double>;

    // The curve on 8192 closely spaced points. Reading between them is much
    // faster than working it out for every one of the FFT's frequencies.
    constexpr int points = 8192;
    const double first = std::log (4.0), last = std::log (designRate / 2);
    std::vector<double> table ((size_t) points + 1);
    double lowest = 1e9;
    for (int i = 0; i <= points; ++i)
    {
        table[(size_t) i] = curve.db (std::exp (first + (last - first) * i / points)) + gainDb;
        lowest = std::min (lowest, table[(size_t) i]);
    }

    const double toLog = std::log (10.0) / 20.0;
    std::vector<C> x ((size_t) size);
    for (int k = 0; k <= size / 2; ++k)
    {
        const double at = std::clamp ((std::log (std::max (k * sampleRate / size, 1.0)) - first) / (last - first), 0.0, 1.0) * points;
        const int i = std::min ((int) at, points - 1);
        const double v = (table[(size_t) i] + (at - i) * (table[(size_t) i + 1] - table[(size_t) i])) * toLog;
        x[(size_t) k] = phase == Phase::linear ? std::exp (v) : v;
        if (k > 0 && k < size / 2) x[(size_t) (size - k)] = x[(size_t) k];
    }

    if (phase == Phase::linear)
    {
        const int n = linearLength (sampleRate), half = n / 2;
        fft.inverse (x.data());
        std::vector<float> h ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            // Full strength in the middle half, then a smooth fade to nothing.
            const double away = std::abs (i - half) / (double) half;
            const double w = away < 0.5 ? 1.0 : 0.5 + 0.5 * std::cos (2 * pi * (away - 0.5));
            h[(size_t) i] = (float) (x[(size_t) ((i - half + size) % size)].real() / size * w);
        }
        return h;
    }

    // Minimum phase: fold the "cepstrum" so all the energy comes as early as it can.
    fft.inverse (x.data());
    for (int i = 0; i < size; ++i)
    {
        auto& v = x[(size_t) i];
        v = v.real() / size * (i == 0 || i == size / 2 ? 1.0 : i < size / 2 ? 2.0 : 0.0);
    }
    fft.forward (x.data());
    for (auto& v : x) v = std::exp (v);
    fft.inverse (x.data());

    // Almost every EQ fits the short length. Very narrow bass bands get the long one.
    int n = (extraLong ? 65536 : 16384) * multiple;
    double tail = 0;
    for (int i = n * 3 / 4; i < size / 2; ++i) tail += std::abs (x[(size_t) i].real()) / size;
    if (! extraLong && tail > 0.002 * std::pow (10.0, lowest / 20))
        return makeImpulse (curve, gainDb, phase, sampleRate, true);

    std::vector<float> h ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double t = std::max (0.0, (i - n * 0.75) / (n * 0.25));
        h[(size_t) i] = (float) (x[(size_t) i].real() / size * (0.5 + 0.5 * std::cos (pi * t)));
    }
    return h;
}

std::vector<float> makeImpulse (const SoundCurve& curve, double gainDb, Phase phase, double sampleRate)
{
    return makeImpulse (curve, gainDb, phase, sampleRate, false);
}

//==============================================================================
Filter::Filter (const std::vector<float>& h, double)
{
    const auto at = [&] (int i) { return i < (int) h.size() ? h[(size_t) i] : 0.0f; };
    for (int i = 0; i < smallBlock; ++i) direct.push_back (at (i));

    largeParts = std::max (0, ((int) h.size() - largeStart + largeBlock - 1) / largeBlock);

    const auto cut = [&] (Spectra& out, int start, int block, int parts)
    {
        const Fft<float> fft (2 * block);
        std::vector<std::complex<float>> x ((size_t) (2 * block));
        out.resize ((size_t) (2 * block * parts));
        for (int p = 0; p < parts; ++p)
        {
            for (int i = 0; i < 2 * block; ++i) x[(size_t) i] = i < block ? at (start + p * block + i) : 0.0f;
            fft.forward (x.data());
            for (int i = 0; i < 2 * block; ++i)
            {
                out.re[(size_t) (p * 2 * block + i)] = x[(size_t) i].real() / (float) (2 * block);
                out.im[(size_t) (p * 2 * block + i)] = x[(size_t) i].imag() / (float) (2 * block);
            }
        }
    };
    cut (small, smallBlock, smallBlock, smallParts);
    cut (large, largeStart, largeBlock, largeParts);
}

//==============================================================================
void Convolver::prepare (double sampleRate)
{
    largeSize = maxFilterLength (sampleRate) / L;
    smallHistory.resize ((size_t) (2 * S * Filter::smallParts));
    largeHistory.resize ((size_t) (2 * L * largeSize));
    smallSum.resize ((size_t) (2 * S));
    recent.assign ((size_t) (2 * L), C());
    work.assign ((size_t) (2 * L), C());
    lineL.assign ((size_t) (2 * S), 0.0f);
    lineR.assign ((size_t) (2 * S), 0.0f);
    for (auto& s : slots)
    {
        s.filter = nullptr;
        s.counting = s.ready = false;
        s.smallOut.assign ((size_t) S, C());
        s.largeOut.assign ((size_t) L, C());
        s.largeNext.assign ((size_t) L, C());
        s.sum.resize ((size_t) (2 * L));
    }
    pos = chunkStart = smallHead = largeHead = 0;
}

void Convolver::start (int slot, const Filter* f, bool fresh)
{
    auto& s = slots[slot];
    s.filter = f;
    s.counting = false;
    s.ready = fresh;
    std::fill (s.smallOut.begin(), s.smallOut.end(), C());
    std::fill (s.largeOut.begin(), s.largeOut.end(), C());
    std::fill (s.largeNext.begin(), s.largeNext.end(), C());
}

void Convolver::addProduct (Spectra& sum, const Spectra& x, size_t xAt, const Spectra& h, size_t hAt, int num)
{
    float* const sr = sum.re.data();        float* const si = sum.im.data();
    const float* const xr = x.re.data() + xAt; const float* const xi = x.im.data() + xAt;
    const float* const hr = h.re.data() + hAt; const float* const hi = h.im.data() + hAt;
    for (int i = 0; i < num; ++i)
    {
        sr[i] += xr[i] * hr[i] - xi[i] * hi[i];
        si[i] += xr[i] * hi[i] + xi[i] * hr[i];
    }
}

void Convolver::blockEdge()
{
    const auto store = [this] (const Fft<float>& fft, int block, Spectra& history, int& head, int count)
    {
        // The last two blocks, oldest first, read out of the circular "recent" buffer.
        for (int i = 0; i < 2 * block; ++i)
            work[(size_t) i] = recent[(size_t) ((pos - 2 * block + i + 4 * L) % (2 * L))];
        fft.forward (work.data());
        head = (head + count - 1) % count;
        for (int i = 0; i < 2 * block; ++i)
        {
            history.re[(size_t) (head * 2 * block + i)] = work[(size_t) i].real();
            history.im[(size_t) (head * 2 * block + i)] = work[(size_t) i].imag();
        }
    };
    const auto finish = [this] (const Fft<float>& fft, const Spectra& sum, int block, std::vector<C>& out)
    {
        for (int i = 0; i < 2 * block; ++i) work[(size_t) i] = C (sum.re[(size_t) i], sum.im[(size_t) i]);
        fft.inverse (work.data());
        std::copy_n (work.begin() + block, block, out.begin());
    };

    store (smallFft, S, smallHistory, smallHead, Filter::smallParts);

    const int step = (pos % L) / S, steps = L / S;
    if (step == 0)
    {
        store (largeFft, L, largeHistory, largeHead, largeSize);
        for (auto& s : slots)
        {
            if (s.filter == nullptr) continue;
            s.largeOut.swap (s.largeNext);
            s.ready = s.ready || s.counting;        // a whole large block has been counted by now
            s.counting = true;
            s.sum.clear();
        }
    }

    for (auto& s : slots)
    {
        if (s.filter == nullptr) continue;

        smallSum.clear();
        for (int p = 0; p < Filter::smallParts; ++p)
            addProduct (smallSum, smallHistory, (size_t) ((smallHead + p) % Filter::smallParts * 2 * S), s.filter->small, (size_t) (p * 2 * S), 2 * S);
        finish (smallFft, smallSum, S, s.smallOut);

        // The long part has time to spare, so do an eighth of it at every small edge
        // instead of everything at once. That avoids CPU spikes.
        if (! s.counting) continue;
        for (int p = s.filter->largeParts * step / steps; p < s.filter->largeParts * (step + 1) / steps; ++p)
            addProduct (s.sum, largeHistory, (size_t) ((largeHead + p) % largeSize * 2 * L), s.filter->large, (size_t) (p * 2 * L), 2 * L);
        if (step == steps - 1)
            finish (largeFft, s.sum, L, s.largeNext);
    }
}

void Convolver::push (const float* left, const float* right, int num)
{
    jassert (num <= maxChunk());
    if (pos % S == 0) blockEdge();

    chunkStart = pos % S;
    if (chunkStart == 0)
    {
        std::copy_n (lineL.begin() + S, S, lineL.begin());
        std::copy_n (lineR.begin() + S, S, lineR.begin());
    }
    std::copy_n (left,  num, lineL.begin() + S + chunkStart);
    std::copy_n (right, num, lineR.begin() + S + chunkStart);
    for (int i = 0; i < num; ++i)
        recent[(size_t) ((pos + i) % (2 * L))] = C (left[i], right[i]);

    pos = (pos + num) % (2 * L);
    largeChunk = (pos - num + 2 * L) % L;
}

void Convolver::read (int slot, float* left, float* right, int num) const
{
    const auto& s = slots[slot];
    for (int i = 0; i < num; ++i)
    {
        const auto v = s.smallOut[(size_t) (chunkStart + i)] + s.largeOut[(size_t) (largeChunk + i)];
        left[i] = v.real();
        right[i] = v.imag();
    }
    for (int j = 0; j < S; ++j)
    {
        const float g = s.filter->direct[(size_t) j];
        juce::FloatVectorOperations::addWithMultiply (left,  lineL.data() + S + chunkStart - j, g, num);
        juce::FloatVectorOperations::addWithMultiply (right, lineR.data() + S + chunkStart - j, g, num);
    }
}
}