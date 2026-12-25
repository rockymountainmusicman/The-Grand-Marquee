#pragma once

#include "Measured.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define MARQUEE_SSE 1
#elif defined (__ARM_NEON) || defined (_M_ARM64)
 #include <arm_neon.h>
 #define MARQUEE_NEON 1
#endif

// The pianos, without a single recording. Measured.h says how the strings of real pianos ring; from that a House works out every key of
// one piano: each partial of each string with its own pitch, strength and time to die, the knock of the hammer, and a short reel of every
// note for the lights (grains) to be cut from. That takes a fraction of a second.
namespace marquee
{
constexpr double pi = 3.14159265358979323846;
constexpr int lowKey = 12, highKey = 108, numKeys = highKey - lowKey + 1, maxPoles = 128;

// four numbers at a time
struct F4
{
   #if MARQUEE_SSE
    __m128 v; static F4 load (const float* p) { return { _mm_loadu_ps (p) }; } static F4 of (float x) { return { _mm_set1_ps (x) }; } void store (float* p) const { _mm_storeu_ps (p, v); }
    F4 operator+ (F4 o) const { return { _mm_add_ps (v, o.v) }; } F4 operator- (F4 o) const { return { _mm_sub_ps (v, o.v) }; } F4 operator* (F4 o) const { return { _mm_mul_ps (v, o.v) }; }
   #elif MARQUEE_NEON
    float32x4_t v; static F4 load (const float* p) { return { vld1q_f32 (p) }; } static F4 of (float x) { return { vdupq_n_f32 (x) }; } void store (float* p) const { vst1q_f32 (p, v); }
    F4 operator+ (F4 o) const { return { vaddq_f32 (v, o.v) }; } F4 operator- (F4 o) const { return { vsubq_f32 (v, o.v) }; } F4 operator* (F4 o) const { return { vmulq_f32 (v, o.v) }; }
   #else
    float v[4]; static F4 load (const float* p) { return { { p[0], p[1], p[2], p[3] } }; } static F4 of (float x) { return { { x, x, x, x } }; } void store (float* p) const { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    F4 operator+ (F4 o) const { F4 r; for (int i = 0; i < 4; ++i) r.v[i] = v[i] + o.v[i]; return r; } F4 operator- (F4 o) const { F4 r; for (int i = 0; i < 4; ++i) r.v[i] = v[i] - o.v[i]; return r; } F4 operator* (F4 o) const { F4 r; for (int i = 0; i < 4; ++i) r.v[i] = v[i] * o.v[i]; return r; }
   #endif
    float sum() const { float a[4]; store (a); return a[0] + a[1] + a[2] + a[3]; }
};

struct Piano
{
    const char* name; const char* about;
    const unsigned char* source;                                    // what it was measured from (Measured.h)
    int bottom;                                                     // its lowest key
    float length;                                                   // how much longer its bass strings are than the measured piano's: 1 the same. Longer ones ring purer and longer
    float ring, tilt, body, sparkle;                                // time to die; dB per octave above 1 kHz; dB of extra depth below 200 Hz; dB above 5 kHz
    float knock, detune, width, trimDb;
    bool upright;
};
constexpr int numPianos = 5;
inline const std::array<Piano, numPianos>& pianos()
{
    static const std::array<Piano, numPianos> p { {
        { "Hamamatsu Grand",    "The bright studio grand that cuts through any band",             measured::yamaha,   21, 1.13f, 1.08f,  0.0f, 0.5f,  0.0f, 1.0f,  1.0f, 1.0f,  1.4f, false },
        { "Astoria Grand",      "The New York concert grand: singing, dark and powerful",         measured::steinway, 21, 1.28f, 1.12f, -0.3f, 1.0f,  0.0f, 0.9f,  1.0f, 0.9f,  0.7f, false },
        { "Vienna Grand",       "Ninety-seven keys, deep and round, with the extra low notes",    measured::kawai,    12, 1.30f, 1.25f, -1.6f, 3.0f, -2.0f, 0.7f,  0.8f, 1.0f, -1.0f, false },
        { "Scottsdale Grand",   "Strings that end on titanium: brilliant, and rings forever",     measured::steinway, 21, 1.30f, 1.60f,  1.3f, 0.0f,  2.5f, 0.8f,  0.7f, 1.15f, -1.4f, false },
        { "Parlor Upright '27", "A tall old upright: tubby low end, warm middle, a little growl", measured::upright,  21, 1.06f, 0.95f, -0.8f, 2.0f, -1.0f, 1.3f,  2.0f, 0.75f, 1.9f, true },
    } };
    return p;
}

inline double keyHz (double key) { return 440.0 * std::pow (2.0, (key - 69.0) / 12.0); }
inline float quirk (int key, int salt) { auto h = (std::uint32_t) (key * 7349 + salt * 91193); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (float) (h % 2001) / 1000.0f - 1.0f; }   // -1 to 1, always the same for the same key
inline float gainOf (float db) { return std::pow (10.0f, db / 20.0f); }

struct Pole { float hz, cents, decay, lx, ly, rx, ry; int partial; };       // cents: how far this string is from the middle of its partial

struct Key
{
    int count = 0; std::array<Pole, maxPoles> pole;
    std::vector<float> touch;                                       // [layer][partial], in dB
    int partials = 0; float loud = 0.1f;                            // how loud it is when struck at refTouch
};

struct House
{
    int piano = 0; double rate = 48000; int layers = 0; std::array<float, 8> layerTouch {}; float refTouch = 0.66f;
    std::array<Key, numKeys> keys;
    int reelLength = 0, knockLength = 0; static constexpr int reelStep = 480;
    std::vector<std::int16_t> reels; std::vector<float> reelLoud, knocks;       // [key][sample], [key][step], [key][channel][sample]
    const std::int16_t* reel (int key) const { return reels.data() + (size_t) (key - lowKey) * (size_t) reelLength; }
    const float* knock (int key, int channel) const { return knocks.data() + ((size_t) (key - lowKey) * 2 + (size_t) channel) * (size_t) knockLength; }
    float reelLevel (int key, int at) const { return reelLoud[(size_t) (key - lowKey) * (size_t) (reelLength / reelStep) + (size_t) std::clamp (at / reelStep, 0, reelLength / reelStep - 1)]; }

