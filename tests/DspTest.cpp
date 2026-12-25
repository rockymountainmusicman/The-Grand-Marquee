// The engine by itself: loading time, tuning, loudness, clicks, silence after a note, folding, and that patterns keep time.
#include "Show.h"
#include <chrono>
#include <cstdio>
#include <map>
#if defined(__SSE__)
 #include <xmmintrin.h>
#endif
#include <string>
using namespace marquee;

static int fails = 0;
#define CHECK(c, ...) do { if (! (c)) { std::printf ("FAIL: "); std::printf (__VA_ARGS__); std::printf ("\n"); ++fails; } } while (0)
using Clock = std::chrono::steady_clock;
static double ms (Clock::time_point a) { return std::chrono::duration<double, std::milli> (Clock::now() - a).count(); }

static std::shared_ptr<const House> house (int k, double rate)            // each worked out once
{
    static std::map<std::pair<int, int>, std::shared_ptr<const House>> made; auto& r = made[{ k, (int) rate }]; if (r == nullptr) r = House::make (k, rate); return r;
}
struct Rig
{
    std::unique_ptr<Show> own { std::make_unique<Show>() }; Show& p { *own };        // too big for the 1 MB stack of a Windows program
    Settings s; double fs; std::vector<float> l, r; std::vector<std::pair<size_t, Light>> pops;
    Rig (int a, int b, double rate) : fs (rate) { p.prepare (rate); auto x = house (a, rate), y = house (b, rate); p.offer (0, x); p.offer (1, y); s.room = 0; s.strings = 0; s.age = 0; s.level = 1; }
    void run (double seconds, int block = 256) { for (int left = (int) (seconds * fs); left > 0; left -= block) { const int n = std::min (block, left); const size_t at = l.size(); l.resize (at + (size_t) n); r.resize (at + (size_t) n); p.render (&l[at], &r[at], n, s, [&] (Light q) { pops.push_back ({ at, q }); }); if (s.playing) s.beat += n / fs * s.bpm / 60; } }
};
static double level (const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += x[i] * x[i]; return std::sqrt (e / (double) (b - a)); }
static void strike (Rig& q, int key, float v) { q.p.noteOn (key, v, q.s); }
static double tone (const std::vector<float>& x, size_t a, size_t n, double hz, double fs)      // strength of one frequency, Hann windowed
{
    const double dr = std::cos (2 * pi / (double) n), di = std::sin (2 * pi / (double) n), er = std::cos (2 * pi * hz / fs), ei = std::sin (2 * pi * hz / fs); double c = 0, s = 0, wr = 1, wi = 0, qr = 1, qi = 0; for (size_t i = 0; i < n; ++i) { const double v = (0.5 - 0.5 * wr) * x[a + i]; c += v * qr; s += v * qi; double z = wr * dr - wi * di; wi = wr * di + wi * dr; wr = z; z = qr * er - qi * ei; qi = qr * ei + qi * er; qr = z; }
    return 4 * std::sqrt (c * c + s * s) / (double) n;
}

