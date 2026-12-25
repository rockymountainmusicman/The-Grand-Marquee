#pragma once

#include "Strings.h"

// The Grand Marquee's engine. A key you press sets the strings of a House ringing, partial by partial, and the pedals and dampers do to them
// what they do on a piano. Dazzle then cuts short lights (grains) out of the ringing notes and throws them to other moments, pitches, places
// and times, freely or in step with the song.
namespace marquee
{
enum Pattern { twinkle, chaseUp, chaseDown, bouncingBall, searchlight, numPatterns };
enum Harmony { unison, octaves, fifths, majorChord, minorChord, pentatonic, heldKeys, numHarmonies };
enum Timing { freeTime, quarter, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtySecond, numTimings };

struct Settings
{
    float blend = 0;                                                // 0 the first piano, 1 the second
    float dazzle = 0, lights = 14, sizeMs = 140, scatter = 0.4f, wander = 6, spread = 0.7f, linger = 0.6f, snap = 0;
    int pattern = twinkle, harmony = octaves, timing = freeTime;
    float hammer = 0, touch = 0.5f, knock = 1, strings = 0.5f, age = 0.05f, release = 1;          // hammer -1 soft felt to 1 hard; release: how slowly the dampers work, 1 as usual
    float bright = 0, width = 1, room = 0.15f, level = 1;
    double bpm = 120, beat = 0; bool playing = false;
};

struct Light { std::uint8_t key; std::uint8_t which; std::int8_t pan; std::uint8_t strength; };   // for the picture: a light just went on

class Show
{
public:
    static constexpr int numVoices = 48, numLights = 160, chunk = 16;

    void prepare (double rate)
    {
        fs = rate; for (auto& v : voices) v.on = false; for (auto& k : lit) k.on = false;
        for (size_t i = 0; i < windowSize + 2; ++i) window[i] = (float) (0.5 - 0.5 * std::cos (2 * pi * (double) i / windowSize));
        const int size[8] { 1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797 };
        for (size_t i = 0; i < 8; ++i) { hall[i].assign ((size_t) (size[i] * 1.35 * fs / 48000) + 1, 0.0f); hallAt[i] = 0; damp[i] = 0; }
        for (size_t i = 0; i < 12; ++i) { auto& c = comb[i]; c.line.assign ((size_t) (fs / keyHz (33 + (double) i) + 0.5), 0.0f); c.at = 0; c.low = 0; }
        lift = 0; tilt = {}; dc = {}; volume = -1; song = 0; pedal = 0; sostenuto = soft = false;
    }
    void panic() { for (auto& v : voices) v.on = false; for (auto& k : lit) k.on = false; pedal = 0; sostenuto = soft = false; for (auto& c : comb) std::fill (c.line.begin(), c.line.end(), 0.0f); for (auto& h : hall) std::fill (h.begin(), h.end(), 0.0f); }

    // The houses. The audio thread takes a new one only when nothing that sounds still reads the one before last, so a swap never clicks.
    bool offer (int slot, std::shared_ptr<const House>& r)          // audio thread. On success r holds the old one, to be freed elsewhere
    {
        auto& s = slots[(size_t) slot];
        if (s.before != nullptr) { for (auto& k : lit) if (k.on && k.house == s.before.get()) return false; for (auto& v : voices) if (v.on) for (auto* q : v.house) if (q == s.before.get()) return false; }
        std::swap (s.before, r); std::swap (s.before, s.now); return true;
    }
    int  pianoIn (int slot) const { const auto& r = slots[(size_t) slot].now; return r == nullptr ? -1 : r->piano; }
    int  sounding() const { int n = 0; for (auto& v : voices) n += v.on; return n; }