    // how much louder or softer each partial is at this touch, in dB
    float touchDb (const Key& k, int partial, float touch) const
    {
        const int p = std::min (partial, k.partials) - 1; int i = 0; while (i < layers - 2 && touch > layerTouch[(size_t) i + 1]) ++i;
        const float a = (touch - layerTouch[(size_t) i]) / (layerTouch[(size_t) i + 1] - layerTouch[(size_t) i]), t = std::clamp (a, -0.7f, 1.5f);
        const float lo = k.touch[(size_t) (i * k.partials + p)], hi = k.touch[(size_t) ((i + 1) * k.partials + p)]; return std::clamp (lo + t * (hi - lo), -50.0f, 24.0f);
    }

    static std::shared_ptr<const House> make (int which, double rate)
    {
        auto h = std::make_shared<House>(); h->piano = std::clamp (which, 0, numPianos - 1); h->rate = rate; const auto& p = pianos()[(size_t) h->piano];
        struct Heard { int key, count, partials; const unsigned char *pole, *touch, *noise; }; std::vector<Heard> heard;
        const unsigned char* d = p.source; const int n = *d++; h->layers = *d++; for (int i = 0; i < h->layers; ++i) h->layerTouch[(size_t) i] = *d++ / 255.0f;
        h->refTouch = h->layerTouch[(size_t) (h->layers > 2 ? h->layers - 2 : h->layers - 1)];
        for (int i = 0; i < n; ++i) { Heard q {}; q.key = d[0]; q.count = d[1]; q.partials = d[2]; q.pole = d + 3; q.touch = q.pole + q.count * 8; q.noise = q.touch + h->layers * q.partials; d = q.noise + 32; heard.push_back (q); }
        auto dB = [] (int v) { return (float) v * 0.45f - 110.0f; }; auto rateOf = [] (int v) { return 0.1f * std::pow (1000.0f, (float) v / 255.0f); };
        auto strength = [&] (const Heard& q, int partial) { float e = 0; for (int i = 0; i < q.count; ++i) if (q.pole[i * 8] == partial) { const float a = gainOf (dB (q.pole[i * 8 + 4])), b = gainOf (dB (q.pole[i * 8 + 6])); e += a * a + b * b; } return 10 * std::log10 (e + 1e-12f); };

        auto middleOf = [&] (const Heard& q, int partial)           // where the strings of one key put a partial, all together, in cents
        {
            float sum = 0, weight = 0;
            for (int j = 0; j < q.count; ++j) if (q.pole[j * 8] == partial) { int c = q.pole[j * 8 + 1] | (q.pole[j * 8 + 2] << 8); if (c > 32767) c -= 65536; const float w = gainOf (dB (q.pole[j * 8 + 4])) + gainOf (dB (q.pole[j * 8 + 6])); sum += w * (float) c * 0.1f; weight += w; }
            return sum / (weight + 1e-12f);
        };
        std::vector<const Heard*> from ((size_t) numKeys);
        for (int key = lowKey; key <= highKey; ++key)
        {
            const Heard *near = &heard[0], *other = nullptr; for (const auto& q : heard) if (std::abs (q.key - key) < std::abs (near->key - key)) near = &q;
            for (const auto& q : heard) if ((key > near->key && q.key > near->key) || (key < near->key && q.key < near->key)) if (other == nullptr || std::abs (q.key - key) < std::abs (other->key - key)) other = &q;
            const float mix = other != nullptr ? (float) (key - near->key) / (float) (other->key - near->key) : 0.0f;
            from[(size_t) (key - lowKey)] = near; auto& k = h->keys[(size_t) (key - lowKey)]; k.partials = near->partials;
            k.touch.resize ((size_t) (h->layers * k.partials)); for (size_t i = 0; i < k.touch.size(); ++i) k.touch[i] = ((float) near->touch[i] - 128.0f) / 2.5f;
            // tuned like a good tuner would: the treble a little high, the bass a little low, and no two keys quite alike
            const double x = (key - 64) / 44.0, tuned = keyHz (key) * std::pow (2.0, (x * x * x * (x > 0 ? 16 : 9) + 0.5 * quirk (key, 1)) / 1200);
            const float bass = std::clamp ((60.0f - (float) key) / 24.0f, 0.0f, 1.0f), stiff = std::pow (p.length, -2.5f * bass) , ringing = 1 / (p.ring * (1 + 0.06f * quirk (key, 2)) * (1 + 0.25f * (p.length - 1) * bass));
            const float beyond = key < 21 ? (float) (21 - key) : 0.0f;
            std::vector<float> even ((size_t) k.partials + 1, 0.0f); if (other != nullptr) for (int q = 1; q <= std::min (k.partials, other->partials); ++q) even[(size_t) q] = std::clamp (mix * (strength (*other, q) - strength (*near, q)), -9.0f, 9.0f);
            const float lowest = std::max (0.0f, middleOf (*near, 1)), first = lowest * stiff;                                   // a tuner listens to the first partial, so that is the one that is in tune
            float energy = 0;
            for (int i = 0; i < near->count && k.count < maxPoles; ++i)
            {
                const auto* b = near->pole + i * 8; Pole o; o.partial = b[0]; int c = b[1] | (b[2] << 8); if (c > 32767) c -= 65536;
                const float middle = middleOf (*near, b[0]); o.cents = std::clamp (((float) c * 0.1f - middle) * p.detune * std::clamp ((float) (108 - key) / 24.0f, 0.25f, 1.0f), -9.0f, 9.0f); const float sharp = (middle > 0 ? middle * stiff : middle) - first;          // stiffness sharpens the high partials: less so on longer strings
                o.hz = (float) (tuned * o.partial * std::pow (2.0, sharp / 1200.0)); if (o.hz > 0.45 * rate || o.hz > 19000) continue;
                const float f = std::max (o.hz, 20.0f), eq = even[(size_t) o.partial] + p.tilt * std::max (0.0f, std::log2 (f / 1000)) + p.body / (1 + (f / 200) * (f / 200)) + p.sparkle / (1 + (5000 / f) * (5000 / f)) - beyond * 0.35f * (o.partial < 3 ? 2.0f : 0.5f);
                o.decay = std::clamp (rateOf (b[3]) * ringing, 0.08f, 120.0f);
                const float l = gainOf (dB (b[4]) + eq), r = gainOf (dB (b[6]) + eq), pl = (float) (b[5] * 2 * pi / 255), pr = (float) (b[7] * 2 * pi / 255);
                o.lx = l * std::cos (pl); o.ly = l * std::sin (pl); o.rx = r * std::cos (pr); o.ry = r * std::sin (pr);
                const float mid = 0.5f, keep = p.width; const float mx = (o.lx + o.rx) * mid, my = (o.ly + o.ry) * mid, sx = (o.lx - o.rx) * mid * keep, sy = (o.ly - o.ry) * mid * keep; o.lx = mx + sx; o.rx = mx - sx; o.ly = my + sy; o.ry = my - sy;
                energy += o.lx * o.lx + o.ly * o.ly + o.rx * o.rx + o.ry * o.ry; k.pole[(size_t) k.count++] = o;
            }
            k.loud = 0.5f * std::sqrt (energy) + 1e-6f;
        }

        // the hammer's knock: noise in sixteen bands, each with its own strength and time to die
        h->knockLength = (int) (0.30 * rate); h->knocks.assign ((size_t) (numKeys * 2 * h->knockLength), 0.0f); std::uint32_t seed = 0x9E3779B9u;
        std::vector<float> hiss[2]; for (auto& s : hiss) { s.resize ((size_t) h->knockLength * 2); for (auto& v : s) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; v = (float) ((double) seed / 2147483648.0 - 1.0) * 1.7320508f; } }
        for (int key = lowKey; key <= highKey; ++key)
            for (int b = 0; b < 16; ++b)
            {
                const auto* q = from[(size_t) (key - lowKey)]->noise + b * 2; const double lo = 40 * std::pow (400.0, b / 16.0), hi = 40 * std::pow (400.0, (b + 1) / 16.0), mid = std::sqrt (lo * hi); if (hi > 0.45 * rate) break;
                const double w = 2 * pi * mid / rate, alpha = std::sin (w) * (hi - lo) / mid / 2, a0 = 1 + alpha; const auto b0 = (float) (alpha / a0), a1 = (float) (-2 * std::cos (w) / a0), a2 = (float) ((1 - alpha) / a0);
                const float level = 0.7071f * gainOf (dB (q[0])) / (float) std::sqrt (0.5 * pi * (hi - lo) / rate), fall = (float) std::exp (-std::max (9.0, (double) rateOf (q[1]) * 1.0) / rate); const int skip = (int) ((key * 389 + b * 1531) % h->knockLength);
                for (int c = 0; c < 2; ++c)
                {
                    float z1 = 0, z2 = 0, u1 = 0, u2 = 0, g = level; auto* out = h->knocks.data() + ((size_t) (key - lowKey) * 2 + (size_t) c) * (size_t) h->knockLength; const float *own = hiss[c].data() + skip, *both = hiss[0].data() + skip;
                    for (int i = 0; i < h->knockLength; ++i) { const float x = 0.6f * own[i] + 0.8f * both[i], y = b0 * x + z1; z1 = z2 - a1 * y; z2 = -b0 * x - a2 * y; const float v = b0 * y + u1; u1 = u2 - a1 * v; u2 = -b0 * y - a2 * v; out[i] += v * g * p.knock; g *= fall; }
                }
            }
        for (int i = 0; i < numKeys * 2; ++i) { auto* o = h->knocks.data() + (size_t) i * (size_t) h->knockLength; const int in = (int) (0.0008 * rate), end = h->knockLength / 5; for (int j = 0; j < in; ++j) o[j] *= (float) j / (float) in; for (int j = 0; j < end; ++j) o[h->knockLength - 1 - j] *= (float) j / (float) end; }

