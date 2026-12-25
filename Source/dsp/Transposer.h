#pragma once

#include <algorithm>
#include <array>

// Transpose, worked out in one place: which key you pressed, and which one is heard. A key that is held while the setting changes goes on
// sounding and ends at the pitch it started on, and when two held keys land on one note, that note ends with the last of them.
namespace marquee
{
class Transposer
{
public:
    Transposer() { clear(); }
    void clear() { for (auto& c : heard) c.fill (-1); holds.fill (0); }

    struct Press { int play = -1, end = -1; };                      // -1: nothing. end: a note to stop first (the same key pressed twice without letting go)
    Press press (int channel, int key, int by)
    {
        Press r; const int old = heard[at (channel)][(size_t) key]; if (old >= 0) r.end = drop (channel, key);
        const int note = key + by; if (note < 0 || note > 127) return r;
        if (r.end == note) r.end = -1;
        heard[at (channel)][(size_t) key] = (signed char) note; ++holds[(size_t) note]; r.play = note; return r;
    }
    int release (int channel, int key) { return heard[at (channel)][(size_t) key] < 0 ? -1 : drop (channel, key); }     // the note to stop, or -1 while another key still holds it
    int noteOf (int channel, int key) const { return heard[at (channel)][(size_t) key]; }

private:
    static size_t at (int channel) { return (size_t) std::clamp (channel - 1, 0, 15); }
    int drop (int channel, int key) { auto& h = heard[at (channel)][(size_t) key]; const int note = h; h = -1; return --holds[(size_t) note] > 0 ? -1 : note; }
    std::array<std::array<signed char, 128>, 16> heard; std::array<int, 128> holds;
};
}
