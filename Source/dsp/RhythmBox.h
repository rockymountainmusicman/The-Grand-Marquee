#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// A rhythm box like the first ones: a handful of sounds, each worked out from a few tones and some hiss, and a few old dances to play
// along with. Also the click for recording. Nothing here allocates or waits.
namespace marquee
{
enum Drum { boom, snare, brush, hat, cymbal, claves, block, maraca, tomtom, clickHigh, clickLow, numDrums };

struct Beat
{
    struct Line { Drum drum; const char* steps; };                  // one digit for each step: 0 is a rest, 9 the hardest
    const char* name; int perBeat, beats; std::array<Line, 5> lines;
    int length() const { return perBeat * beats; }
};

inline const std::array<Beat, 11>& beats()
{
    static const std::array<Beat, 11> all { {
        { "No Beat", 1, 4, {} },
        { "Steady Beat", 2, 4, { { { boom, "80008000" }, { snare, "00700070" }, { hat, "75757575" }, {}, {} } } },
        { "Foxtrot", 2, 4,     { { { boom, "80008000" }, { brush, "00700070" }, { hat, "03030303" }, { block, "00000004" }, {} } } },
        { "Swing Band", 3, 4,       { { { cymbal, "700604700604" }, { hat, "000700000700" }, { boom, "500400500400" }, { snare, "000000000003" }, {} } } },
        { "Waltz", 2, 3,       { { { boom, "800000" }, { brush, "006060" }, { hat, "000303" }, {}, {} } } },
        { "March", 4, 4,       { { { boom, "8000000080000000" }, { snare, "0000702200007434" }, { cymbal, "3000000030000000" }, {}, {} } } },
        { "Tango", 4, 4,       { { { boom, "8000700080007000" }, { snare, "3000300030003057" }, { block, "0000000000000050" }, {}, {} } } },
        { "Rhumba", 4, 4,      { { { claves, "7007007000707000" }, { maraca, "5030503050305030" }, { boom, "7000000070000000" }, { tomtom, "0000500000005060" }, {} } } },
        { "Bossa Nova", 4, 4,  { { { claves, "6006006000600600" }, { hat, "5030503050305030" }, { boom, "7000005070000050" }, { maraca, "0020002000200020" }, {} } } },
        { "Slow Rock", 3, 4,   { { { boom, "800000805000" }, { snare, "000700000700" }, { hat, "533433533433" }, {}, {} } } },
        { "Rock", 4, 4,        { { { boom, "8000000080800000" }, { snare, "0000800000008000" }, { hat, "6040604060406040" }, {}, {} } } } } };
    return all;
}

// Swing makes the second half of each beat come later: 0 is straight, 1 is the long-short of a swing band
inline double swung (double beat, double swing) { const double whole = std::floor (beat + 1.0e-9), in = std::max (0.0, beat - whole), half = 0.5 + swing / 6; return whole + (in < 0.5 ? in * 2 * half : half + (in - 0.5) * 2 * (1 - half)); }

class RhythmBox
{
public:
    void prepare (double rate) { fs = (float) rate; for (auto& v : voices) v.on = false; smooth = 1 - std::exp (-6.2832f * 7500 / fs); low = 0; }

    void hit (Drum drum, float touch, int when)
    {
        auto* v = &voices[0]; for (auto& x : voices) { if (! x.on) { v = &x; break; } if (x.age > v->age) v = &x; }
        *v = {}; v->on = true; v->drum = drum; v->touch = touch * touch; v->wait = when;
    }

    // adds n samples to both sides
    void render (float* left, float* right, int n, float level)
    {
        bool any = std::abs (low) > 1.0e-6f; for (const auto& v : voices) any |= v.on; if (! any) return;
        for (int i = 0; i < n; ++i)
        {
            seed = seed * 1664525u + 1013904223u; const float hiss = (float) (std::int32_t) seed / 2147483648.0f; high = hiss - before; before = hiss;      // high: only the bright part
            float y = 0; for (auto& v : voices) if (v.on) { if (v.wait > 0) --v.wait; else y += v.touch * tick (v, 0.5f * high); }
            low += smooth * (y - low);                                                                                                                    // an old wooden loudspeaker
            left[i] += level * low; right[i] += level * low;
        }
        if (std::abs (low) < 1.0e-6f) low = 0;
    }

private:
    struct Voice { bool on = false; Drum drum = boom; float touch = 0; int wait = 0, age = 0; float phase[4] {}, last = 0; } voices[16];

    float tone (Voice& v, int i, float hz) const { auto& p = v.phase[i]; p += hz / fs; p -= std::floor (p); return std::sin (6.2831853f * p); }
    float square (Voice& v, int i, float hz) const { return tone (v, i, hz) > 0 ? 1.0f : -1.0f; }

    float tick (Voice& v, float bright) const
    {
        const float t = (float) v.age++ / fs; auto fall = [t] (float seconds) { return std::exp (-t / seconds); }; const float in = std::min (1.0f, t * 1500); float y = 0, end = 0.5f;
        switch (v.drum)
        {
            case boom:      y = in * 0.95f * tone (v, 0, 52 + 75 * fall (0.028f)) * fall (0.15f); end = 1.2f; break;
            case snare:     y = in * (0.30f * tone (v, 0, 185 + 40 * fall (0.02f)) * fall (0.06f) + 0.75f * bright * fall (0.075f)); end = 0.7f; break;
            case brush:     y = std::min (1.0f, t * 60) * 0.55f * bright * fall (0.085f); end = 0.8f; break;
            case hat:       y = in * 0.95f * bright * fall (0.026f); end = 0.25f; break;
            case cymbal:    { const float ring = 0.25f * (square (v, 0, 3171) + square (v, 1, 4423) + square (v, 2, 5417) + square (v, 3, 6803)); y = in * (0.20f * (ring - v.last) + 0.42f * bright) * (0.35f * fall (0.02f) + 0.65f * fall (0.20f)); v.last = ring; end = 1.6f; break; }
            case claves:    y = in * 0.42f * tone (v, 0, 2350) * fall (0.022f); end = 0.25f; break;
            case block:     y = in * 0.45f * (tone (v, 0, 790) + 0.4f * tone (v, 1, 1290)) * fall (0.028f); end = 0.3f; break;
            case maraca:    y = std::min (1.0f, t * 110) * 0.80f * bright * fall (0.020f); end = 0.25f; break;
            case tomtom:    y = in * 0.60f * tone (v, 0, 165 + 45 * fall (0.03f)) * fall (0.12f); end = 1.0f; break;
            case clickHigh: y = in * 0.50f * tone (v, 0, 1760) * fall (0.016f); end = 0.2f; break;
            case clickLow:  y = in * 0.40f * tone (v, 0, 1175) * fall (0.016f); end = 0.2f; break;
            case numDrums:  break;
        }
        if (t > end) v.on = false;
        return y;
    }

    float fs = 48000, smooth = 0.6f, low = 0, before = 0, high = 0; std::uint32_t seed = 22222;
};
}