        // the reels: every note once, a little over a second and a half, for the lights
        h->reelLength = ((int) (1.6 * rate) / reelStep) * reelStep; h->reels.resize ((size_t) numKeys * (size_t) h->reelLength); h->reelLoud.resize ((size_t) (numKeys * (h->reelLength / reelStep)));
        std::vector<float> tape ((size_t) h->reelLength + 4);
        for (int key = lowKey; key <= highKey; ++key)
        {
            const auto& k = h->keys[(size_t) (key - lowKey)]; std::fill (tape.begin(), tape.end(), 0.0f);
            for (int i = 0; i < k.count; i += 4)
            {
                float x[4] {}, y[4] {}, c[4] {}, s[4] {}; for (int j = 0; j < 4 && i + j < k.count; ++j) { const auto& o = k.pole[(size_t) (i + j)]; const double w = 2 * pi * o.hz / rate, r = std::exp (-o.decay / rate); x[j] = 0.5f * (o.lx + o.rx); y[j] = 0.5f * (o.ly + o.ry); c[j] = (float) (std::cos (w) * r); s[j] = (float) (std::sin (w) * r); }
                F4 X = F4::load (x), Y = F4::load (y); const F4 C = F4::load (c), S = F4::load (s);
                // four samples in a row, four partials each: turn the sums the other way round
                for (int t = 0; t < h->reelLength; ++t) { tape[(size_t) t] += X.sum(); const F4 nx = X * C - Y * S; Y = Y * C + X * S; X = nx; }
            }
            const auto *kl = h->knock (key, 0), *kr = h->knock (key, 1); for (int t = 0; t < h->knockLength; ++t) tape[(size_t) t] = tape[(size_t) t] * (1 - (float) std::exp (-t / (0.0006 * rate))) + 0.35f * (kl[t] + kr[t]);
            float top = 1e-6f; for (int t = 0; t < h->reelLength; ++t) top = std::max (top, std::abs (tape[(size_t) t]));
            auto* out = h->reels.data() + (size_t) (key - lowKey) * (size_t) h->reelLength; for (int t = 0; t < h->reelLength; ++t) out[t] = (std::int16_t) std::lround (tape[(size_t) t] / top * 32000);
            for (int q = 0; q < h->reelLength / reelStep; ++q) { float e = 0; for (int t = 0; t < reelStep; ++t) { const float v = (float) out[q * reelStep + t]; e += v * v; } h->reelLoud[(size_t) (key - lowKey) * (size_t) (h->reelLength / reelStep) + (size_t) q] = std::sqrt (e / reelStep) + 30; }
        }
        return h;
    }
};
}