    // ---- keys and pedals ----
    void noteOn (int key, float velocity, const Settings& p)
    {
        if (slots[0].now == nullptr || slots[1].now == nullptr || key < 0 || key > 127) return;
        const int bottom = std::min (p.blend < 0.999f ? pianos()[(size_t) pianoIn (0)].bottom : 200, p.blend > 0.001f ? pianos()[(size_t) pianoIn (1)].bottom : 200); if (key < bottom || key > highKey) return;
        for (auto& v : voices) if (v.on && v.key == key) { v.held = v.sost = false; v.again = true; }            // the hammer stops what still rings on these strings
        Voice* pick = nullptr; for (auto& v : voices) if (! v.on) { pick = &v; break; }
        if (pick == nullptr) for (auto& v : voices) if (pick == nullptr || v.tone < pick->tone) pick = &v;
        auto& v = *pick; v.on = v.held = true; v.sost = v.again = false; v.key = key; v.at = 0; v.count = 0; v.step = 0; v.tick = -1; v.wait = 0; v.bounce = 0.42f; v.after = 1; v.rise = 0; v.dampedBy = 0; v.tone = v.level = 0; heldNow[(size_t) key] = true;
        // Touch: to the left every key answers alike, to the right only a hard blow is loud
        const float hit = std::pow (std::clamp (velocity, 0.01f, 1.0f), 0.35f + 1.3f * p.touch) * (soft ? 0.72f : 1.0f), spectral = std::clamp (hit + 0.4f * p.hammer - (soft ? 0.12f : 0.0f), 0.0f, 1.3f);
        const float mix[2] { std::cos (p.blend * 1.5707963f), std::sin (p.blend * 1.5707963f) };
        std::array<Pole, maxPoles * 2> all; int n = 0; float energy = 0;
        for (int s = 0; s < 2; ++s)
        {
            const auto& h = *slots[s].now; v.house[s] = &h; v.share[s] = mix[s]; v.knock[s] = 0; if (mix[s] < 0.01f || key < pianos()[(size_t) h.piano].bottom) continue;
            const auto& k = h.keys[(size_t) (key - lowKey)]; const float out = 0.42f * std::pow (hit / 0.66f, 1.35f) * mix[s] * gainOf (pianos()[(size_t) h.piano].trimDb); const int first = n; float whole = 0, was = 0;
            for (int i = 0; i < k.count; ++i)
            {
                auto o = k.pole[(size_t) i]; const float lean = o.hz > 700 ? 7.0f * p.hammer * std::min (3.0f, std::log2 (o.hz / 700)) * 0.35f : 0.0f, g = gainOf (h.touchDb (k, o.partial, spectral) + lean); was += o.lx * o.lx + o.ly * o.ly + o.rx * o.rx + o.ry * o.ry;
                o.lx *= g; o.ly *= g; o.rx *= g; o.ry *= g; whole += o.lx * o.lx + o.ly * o.ly + o.rx * o.rx + o.ry * o.ry;
                // Age pulls the strings of a note apart, and the notes from each other
                o.hz *= std::pow (2.0f, (o.cents * 6.0f * p.age * p.age + 9.0f * p.age * p.age * quirk (key * 131 + i % 3, 7) + 7.0f * p.age * p.age * quirk (key, 8)) / 1200.0f); all[(size_t) n++] = o;
            }
            const float even = out * std::sqrt (was / (whole + 1e-12f)); for (int i = first; i < n; ++i) { auto& o = all[(size_t) i]; o.lx *= even; o.ly *= even; o.rx *= even; o.ry *= even; energy += 0.25f * (o.lx * o.lx + o.ly * o.ly + o.rx * o.rx + o.ry * o.ry); }
            v.knock[s] = out * p.knock * std::pow (std::max (0.05f, hit) / 0.66f, 0.25f) * gainOf (5.0f * p.hammer);
        }
        v.tone = v.level = std::sqrt (energy);
        for (int i = 0; i < n; ++i)
        {
            const auto& o = all[(size_t) i]; if (o.lx * o.lx + o.ly * o.ly + o.rx * o.rx + o.ry * o.ry < energy * 1e-9f) continue;
            const auto c = (size_t) v.count++; const float w = (float) (2 * pi * o.hz / fs), r = std::exp (-o.decay / (float) fs);
            v.x[c] = 1; v.y[c] = 0; v.c[c] = std::cos (w) * r; v.s[c] = std::sin (w) * r; v.lx[c] = o.lx; v.ly[c] = o.ly; v.rx[c] = o.rx; v.ry[c] = o.ry; v.hz[c] = o.hz;
        }
        while (v.count & 3) { const auto c = (size_t) v.count++; v.x[c] = v.y[c] = v.c[c] = v.s[c] = v.lx[c] = v.ly[c] = v.rx[c] = v.ry[c] = 0; v.hz[c] = 100; }
        v.tidy = 0;
    }
    void noteOff (int key) { if (key < 0 || key > 127) return; heldNow[(size_t) key] = false; for (auto& v : voices) if (v.on && v.key == key) v.held = false; }
    void setPedal (float down) { pedal = std::clamp (down, 0.0f, 1.0f); }                  // halfway down is a half pedal
    void setSostenuto (bool down) { if (down && ! sostenuto) for (auto& v : voices) v.sost = v.on && v.held; if (! down) for (auto& v : voices) v.sost = false; sostenuto = down; }
    void setSoft (bool down) { soft = down; }

