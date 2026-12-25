#pragma once

#include <algorithm>
#include <vector>

// A roll for the player piano: the opening of Beethoven's Sonata no. 14, "Moonlight" (1801), written out here note by note from the
// music itself, bars 1 to 9, with a closing chord of our own because bar 10 would lead on.
namespace marquee
{
struct RollEvent { double beat; int key; float touch; };            // touch 0: let go. key -1: pedal, down when touch is above 0

inline std::vector<RollEvent> moonlight()
{
    std::vector<RollEvent> r;
    auto note = [&] (double at, double length, int key, float touch) { r.push_back ({ at, key, touch }); r.push_back ({ at + length, key, 0 }); };
    struct Third { int a, b, c; }; struct Bass { double at, length; int keys[3]; }; struct Tune { double at, length; int key; };
    static const Third bars[9][4] {
        { { 56, 61, 64 }, { 56, 61, 64 }, { 56, 61, 64 }, { 56, 61, 64 } }, { { 56, 61, 64 }, { 56, 61, 64 }, { 56, 61, 64 }, { 56, 61, 64 } },
        { { 57, 61, 64 }, { 57, 61, 64 }, { 57, 62, 66 }, { 57, 62, 66 } }, { { 56, 60, 66 }, { 56, 61, 64 }, { 56, 61, 63 }, { 54, 60, 63 } },
        { { 52, 56, 61 }, { 56, 61, 64 }, { 56, 61, 64 }, { 56, 61, 64 } }, { { 56, 63, 66 }, { 56, 63, 66 }, { 56, 63, 66 }, { 56, 63, 66 } },
        { { 56, 61, 64 }, { 56, 61, 64 }, { 57, 61, 66 }, { 57, 61, 66 } }, { { 56, 59, 64 }, { 56, 59, 64 }, { 57, 59, 63 }, { 57, 59, 63 } },
        { { 56, 59, 64 }, { 56, 59, 64 }, { 56, 59, 64 }, { 56, 59, 64 } } };
    static const Bass bass[] { { 0, 4, { 37, 49, 0 } }, { 4, 4, { 35, 47, 0 } }, { 8, 2, { 33, 45, 0 } }, { 10, 2, { 30, 42, 0 } }, { 12, 2, { 32, 44, 0 } }, { 14, 2, { 32, 44, 0 } }, { 16, 4, { 37, 44, 49 } },
                               { 20, 4, { 36, 44, 48 } }, { 24, 2, { 37, 49, 0 } }, { 26, 2, { 30, 42, 0 } }, { 28, 2, { 35, 47, 0 } }, { 30, 2, { 35, 47, 0 } }, { 32, 4, { 40, 52, 0 } } };
    static const Tune tune[] { { 19, 0.7, 68 }, { 19.75, 0.22, 68 }, { 20, 2.9, 68 }, { 23, 0.7, 68 }, { 23.75, 0.22, 68 }, { 24, 1.95, 68 }, { 26, 1.95, 69 }, { 28, 1.95, 68 }, { 30, 0.95, 66 }, { 31, 0.95, 71 } };
    for (int b = 0; b < 9; ++b)
        for (int q = 0; q < 4; ++q)
        {   // twelve soft triplets to the bar, breathing a little
            const auto& t = bars[b][q]; const double at = b * 4 + q; const float soft = 0.27f + 0.03f * (float) (q % 2 == 0) + (b == 6 || b == 7 ? 0.04f : 0.0f);
            note (at, 0.33, t.a, soft + 0.03f); note (at + 1 / 3.0, 0.33, t.b, soft - 0.01f); note (at + 2 / 3.0, 0.32, t.c, soft + 0.01f);
        }
    for (const auto& x : bass) { r.push_back ({ x.at - 0.02, -1, 0 }); r.push_back ({ x.at + 0.12, -1, 1 }); for (int k : x.keys) if (k > 0) note (x.at, x.length - 0.03, k, k < 44 ? 0.42f : 0.34f); }
    for (double at : { 13.0, 14.98, 30.98 }) { r.push_back ({ at - 0.02, -1, 0 }); r.push_back ({ at + 0.1, -1, 1 }); }
    for (const auto& x : tune) note (x.at + 0.015, x.length, x.key, x.length < 0.3 ? 0.50f : 0.60f);
    int n = 0; for (int k : { 28, 40, 52, 56, 59, 64 }) note (36.35 + 0.05 * n++, 5, k, 0.30f);                       // our own ending
    r.push_back ({ 36.2, -1, 0 }); r.push_back ({ 36.75, -1, 1 }); r.push_back ({ 42.5, -1, 0 });
    std::stable_sort (r.begin(), r.end(), [] (const RollEvent& a, const RollEvent& b) { return a.beat < b.beat || (a.beat == b.beat && a.touch < b.touch); });
    return r;
}
constexpr double rollBpm = 54, rollEnd = 43;
inline double rollTempo (double beat) { return beat > 32 ? rollBpm * (1 - 0.055 * std::min (beat - 32, 5.0)) : rollBpm; }      // slowing down towards the end
}