int main()
{
#if defined(__SSE__)
    _mm_setcsr (_mm_getcsr() | 0x8040);                                       // as the plugin runs: tiny numbers count as nothing
#endif
    { const auto t = Clock::now(); size_t bytes = 0; for (int k = 0; k < numPianos; ++k) { const auto h = House::make (k, 48000); bytes = h->reels.size() * 2 + h->knocks.size() * 4 + sizeof (House); } std::printf ("a piano is ready in %.0f ms, and takes %.0f MB of memory\n", ms (t) / numPianos, bytes / 1e6); }
    for (int k = 0; k < numPianos; ++k)
    {
        const auto* name = pianos()[(size_t) k].name; double loud = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0 }) for (int key : { 24, 40, 60, 72, 96 })
        {   // in tune: the strongest of the first partials sits where a good tuner puts it
            Rig q (k, k, rate); strike (q, key, 0.7f); q.run (1.0); const auto a = (size_t) (0.1 * rate), n = (size_t) (0.8 * rate); const double x = (key - 64) / 44.0; double best = 0, at = 0; const int h = key < 36 ? 4 : key < 50 ? 2 : 1;
            const double hz = keyHz (key) * std::pow (2.0, x * x * x * (x > 0 ? 16 : 9) / 1200) * h; for (double c = -16; c <= 16; c += 1) { const double v = tone (q.l, a, n, hz * std::pow (2.0, c / 1200), rate); if (v > best) { best = v; at = c; } }
            CHECK (std::abs (at) <= (key < 50 || key > 90 ? 9 : 4) && best > 0, "%s key %d at %.0f: %.0f cents off", name, key, rate, at);
            float top = 0; for (float v : q.l) { CHECK (std::isfinite (v), "not a number"); top = std::max (top, std::abs (v)); } CHECK (top < 1 && top > 0.02, "%s key %d peak %.3f", name, key, top);
        }
        for (int key : { 36, 48, 55, 60, 67, 72, 79 }) { Rig q (k, k, 48000); strike (q, key, 0.7f); q.run (1.0); loud += 10 * std::log10 (std::pow (level (q.l, 0, 48000), 2) + std::pow (level (q.r, 0, 48000), 2)) / 7; }
        double soft; { Rig q (k, k, 48000); strike (q, 60, 0.2f); q.run (0.5); soft = 20 * std::log10 (level (q.l, 0, 24000)); }
        std::printf ("%-20s %6.1f dB, softly %6.1f dB, bottom key %d\n", name, loud, soft, pianos()[(size_t) k].bottom); CHECK (std::abs (loud + 25) < 0.7, "%s is not as loud as the others: %.1f", name, loud);
        {   // a harder blow is louder and brighter
            double was = -99, bright = -99; for (float t : { 0.2f, 0.45f, 0.7f, 1.0f }) { Rig q (k, k, 48000); strike (q, 48, t); q.run (0.5); const double e = 20 * std::log10 (level (q.l, 0, 24000)); std::vector<float> top (q.l.size()); float a1 = 0, a2 = 0; for (size_t i = 0; i < top.size(); ++i) { a1 += 0.2f * (q.l[i] - a1); a2 += 0.2f * (a1 - a2); top[i] = q.l[i] - a1 - (a1 - a2); } const double b = 20 * std::log10 (level (top, 0, 24000)) - e; CHECK (e > was + 2, "%s louder with touch", name); was = e; if (t < 0.3f) bright = b; else if (t > 0.9f) CHECK (b > bright + 2, "%s brighter with touch: %.1f to %.1f", name, bright, b); }
        }
        {   // dampers, pedals, nothing stuck
            Rig q (k, k, 48000); q.s.room = 0; strike (q, 60, 0.9f); q.run (0.5); q.p.noteOff (60); q.run (2.0); CHECK (level (q.l, 96000, 120000) < 2e-4, "%s rings on: %f", name, level (q.l, 96000, 120000)); q.run (2); CHECK (q.p.sounding() == 0, "%s voice stuck", name);
            q.p.setPedal (1); strike (q, 60, 0.9f); q.p.noteOff (60); q.run (1); const size_t a = q.l.size(); CHECK (level (q.l, a - 9600, a) > 1e-3, "the pedal holds"); q.p.setPedal (0.45f); q.run (0.5); const double half = level (q.l, q.l.size() - 4800, q.l.size()); q.p.setPedal (0); q.run (0.5); CHECK (half > 1e-4 && level (q.l, q.l.size() - 4800, q.l.size()) < half * 0.4, "%s a half pedal is in between: %f, then %f", name, half, level (q.l, q.l.size() - 4800, q.l.size())); q.run (3); CHECK (q.p.sounding() == 0, "the pedal lets go");
            strike (q, 48, 0.9f); q.p.setSostenuto (true); q.p.noteOff (48); strike (q, 60, 0.9f); q.p.noteOff (60); q.run (3); CHECK (q.p.sounding() == 1, "the middle pedal holds only what was down"); q.p.setSostenuto (false); q.run (4); CHECK (q.p.sounding() == 0, "and lets go");
        }
    }
    { Rig q (2, 2, 48000); strike (q, 12, 0.8f); q.run (0.5); CHECK (level (q.l, 0, 24000) > 5e-3, "Vienna's extra low keys sound"); Rig r (0, 0, 48000); strike (r, 12, 0.8f); r.run (0.2); CHECK (r.p.sounding() == 0, "the others have none"); }
    {   // the patterns, in time with the song, at every buffer size
        for (int block : { 64, 441, 1024 }) { Rig q (0, 2, 48000); q.s.dazzle = 1; q.s.timing = sixteenth; q.s.scatter = 0; q.s.pattern = chaseUp; q.s.harmony = majorChord; q.s.playing = true; strike (q, 48, 0.8f); q.run (4, block);
            CHECK (q.pops.size() >= 32 && q.pops.size() <= 33, "%d sixteenths in two bars", (int) q.pops.size()); CHECK (q.pops[1].second.key == 52 && q.pops[2].second.key == 55, "the chase goes up"); }
        Rig q (0, 2, 48000); q.s.dazzle = 1; q.s.lights = 20; q.s.blend = 0.5f; strike (q, 48, 0.8f); q.run (5); int second = 0; for (auto& x : q.pops) second += x.second.which; std::printf ("free twinkling: %.1f lights a second (20 asked), %.0f%% from the second piano\n", q.pops.size() / 5.0, 100.0 * second / q.pops.size());
        CHECK (q.pops.size() > 70 && q.pops.size() < 130, "lights a second"); q.p.noteOff (48); q.run (6); CHECK (q.p.sounding() == 0, "the lights go out"); CHECK (level (q.l, q.l.size() - 9600, q.l.size()) < 1e-5, "silence at the end");
    }
    {   // loudness hardly moves from the piano to the lights
        double d[3]; int i = 0; for (float t : { 0.0f, 0.5f, 1.0f }) { Rig q (1, 1, 48000); q.s.dazzle = t; for (int k : { 48, 55, 60, 64 }) strike (q, k, 0.7f); q.run (3); d[i++] = 10 * std::log10 (std::pow (level (q.l, 0, 144000), 2) + std::pow (level (q.r, 0, 144000), 2)); }
        std::printf ("Dazzle at 0, 50 and 100%%: %.1f, %.1f, %.1f dB\n", d[0], d[1], d[2]); CHECK (std::abs (d[1] - d[0]) < 4 && std::abs (d[2] - d[0]) < 4, "Dazzle changes the loudness");
    }
    {   // clicks: what the piano adds in the top of the spectrum may never exceed what a plain blow has, not on a repeated key, a full house or a new piano
        auto jumpOf = [] (const Rig& q) { float j = 0; for (size_t i = 3; i < q.l.size(); ++i) j = std::max (j, std::abs (q.l[i] - 3 * q.l[i - 1] + 3 * q.l[i - 2] - q.l[i - 3])); return j; };
        Rig plain (1, 1, 48000); for (int k = 36; k < 66; ++k) { strike (plain, k, 0.6f); plain.run (0.05); }
        Rig q (0, 0, 48000); q.s.dazzle = 0.3f; q.p.setPedal (1); for (int i = 0; i < 150; ++i) { strike (q, 36 + (i * 7) % 30, 0.6f); if (i % 3 == 0) q.p.noteOff (36 + ((i - 2) * 7) % 30); if (i % 40 == 30) q.p.setPedal (0); if (i % 40 == 35) q.p.setPedal (1); auto n = house (i % 5, 48000); if (i % 10 == 9) q.p.offer (i % 2, n); q.run (0.03); }
        std::printf ("sharpest corner: %.4f in a plain scale, %.4f while everything changes\n", jumpOf (plain), jumpOf (q)); CHECK (jumpOf (q) < 3.5f * jumpOf (plain) + 0.02f, "a click");
    }
    auto cost = [] (const char* what, float dazzle, float blend, int notes, int block)
    {
        Rig q (1, 3, 48000); q.s.dazzle = dazzle; q.s.blend = blend; q.s.lights = 30; q.s.sizeMs = 300; q.s.room = 0.3f; q.s.strings = 0.5f; q.l.reserve (500000); q.r.reserve (500000); q.p.setPedal (1); double worst = 0; const auto a = Clock::now();
        for (int i = 0; i < 200; ++i) { const auto b = Clock::now(); if (i % (200 / notes) == 0) strike (q, 30 + (i * 11) % 60, 0.8f); q.run (0.02, block); worst = std::max (worst, ms (b)); }
        std::printf ("%s: %.1f%% of one core, the busiest 20 ms %.1f%%\n", what, ms (a) / 40, worst * 5); return ms (a) / 40;
    };
    cost ("ten notes, pedal down", 0, 0, 10, 128); cost ("forty notes, pedal down", 0, 0, 40, 128); cost ("forty notes on two pianos with lights", 0.5f, 0.5f, 40, 64);
    std::printf (fails ? "%d FAILURES\n" : "All engine tests passed\n", fails); return fails ? 1 : 0;
}
