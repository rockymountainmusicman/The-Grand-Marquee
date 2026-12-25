#pragma once

#include "Sheet.h"

// Writes down what was played: finds the rhythm behind the not quite even playing, the key, the hands and the voices.
namespace score
{
struct Heard { double at = 0, length = 1; int key = 60; int hand = -1; };       // hand 0 is the right one, 1 the left, -1 not known
struct Signature { double at = 0; int top = 4, under = 4; };

class Transcriber
{
public:
    // bpm tells how close together in time two notes are. fifths is the key signature of the file, 99 when it has none
    static Sheet write (std::vector<Heard> heard, std::vector<Signature> signatures, double bpm, int fifths, const juce::String& title)
    {
        Transcriber t; t.sheet.title = title; t.sheet.braces = { { 0, 1 } }; t.fifths = findKey (heard, fifths); t.layBars (heard, std::move (signatures));
        if (! heard.empty()) { t.snap (heard, bpm); t.hands(); t.voices(); }
        t.writeDown(); finish (t.sheet); return std::move (t.sheet);
    }

    static Pitch spell (int key, int fifths)
    {   // the twelve notes round the key on the circle of fifths: C major gets C# Eb F# G# Bb
        const int from = fifths - 3; int fifth = from; while ((((fifth * 7) % 12) + 12) % 12 != key % 12) ++fifth;
        const int around = fifth + 1, name = ((around % 7) + 7) % 7, alter = (around - name) / 7; static constexpr int steps[] { 3, 0, 4, 1, 5, 2, 6 };
        Pitch p; p.step = steps[name]; p.alter = alter; p.octave = 0; p.octave = (key - p.key()) / 12; return p;
    }

    static int findKey (const std::vector<Heard>& heard, int given)
    {
        std::array<double, 12> much {}; double all = 0; for (const auto& n : heard) { const double w = juce::jlimit (0.1, 2.0, n.length); much[(size_t) (n.key % 12)] += w; all += w; }
        if (all <= 0) return given == 99 ? 0 : given;
        static constexpr double major[] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, minor[] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };     // how much each degree is used in a key (Krumhansl and Kessler)
        int best = 0; double bestFit = -9; std::map<int, double> fit;
        for (int f = -5; f <= 6; ++f) for (int kind = 0; kind < 2; ++kind)
        {
            const int root = (((f * 7) % 12) + 12 + (kind ? 9 : 0)) % 12; const double* p = kind ? minor : major; double x = 0, xx = 0, y = 0, yy = 0, xy = 0;
            for (int i = 0; i < 12; ++i) { const double a = much[(size_t) ((root + i) % 12)], b = p[i]; x += a; xx += a * a; y += b; yy += b * b; xy += a * b; }
            const double r = (xy - x * y / 12) / std::sqrt (juce::jmax (1.0e-9, (xx - x * x / 12) * (yy - y * y / 12))); if (fit.find (f) == fit.end() || r > fit[f]) fit[f] = r; if (r > bestFit) { bestFit = r; best = f; }
        }
        if (given == 99) return best;
        if (given == 0 && bestFit > fit[0] + 0.12) return best;                 // many programs write C major into every file, whatever the key is
        return juce::jlimit (-7, 7, given);
    }

private:
    static constexpr int quarter = 24;                                          // whole steps for everything from a 32nd note to a sextuplet
    struct Note { int at, end, key, hand; };
    struct Group { int at, end; std::vector<int> keys; };
    struct Bar { int at, length, beat; bool compound; };
    Sheet sheet; int fifths = 0; std::vector<Bar> bars; std::vector<Note> notes; std::vector<Group> lines[2][2];       // staff, then voice: the moving one and the held one

