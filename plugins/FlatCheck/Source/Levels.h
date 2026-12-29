#pragma once

// FlatCheck - sample peaks, measured on the audio thread and read by the window.
// These are the largest samples, not "true peaks" between samples, and not loudness.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace flat
{
/** One place in the signal. measure() is for the audio thread: no locks, no memory, nothing that grows. */
class LevelTap
{
public:
    void measure (const float* const* data, int numChannels, int num) noexcept
    {
        channels.store (numChannels, std::memory_order_relaxed);
        for (int c = 0; c < numChannels && c < 2; ++c)
        {
            float top = 0;
            for (int i = 0; i < num; ++i) top = std::max (top, std::abs (data[c][i]));
            auto& ch = side[(size_t) c];
            raise (ch.live, top);
            raise (ch.highest, top);
            if (top > 1.0f) ch.over.store (true, std::memory_order_relaxed);
        }
    }

    int numChannels() const noexcept            { return channels.load (std::memory_order_relaxed); }
    /** The largest sample since the last call: feeds the moving bar. */
    float takeLive (int c) noexcept             { return side[(size_t) c].live.exchange (0.0f); }
    /** The largest sample since clear(). */
    float highest (int c) const noexcept        { return side[(size_t) c].highest.load(); }
    /** Whether any sample went past full scale since clear(). */
    bool wentOver (int c) const noexcept        { return side[(size_t) c].over.load(); }

    void dropLive() noexcept                    { for (auto& s : side) s.live = 0.0f; }
    void clear() noexcept                       { for (auto& s : side) { s.live = 0.0f; s.highest = 0.0f; s.over = false; } }

private:
    static void raise (std::atomic<float>& to, float v) noexcept
    {
        float old = to.load (std::memory_order_relaxed);
        while (v > old && ! to.compare_exchange_weak (old, v)) {}
    }
    struct Side { std::atomic<float> live { 0 }, highest { 0 }; std::atomic<bool> over { false }; };
    std::array<Side, 2> side;
    std::atomic<int> channels { 2 };
};

/** How a bar moves: up at once, holds for 0.3 s, then falls 24 dB a second, at any screen rate. */
struct BarMotion
{
    static constexpr double holdSeconds = 0.3, fallPerSecond = 24, bottom = -200;
    double level = bottom, hold = 0;

    void update (float peak, double seconds)
    {
        const double held = std::min (hold, seconds);
        hold -= held;
        level = std::max (bottom, level - fallPerSecond * (seconds - held));
        const double now = peak > 0 ? 20 * std::log10 ((double) peak) : bottom;
        if (now >= level && peak > 0) { level = now; hold = holdSeconds; }
    }
};
}