    // ---- sound. Adds nothing: writes left and right ----
    template <typename OnLight> void render (float* left, float* right, int n, const Settings& p, OnLight&& onLight)
    {
        for (int at = 0; at < n; at += chunk)
        {
            const int m = std::min (chunk, n - at); std::array<float, chunk> l {}, r {};
            const double beatNow = p.playing ? p.beat + at / fs * p.bpm / 60 : song; if (! p.playing) song += m / fs * p.bpm / 60; else song = beatNow;
            for (auto& v : voices) if (v.on) runVoice (v, l.data(), r.data(), m, p, beatNow, onLight);
            for (auto& k : lit) if (k.on) runLight (k, l.data(), r.data(), m);
            finish (l.data(), r.data(), m, p);
            std::copy_n (l.data(), m, left + at); std::copy_n (r.data(), m, right + at);
        }
    }

private:
    struct Voice
    {
        bool on = false, held = false, sost = false, again = false; int key = 0, count = 0; const House* house[2] {}; float share[2] {}, knock[2] {};
        alignas (16) std::array<float, maxPoles * 2 + 4> x, y, c, s, lx, ly, rx, ry, hz;
        int at = 0, tidy = 0; float rise = 0, gain = 0, dampedBy = 0, level = 0, tone = 0, after = 1, wait = 0, bounce = 0; int step = 0; long long tick = -1;
    };
    struct Lit { bool on = false; const House* house = nullptr; const std::int16_t* reel = nullptr; double pos = 0; float inc = 1; int delay = 0, at = 0, len = 1; float l = 0, r = 0, snap = 0; };
    struct Slot { std::shared_ptr<const House> now, before; };
    struct Comb { std::vector<float> line; int at = 0; float low = 0; };
    static constexpr size_t windowSize = 1024;
    float random() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffffu) / 16777216.0f; }

    // The dampers: felt that stops the high partials first, and has more trouble with the long bass strings. The top keys have none.
    void setDampers (Voice& v, float amount)
    {
        const float change = amount - v.dampedBy; if (std::abs (change) < 0.01f) return;
        v.dampedBy = amount;
        for (size_t i = 0; i < (size_t) v.count; ++i) { const float g = std::exp (-change * (1 + v.hz[i] / 1500) / (float) fs); v.c[i] *= g; v.s[i] *= g; }
    }

    template <typename OnLight> void runVoice (Voice& v, float* l, float* r, int m, const Settings& p, double beatNow, OnLight&& onLight)
    {
        const float dt = (float) (m / fs), steady = std::cos (p.dazzle * 1.5707963f); const bool down = v.held || v.sost;
        const float felt = v.key > 89 ? 0.0f : 18.0f * (0.55f + 1.1f * (float) (v.key - 21) / 68) / std::max (0.05f, p.release), open = std::clamp ((pedal - 0.25f) / 0.45f, 0.0f, 1.0f);
        const float shut = 1 - open; setDampers (v, v.again ? 60.0f : down ? 0.0f : felt * shut * shut * shut);
        if (! down && v.key <= 89 && open < 0.5f) v.after *= std::exp (-dt * 3.5f / std::max (0.02f, p.linger)); else if (! down && v.key > 89) v.after *= std::exp (-dt * 1.0f / std::max (0.02f, p.linger));
        if (v.again) v.after *= std::exp (-dt / 0.02f);

        const float loud0 = v.gain, loud1 = steady; v.gain = v.at == 0 ? steady : loud1; const float slope = v.at == 0 ? 0 : (loud1 - loud0) / (float) m, start = v.at == 0 ? steady : loud0;
        F4 sumL[chunk], sumR[chunk]; for (int n = 0; n < m; ++n) sumL[n] = sumR[n] = F4::of (0);
        for (size_t i = 0; i < (size_t) v.count; i += 4)
        {
            F4 x = F4::load (&v.x[i]), y = F4::load (&v.y[i]); const F4 c = F4::load (&v.c[i]), s = F4::load (&v.s[i]), lx = F4::load (&v.lx[i]), ly = F4::load (&v.ly[i]), rx = F4::load (&v.rx[i]), ry = F4::load (&v.ry[i]);
            for (int n = 0; n < m; ++n) { sumL[n] = sumL[n] + (lx * x - ly * y); sumR[n] = sumR[n] + (rx * x - ry * y); const F4 nx = x * c - y * s; y = y * c + x * s; x = nx; }
            x.store (&v.x[i]); y.store (&v.y[i]);
        }
        const float up = (float) (1 - std::exp (-1 / (0.0006 * fs)));
        for (int n = 0; n < m; ++n) { v.rise += (1 - v.rise) * up; const float g = v.rise * (start + slope * (float) (n + 1)); l[n] += g * sumL[n].sum(); r[n] += g * sumR[n].sum(); }
        for (int s = 0; s < 2; ++s) if (v.knock[s] > 0) { const int left = v.house[s]->knockLength - v.at, some = std::min (m, left); if (some <= 0) { v.knock[s] = 0; continue; } const float g = v.knock[s] * steady; const auto *a = v.house[s]->knock (v.key, 0) + v.at, *b = v.house[s]->knock (v.key, 1) + v.at; for (int n = 0; n < some; ++n) { l[n] += g * a[n]; r[n] += g * b[n]; } }
        v.at += m;

        if ((v.tidy += m) >= 512)
        {   // partials that have died are taken out, which is what keeps a long pedal cheap
            v.tidy = 0; float e = 0; int keep = 0;
            for (int i = 0; i < v.count; i += 4)
            {
                float group = 0; for (int j = i; j < i + 4; ++j) { const auto q = (size_t) j; group += 0.25f * (v.x[q] * v.x[q] + v.y[q] * v.y[q]) * (v.lx[q] * v.lx[q] + v.ly[q] * v.ly[q] + v.rx[q] * v.rx[q] + v.ry[q] * v.ry[q]); }
                e += group; if (group < 1e-12f) continue;
                if (keep != i) for (int j = 0; j < 4; ++j) { const auto a = (size_t) (keep + j), b = (size_t) (i + j); v.x[a] = v.x[b]; v.y[a] = v.y[b]; v.c[a] = v.c[b]; v.s[a] = v.s[b]; v.lx[a] = v.lx[b]; v.ly[a] = v.ly[b]; v.rx[a] = v.rx[b]; v.ry[a] = v.ry[b]; v.hz[a] = v.hz[b]; }
                keep += 4;
            }
            v.count = keep; v.level = std::sqrt (e);
        }
        v.tone = v.dampedBy > 0.5f ? std::max (v.level, v.tone * std::exp (-dt * 0.8f)) : v.level;              // the lights go on after the dampers fall: Linger decides how long

        // the lights
        const bool dazzling = p.dazzle > 0.001f && v.after > 0.003f && ! v.again;
        if (dazzling)
        {
            if (p.timing != freeTime && p.pattern != bouncingBall)
            {
                static constexpr double perBeat[numTimings] { 1, 1, 2, 3, 4, 6, 8 };
                const auto tick = (long long) std::floor (beatNow * perBeat[p.timing] + 1e-6);
                if (tick != v.tick) { if (v.tick >= 0 || v.at < 0.05 * fs) light (v, p, onLight); v.tick = tick; }
            }
            else if ((v.wait -= dt) <= 0)
            {
                light (v, p, onLight);
                if (p.pattern == bouncingBall) { v.bounce *= 0.80f; if (v.bounce < 0.022f) v.bounce = 0.42f; v.wait = v.bounce * 14.0f / std::max (1.0f, p.lights); }
                else { const float even = 1.0f / std::max (0.5f, p.lights); v.wait += even * (1 + p.scatter * (-std::log (std::max (0.02f, random())) - 1)); }
            }
        }
        if ((v.count == 0 || v.level < 3e-6f) && v.at > (int) (0.3 * fs) && (! dazzling || v.tone < 2e-5f)) v.on = false;
    }

    template <typename OnLight> void light (Voice& v, const Settings& p, OnLight&& onLight)
    {
        Lit* k = nullptr; for (auto& q : lit) if (! q.on) { k = &q; break; }
        if (k == nullptr) return;                                              // every bulb is lit
        static constexpr int notes[numHarmonies][7] { { 0 }, { 0, 12, -12, 24 }, { 0, 7, 12, 19, 24 }, { 0, 4, 7, 12, 16, 19, 24 }, { 0, 3, 7, 12, 15, 19, 24 }, { 0, 2, 4, 7, 9, 12, 14 }, { 0 } };
        static constexpr int upward[4] { -12, 0, 12, 24 }, many[numHarmonies] { 1, 4, 5, 7, 7, 7, 1 };
        const int s = random() < p.blend ? 1 : 0, places = many[p.harmony], step = v.step++; int key = v.key;
        auto place = [&] (int of) { return p.pattern == chaseUp ? step % of : p.pattern == chaseDown ? of - 1 - step % of : p.pattern == searchlight ? std::abs ((step + of - 1) % std::max (1, 2 * of - 2) - (of - 1)) : (int) (random() * (float) of) % of; };
        if (p.harmony == heldKeys)
        {
            int held[16], n = 0; for (int q = 0; q < 128 && n < 16; ++q) if (heldNow[(size_t) q]) held[n++] = q;
            if (n > 0) { const int at = place (n * 2); key = held[at % n] + 12 * (at / n); }
        }
        else if (p.harmony == octaves && p.pattern != twinkle) key += upward[place (4)];
        else key += notes[p.harmony][p.pattern == twinkle && random() < 0.4f ? 0 : place (places)];             // free twinkling keeps coming back to the key itself
        while (key > highKey) key -= 12;
        while (key < 21) key += 12;

        const auto* h = v.house[s]; const float together = std::max (1.0f, (p.timing == freeTime ? p.lights : 6.0f) * p.sizeMs * 0.001f);
        k->len = std::max (64, (int) (p.sizeMs * 0.001 * fs * (1 + 0.4 * p.scatter * (random() - 0.5)))); k->inc = std::pow (2.0f, p.wander * 0.01f * (random() * 2 - 1) / 12);
        const int last = h->reelLength - 4 - (int) ((float) k->len * k->inc); const auto moment = std::clamp ((int) ((float) v.at * (1 - 0.9f * p.scatter * random()) * (v.at > last ? random() : 1.0f)), (int) (0.0005 * fs) + 1, std::max (100, last));
        k->on = true; k->house = h; k->reel = h->reel (key); k->pos = moment; k->at = 0;
        k->delay = p.timing == freeTime ? 0 : (int) (p.scatter * p.scatter * random() * 0.06 * fs); k->snap = p.snap;
        const float pan = p.spread * (p.pattern == searchlight ? (float) std::sin (step * pi / 6) : random() * 2 - 1);
        const float env = v.tone * 0.9f + 0.1f * std::min (v.tone, 0.05f), g = 2.0f * env * v.after * std::sin (p.dazzle * 1.5707963f) / std::sqrt (together) * (1 - 0.35f * p.scatter * random()) * (1 - 0.38f * p.snap) / std::max (h->reelLevel (key, moment), std::max (h->reelLevel (key, moment + k->len / 4), h->reelLevel (key, moment + k->len / 2)));
        k->l = g * std::cos ((pan + 1) * 0.7853982f) * 1.41421356f; k->r = g * std::sin ((pan + 1) * 0.7853982f) * 1.41421356f;
        onLight (Light { (std::uint8_t) key, (std::uint8_t) s, (std::int8_t) (pan * 100), (std::uint8_t) std::min (255.0f, 60 + 1500 * env) });
    }

    void runLight (Lit& k, float* l, float* r, int m)
    {
        for (int n = 0; n < m; ++n)
        {
            if (k.delay > 0) { --k.delay; continue; }
            if (k.at >= k.len) { k.on = false; return; }
            // smooth in and out; Snap moves the top of the hill towards the front, so the light comes on with a click
            const float x = (float) k.at / (float) k.len, peak = 0.5f - 0.48f * k.snap, h = x < peak ? 0.5f * x / peak : 0.5f + 0.5f * (x - peak) / (1 - peak);
            float w = window[(size_t) (h * (float) windowSize)]; if (h > 0.5f && k.snap > 0) w *= 1 - k.snap * 0.6f * (h * 2 - 1);
            const int i = (int) k.pos; const auto a = (float) (k.pos - i), y0 = (float) k.reel[i - 1], y1 = (float) k.reel[i], y2 = (float) k.reel[i + 1], y3 = (float) k.reel[i + 2];
            const float y = w * (y1 + 0.5f * a * (y2 - y0 + a * (2 * y0 - 5 * y1 + 4 * y2 - y3 + a * (3 * (y1 - y2) + y3 - y0))));
            l[n] += y * k.l; r[n] += y * k.r; k.pos += k.inc; ++k.at;
        }
    }

    // ---- the other strings, the room, the ceiling ----
    void finish (float* l, float* r, int m, const Settings& p)
    {
        if (volume < 0) { volume = p.level; shine = p.bright; wet = p.room; wide = p.width; }
        const float ease = (float) (1 - std::exp (-m / (0.02 * fs))); volume += (p.level - volume) * ease; shine += (p.bright - shine) * ease; wet += (p.room - wet) * ease; wide += (p.width - wide) * ease;
        lift += ((pedal > 0.4f ? 1.0f : 0.0f) - lift) * (float) (1 - std::exp (-m / (0.05 * fs)));
        const float high = std::pow (10.0f, shine / 20.0f) - 1, corner = (float) (1 - std::exp (-2 * pi * 1800 / fs)), rt = std::pow (10.0f, -3.0f * 0.065f / 1.9f), soft4 = (float) (1 - std::exp (-2 * pi * 4200 / fs));
        const float into = 0.05f * p.strings * lift, felt = (float) (1 - std::exp (-2 * pi * 3200 / fs)); float keep[12]; for (size_t i = 0; i < 12; ++i) keep[i] = (float) std::exp (-6.9 / (keyHz (33 + (double) i) * (0.12 + 4.5 * lift)));
        const bool sing = p.strings > 0.001f;
        for (int n = 0; n < m; ++n)
        {
            float y[2] { l[n], r[n] };
            if (sing)
            {   // with the pedal down every string is free to answer. Twelve long ones carry the overtones of all the others
                const float in = (y[0] + y[1]) * into; float a = 0, b = 0;
                for (size_t i = 0; i < 12; ++i) { auto& c = comb[i]; const float o = c.line[(size_t) c.at]; c.low += (o - c.low) * felt; c.line[(size_t) c.at] = in + c.low * keep[i]; if (++c.at >= (int) c.line.size()) c.at = 0; if (i % 2) a += o; else b += o; }
                y[0] += a + 0.3f * b; y[1] += b + 0.3f * a;
            }
            for (size_t q = 0; q < 2; ++q) { tilt[q] += (y[q] - tilt[q]) * corner; y[q] += high * (y[q] - tilt[q]); }
            const float mid = 0.5f * (y[0] + y[1]), side = 0.5f * (y[0] - y[1]) * wide; y[0] = mid + side; y[1] = mid - side;

            // the picture house: eight echoes that feed each other
            float o[8], total = 0; for (size_t i = 0; i < 8; ++i) { o[i] = hall[i][(size_t) hallAt[i]]; damp[i] += (o[i] - damp[i]) * soft4; o[i] = damp[i] * rt; total += o[i]; }
            total *= 0.25f;
            for (size_t i = 0; i < 8; ++i) { hall[i][(size_t) hallAt[i]] = (i % 2 ? y[1] : y[0]) * 0.35f + o[i] - total; if (++hallAt[i] >= (int) hall[i].size()) hallAt[i] = 0; }
            y[0] += wet * (o[0] - o[2] + o[4] - o[6]); y[1] += wet * (o[1] - o[3] + o[5] - o[7]);
            for (int c = 0; c < 2; ++c)
            {   // no standing voltage, and a ceiling that only the loudest moments touch
                const auto q = (size_t) c; dc[q] += (y[c] - dc[q]) * (float) (2 * pi * 8 / fs); float z = (y[c] - dc[q]) * volume;
                const float a = std::abs (z); if (a > 0.7f) z = std::copysign (0.7f + 0.29f * std::tanh ((a - 0.7f) / 0.29f), z);
                (c ? r : l)[n] = z;
            }
        }
    }

    double fs = 48000; std::array<float, windowSize + 2> window {};
    std::array<Voice, numVoices> voices; std::array<Lit, numLights> lit; std::array<Slot, 2> slots; std::array<bool, 128> heldNow {};
    std::uint32_t seed = 0x2545F491u; float pedal = 0, lift = 0; bool sostenuto = false, soft = false; double song = 0;
    std::array<Comb, 12> comb; std::array<std::vector<float>, 8> hall; std::array<int, 8> hallAt {}; std::array<float, 8> damp {};
    std::array<float, 2> tilt {}, dc {}; float volume = -1, shine = 0, wet = 0, wide = 1;
};
}