    void layBars (const std::vector<Heard>& heard, std::vector<Signature> signs)
    {
        double end = 0; for (const auto& n : heard) end = juce::jmax (end, n.at + juce::jmin (n.length, 0.25)); signs.insert (signs.begin(), { 0.0, 4, 4 }); std::stable_sort (signs.begin(), signs.end(), [] (const Signature& a, const Signature& b) { return a.at < b.at; });
        double at = 0; size_t i = 0; int top = 0, under = 0;
        while ((at < end - 0.07 || sheet.measures.empty()) && sheet.measures.size() < 5000)
        {
            while (i + 1 < signs.size() && signs[i + 1].at <= at + 0.001) ++i; const auto& s = signs[i];
            Measure m; m.start = at; m.top = s.top; m.under = s.under; m.length = 4.0 * s.top / s.under; m.fifths = fifths; m.showTime = s.top != top || s.under != under; m.showKey = sheet.measures.empty(); top = s.top; under = s.under;
            if (sheet.measures.empty()) m.clefs = { { 0, 0, { 'G', 2, 0 } }, { 0, 1, { 'F', 4, 0 } } };
            const bool three = s.under >= 8 && s.top % 3 == 0; bars.push_back ({ juce::roundToInt (at * quarter), juce::roundToInt (m.length * quarter), juce::jmax (3, juce::roundToInt (beatOf (m) * quarter)), three });
            sheet.order.push_back ({ at, (int) sheet.measures.size() }); at += m.length; sheet.measures.push_back (std::move (m));
        }
    }
    size_t barAt (int tick) const { size_t i = 0; auto it = std::upper_bound (bars.begin(), bars.end(), tick, [] (int t, const Bar& b) { return t < b.at; }); i = (size_t) (it - bars.begin()); return i > 0 ? i - 1 : 0; }

    // ---- the rhythm
    void snap (std::vector<Heard>& heard, double bpm)
    {
        std::stable_sort (heard.begin(), heard.end(), [] (const Heard& a, const Heard& b) { return a.at < b.at; });
        struct Strike { double at; size_t from, to; int tick; }; std::vector<Strike> strikes; const double close = juce::jlimit (0.03, 0.09, 0.08 * bpm / 60);     // keys struck together never land together
        for (size_t i = 0; i < heard.size();) { size_t to = i + 1; while (to < heard.size() && heard[to].at - heard[to - 1].at < close && heard[to].at - heard[i].at < close * 6) ++to; double sum = 0; const size_t some = juce::jmin (to - i, (size_t) 3); for (size_t k = i; k < i + some; ++k) sum += heard[k].at; strikes.push_back ({ sum / (double) some, i, to, 0 }); i = to; }

        size_t s = 0; std::map<int, int> gridOf;                                // beat: the grid that was found for it
        for (const auto& bar : bars) for (int b = bar.at; b < bar.at + bar.length; b += bar.beat)
        {
            const double from = (double) b / quarter, len = (double) juce::jmin (bar.beat, bar.at + bar.length - b) / quarter; const size_t first = s; const double early = 0.07; while (s < strikes.size() && strikes[s].at < from + len - early) ++s;
            struct Grid { int step, other; double price; }; static const Grid simple[] { { 24, 0, 0 }, { 12, 0, 0.0004 }, { 6, 0, 0.0009 }, { 8, 0, 0.0012 }, { 6, 8, 0.0030 }, { 4, 0, 0.0040 }, { 3, 0, 0.0040 } }, compound[] { { 12, 0, 0 }, { 6, 0, 0.0009 }, { 3, 0, 0.004 } };
            const Grid* list = bar.compound ? compound : simple; const int count = bar.compound ? 3 : 7; double best = 1.0e9; int chosen = 0;
            const auto place = [&] (const Grid& g, double at) { auto near = [&] (int step) { return (int) std::llround ((at - from) * quarter / step) * step; }; const int a = near (g.step); if (! g.other) return a; const int o = near (g.other); return std::abs (o - (at - from) * quarter) < std::abs (a - (at - from) * quarter) ? o : a; };
            for (int g = 0; g < count && s > first; ++g)
            {
                double cost = list[g].price; int last = -99; for (size_t i = first; i < s; ++i) { const int t = place (list[g], strikes[i].at); const double off = strikes[i].at - from - (double) t / quarter; cost += off * off / (double) (s - first); if (t == last) cost += 0.02; last = t; }
                if (cost < best) { best = cost; chosen = g; }
            }
            for (size_t i = first; i < s; ++i) strikes[i].tick = juce::jmax (0, b + place (list[chosen], strikes[i].at)); gridOf[b] = s > first ? list[chosen].step : 0;
        }
        for (; s < strikes.size(); ++s) strikes[s].tick = juce::roundToInt (strikes[s].at * quarter / 6) * 6;
        const int last = bars.back().at + bars.back().length;
        for (const auto& k : strikes) for (size_t i = k.from; i < k.to; ++i)
        {
            const auto& h = heard[i]; const double end = h.at + h.length; const auto& bar = bars[barAt ((int) (end * quarter))]; const int beat = bar.at + ((int) (end * quarter) - bar.at) / bar.beat * bar.beat; const auto found = gridOf.find (beat);
            const double lasts = end - k.at; int step = found != gridOf.end() && found->second > 0 ? found->second : 12; if (lasts > 1.75) step = juce::jmax (step, 24); else if (lasts > 0.9) step = juce::jmax (step, step % 8 == 0 ? 8 : 12); else step = juce::jmin (step, juce::jmax (3, (int) (lasts * quarter)));
            if (step < 3) step = 3; int to = beat + (int) std::llround ((end * quarter - beat) / step) * step; if (k.tick < last) notes.push_back ({ k.tick, juce::jlimit (k.tick + 3, juce::jmax (k.tick + 3, last), to), juce::jlimit (0, 127, h.key), h.hand });
        }
        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.at != b.at ? a.at < b.at : a.key < b.key; });
        std::vector<Note> once; for (const auto& n : notes) { if (! once.empty() && once.back().at == n.at && once.back().key == n.key) once.back().end = juce::jmax (once.back().end, n.end); else once.push_back (n); } notes = std::move (once);
    }

    // ---- which hand
    void hands()
    {
        double was = 59.5;
        for (size_t i = 0; i < notes.size();)
        {   // one beat at a time: the widest gap near the middle of the keyboard, not far from where it was
            const auto& bar = bars[barAt (notes[i].at)]; const int until = bar.at + ((notes[i].at - bar.at) / bar.beat + 1) * bar.beat; size_t to = i; std::set<int> keys; for (size_t k = i; k-- > 0 && notes[i].at - notes[k].at < 96;) if (notes[k].end > notes[i].at + 6) keys.insert (notes[k].key);
            while (to < notes.size() && notes[to].at < until) keys.insert (notes[to++].key);
            std::map<int, int> strikes; bool shorter = false; for (size_t k = i; k < to; ++k) if (notes[k].at == notes[i].at) strikes[notes[k].key] = notes[k].end - notes[k].at; for (const auto& a : strikes) for (const auto& b : strikes) shorter |= a.second * 2 <= b.second;
            const auto together = [&] (int a, int b) { const auto x = strikes.find (a), y = strikes.find (b); return shorter && x != strikes.end() && y != strikes.end() && x->second * 2 >= bar.beat * 3 && std::abs (x->second - y->second) * 10 <= x->second; };      // two long notes under moving ones: one hand holds them
            double split = was, best = -1.0e9; std::vector<int> all { 21 }; all.insert (all.end(), keys.begin(), keys.end()); all.push_back (108); std::sort (all.begin(), all.end());
            for (size_t k = 1; k < all.size(); ++k) { const double low = all[k - 1], high = all[k], mid = juce::jlimit (juce::jmin (low + 0.5, high - 0.5), juce::jmax (low + 0.5, high - 0.5), 59.5); const double wide = juce::jmax (0, k > 1 ? all[k - 1] - all[1] - 13 : 0) + juce::jmax (0, k + 1 < all.size() ? all[all.size() - 2] - all[k] - 13 : 0);     // a hand reaches a little over an octave
                const double worth = juce::jmin (high - low, 14.0) - 0.35 * std::abs (mid - 59.5) - 0.3 * std::abs (mid - was) - 1.5 * wide - (together (all[k - 1], all[k]) ? 8 : 0); if (high > low && worth > best) { best = worth; split = mid; } }
            for (; i < to; ++i) if (notes[i].hand < 0) notes[i].hand = notes[i].key > split ? 0 : 1; was = split;
        }
    }

    // ---- one moving voice per hand, and one for what is held under or over it
    void voices()
    {
        for (int hand = 0; hand < 2; ++hand)
        {
            std::vector<Group> strikes; for (const auto& n : notes) if (n.hand == hand) { if (strikes.empty() || strikes.back().at != n.at) strikes.push_back ({ n.at, n.end, {} }); strikes.back().keys.push_back (n.key); }
            std::vector<Note> mine; for (const auto& n : notes) if (n.hand == hand) mine.push_back (n);
            auto &moving = lines[hand][0], &held = lines[hand][1]; size_t n = 0; int movingEnds = 0; const auto far = [] (const Group& g, int key) { int d = 128; for (int k : g.keys) d = juce::jmin (d, std::abs (k - key)); return d; };
            for (size_t i = 0; i < strikes.size(); ++i)
            {
                const int at = strikes[i].at, next = i + 1 < strikes.size() ? strikes[i + 1].at : 1 << 30; Group plain { at, 0, {} }, stay { at, 0, {} };
                for (; n < mine.size() && mine[n].at == at; ++n)
                {
                    const auto& note = mine[n]; const int over = note.end - next; bool hold = over >= 6 && over > (note.end - at) * 0.3;
                    if (hold) { bool above = true, below = true; for (size_t k = n + 1; k < mine.size() && mine[k].at < note.end - 3; ++k) if (mine[k].at > at) { above &= mine[k].key < note.key; below &= mine[k].key > note.key; } hold = above || below; }
                    if (hold && ! held.empty() && held.back().end > at && ! moving.empty() && (note.end - at) * 5 <= (at - moving.back().at) * 7) hold = false;       // as long as the moving notes before it: one of them
                    if (hold && ! held.empty() && held.back().end > at) { auto& h = held.back(); if (h.end - at <= (h.end - h.at) * 0.35 && (moving.empty() || far (h, note.key) <= far (moving.back(), note.key))) h.end = at; else hold = false; }
                    if (! hold && movingEnds > at + 3 && ! held.empty() && std::abs (held.back().end - at) <= 4 && ! moving.empty() && far (held.back(), note.key) + 1 < far (moving.back(), note.key)) hold = true;       // the tune goes on over the other voice
                    auto& g = hold ? stay : plain; g.keys.push_back (note.key); g.end = juce::jmax (g.end, note.end);           // it is cut where the next one in its own voice begins (oneRhythm)
                }
                if (! plain.keys.empty()) { movingEnds = 0; for (size_t k = n; k-- > 0 && mine[k].at == at;) if (std::find (plain.keys.begin(), plain.keys.end(), mine[k].key) != plain.keys.end()) movingEnds = juce::jmax (movingEnds, mine[k].end); moving.push_back (std::move (plain)); } if (! stay.keys.empty()) held.push_back (std::move (stay));
            }
            for (int v = 0; v < 2; ++v)
            {
                auto& l = lines[hand][v]; oneRhythm (l);
                for (size_t i = 0; i < l.size(); ++i)
                {   // a short breath before the next note is touch, not a rest
                    auto& g = l[i]; const auto& lastBar = bars[barAt (juce::jmax (g.at, g.end - 1))]; const int next = i + 1 < l.size() ? l[i + 1].at : lastBar.at + lastBar.length; const int whole = next - g.at, gap = next - g.end; if (gap <= 0) { g.end = next; continue; }
                    const auto& bar = bars[barAt (g.at)]; const int barEnd = bar.at + bar.length, beatEnd = bar.at + ((g.at - bar.at) / bar.beat + 1) * bar.beat;
                    if (gap <= 4 || (whole <= quarter && (g.end - g.at) * 2 >= whole) || (g.end - g.at) * 4 >= whole * 3) g.end = next;
                    else if (g.end < beatEnd && next >= beatEnd && (g.end - g.at) * 2 >= beatEnd - g.at) g.end = beatEnd;
                    else if (g.end > barEnd && g.end - barEnd <= 6) g.end = barEnd;
                }
            }
        }
    }
    static bool threes (int inBeat) { return inBeat % 3 != 0; }
    void oneRhythm (std::vector<Group>& l)                                      // within a beat a voice goes in twos or in threes, not both
    {
        std::map<int, std::pair<int, int>> kinds; auto beatOfTick = [this] (int t) { const auto& b = bars[barAt (t)]; return b.compound ? -1 : b.at + (t - b.at) / b.beat * b.beat; };
        for (const auto& g : l) if (const int b = beatOfTick (g.at); b >= 0 && g.at != b) { if (threes (g.at - b)) ++kinds[b].first; else ++kinds[b].second; }
        auto fix = [&] (int t) { const int b = beatOfTick (t); if (b < 0 || t == b) return t; const auto f = kinds.find (b); if (f == kinds.end()) return b + juce::roundToInt ((t - b) / 6.0) * 6; const bool three = f->second.first > 0 && f->second.first >= f->second.second; const int in = t - b; return three == threes (in) ? t : b + (three ? juce::roundToInt (in / 8.0) * 8 : juce::roundToInt (in / 6.0) * 6); };
        for (auto& g : l) { g.at = fix (g.at); g.end = juce::jmax (g.at + 3, fix (g.end)); }
        std::vector<Group> once; for (auto& g : l) { if (! once.empty() && once.back().at >= g.at) { for (int k : g.keys) if (std::find (once.back().keys.begin(), once.back().keys.end(), k) == once.back().keys.end()) once.back().keys.push_back (k); once.back().end = juce::jmax (once.back().end, g.end); } else once.push_back (std::move (g)); } l = std::move (once);
        for (size_t i = 0; i + 1 < l.size(); ++i) l[i].end = juce::jmin (l[i].end, l[i + 1].at);
    }

    // ---- into measures, note values and ties
    struct Piece { int at, length, type, dots; bool three; };
    std::vector<Piece> cut (const Bar& bar, int at, int end, bool rest, const std::set<int>& threeBeats) const        // at and end from the start of the bar
    {
        std::vector<Piece> out; struct Value { int length, type, dots; }; static constexpr Value values[] { { 192, -1, 0 }, { 144, 0, 1 }, { 96, 0, 0 }, { 72, 1, 1 }, { 48, 1, 0 }, { 36, 2, 1 }, { 24, 2, 0 }, { 18, 3, 1 }, { 12, 3, 0 }, { 9, 4, 1 }, { 6, 4, 0 }, { 3, 5, 0 } };
        while (at < end)
        {
            const int beat = at / bar.beat * bar.beat, in = at - beat, left = end - at; const bool three = ! bar.compound && bar.beat == quarter && threeBeats.count (beat) > 0;
            if (three && (in > 0 || left < quarter || rest)) if (! (rest && in == 0 && left >= quarter))
            {
                const int room = juce::jmin (left, beat + quarter - at); const int n = room >= 16 && in % 8 == 0 ? 16 : room >= 8 && in % 8 == 0 ? 8 : room >= 4 ? 4 : 0;
                if (n > 0) { out.push_back ({ at, n, n == 16 ? 2 : n == 8 ? 3 : 4, 0, true }); at += n; continue; }
                at += juce::jmax (1, room); continue;                           // nothing that can be written
            }
            int most = left; if (left > quarter && ! bar.compound && bar.beat == quarter) if (const int tail = end / quarter * quarter; tail < end && tail > at && threeBeats.count (tail)) most = tail - at;     // the end of it lies in a triplet
            const Value* v = nullptr;
            for (const auto& c : values)
            {
                if (c.length > most) continue; bool ok;
                if (bar.compound) ok = in == 0 ? c.length % 36 == 0 || c.length == 24 || c.length <= 18 : c.length <= bar.beat - in && (c.length == 24 ? in % 12 == 0 : in % juce::jmin (12, c.length) == 0);
                else if (rest) ok = c.dots == 0 && (at % c.length == 0 || (c.length <= 24 && at % c.length == 0));
                else ok = c.length >= 48 ? at % 24 == 0 : c.length == 36 ? at % 12 == 0 : c.length == 24 ? at % 12 == 0 : c.length == 18 ? at % 24 == 0 || at % 24 == 6 : c.length == 12 ? at % 6 == 0 : c.length == 9 ? at % 12 == 0 || at % 12 == 3 : at % c.length == 0;
                if (ok) { v = &c; break; }
            }
            if (v == nullptr) { at += juce::jmin (left, 3 - at % 3); continue; }
            out.push_back ({ at, v->length, v->type, v->dots, false }); at += v->length;
        }
        return out;
    }
    void writeDown()
    {
        std::vector<bool> moves[2]; for (int staff = 0; staff < 2; ++staff) { moves[staff].assign (bars.size(), false); for (const auto& g : lines[staff][0]) for (size_t b = barAt (g.at); b < bars.size() && bars[b].at < g.end; ++b) moves[staff][b] = true; }
        for (int staff = 0; staff < 2; ++staff) for (int v = 0; v < 2; ++v)
        {   // the rests are the moving voice's. Where only the held one has notes, it is the voice
            const auto& l = lines[staff][v]; size_t from = 0;
            for (size_t b = 0; b < bars.size(); ++b)
            {
                const auto& bar = bars[b]; auto& m = sheet.measures[b]; const int barEnd = bar.at + bar.length; while (from < l.size() && l[from].end <= bar.at) ++from; std::set<int> threeBeats;
                if (! bar.compound && bar.beat == quarter) for (size_t i = from; i < l.size() && l[i].at < barEnd; ++i) for (int t : { l[i].at, l[i].end }) if (t > bar.at && t < barEnd && threes ((t - bar.at) % quarter)) threeBeats.insert ((t - bar.at) / quarter * quarter);
                auto put = [&] (int a, int z, const Group* g)
                {
                    const auto pieces = cut (bar, a - bar.at, z - bar.at, g == nullptr, threeBeats);
                    for (size_t i = 0; i < pieces.size(); ++i)
                    {
                        const auto& p = pieces[i]; Chord c; c.at = (double) p.at / quarter; c.length = (double) p.length / quarter; c.type = p.type; c.dots = p.dots; if (p.three) { c.in = 3; c.of = 2; } c.staff = staff; c.voice = staff * 2 + v; c.rest = g == nullptr;
                        if (g != nullptr) for (int k : g->keys) { Head h; h.pitch = spell (k, fifths); h.staff = staff; h.tieFrom = i > 0 || g->at < a; h.tieOn = i + 1 < pieces.size() || g->end > z; c.heads.push_back (h); }
                        m.chords.push_back (std::move (c));
                    }
                };
                int at = bar.at; bool any = false; const bool main = moves[staff][b] == (v == 0);
                for (size_t i = from; i < l.size() && l[i].at < barEnd; ++i)
                {
                    const int a = juce::jmax (bar.at, l[i].at), z = juce::jmin (barEnd, l[i].end); if (z <= a) continue; if (a > at && main) put (at, a, nullptr); put (a, z, &l[i]); at = z; any = true;
                }
                if (main && ! any && v == 1) { Chord c; c.length = m.length; c.type = 0; c.staff = staff; c.voice = staff * 2; c.rest = c.wholeBar = true; m.chords.push_back (c); } else if (main && at < barEnd) put (at, barEnd, nullptr);
            }
        }
    }
};
}
