#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <map>
#include <set>

// A piece of written music: measures with chords on staves. It comes out of a score file (MusicXml.h) or is written down from the notes of a
// MIDI file or a recording (Transcriber.h), and ScoreView draws it. Nothing in this folder knows which instrument it is in.
namespace score
{
struct Pitch
{
    int step = 0, alter = 0, octave = 4;                                        // step 0 is C, 6 is B
    int line() const { return octave * 7 + step; }                              // counts lines and spaces, whatever the clef
    int key() const { static constexpr int white[] { 0, 2, 4, 5, 7, 9, 11 }; return (octave + 1) * 12 + white[step] + alter; }
};

struct Head
{
    Pitch pitch; int staff = 0; bool tieOn = false, tieFrom = false, courtesy = false, cross = false;
    int ottava = 0;                                                             // written this many octaves higher than it sounds
    bool accidental = false;                                                    // worked out by finish()
    juce::String finger;
    int line() const { return pitch.line() + ottava * 7; }
};

struct Chord
{
    double at = 0, length = 1;                                                  // in quarter notes from the start of the measure
    int type = 2, dots = 0, in = 1, of = 1;                                     // type 0 is a whole note, 1 a half, 2 a quarter... in a tuplet, `in` notes take the time of `of`
    int staff = 0, voice = 0, stem = 0, beam = -1, tuplet = -1;                 // stem 1 is up, -1 down, 0 for us to choose
    bool rest = false, grace = false, wholeBar = false, staccato = false, accent = false, tenuto = false, marcato = false, fermata = false, trill = false, mordent = false, turn = false, showTuplet = true, roll = false;
    std::vector<Head> heads; std::vector<int> slurOn, slurOff; juce::String lyric;
    float loud = 0;                                                             // how hard it is played. 0: as the dynamics say
};

struct Mark
{
    enum Kind { words, tempo, dynamic, harmony, hairpin, hairpinEnd, pedal, pedalEnd, octave, octaveEnd, segno, coda };
    Kind kind = words; double at = 0; int staff = 0; juce::String text; double value = 0; bool above = true;
};

struct Clef { char sign = 'G'; int line = 2, octave = 0; int bottom() const { return (sign == 'F' ? 3 * 7 + 3 : sign == 'C' ? 4 * 7 : 4 * 7 + 4) + octave * 7 - 2 * (line - 1); } };     // bottom: what the lowest line stands for
struct ClefAt { double at = 0; int staff = 0; Clef clef; };

struct Measure
{
    double start = 0, length = 4; int top = 4, under = 4, fifths = 0; bool showTime = false, showKey = false;
    std::vector<ClefAt> clefs; std::vector<Chord> chords; std::vector<Mark> marks;
    bool repeatStart = false, repeatEnd = false, doubleBar = false, endingStop = false; juce::String ending; int times = 2;
    juce::String jump;                                                          // what happens after it: capo, segno, fine or tocoda
};

struct Visit { double beat = 0; int measure = 0; };                             // repeats are played out, so a measure can come by more than once

struct Sheet
{
    juce::String title, composer; int staves = 2; std::vector<int> sounding; std::vector<std::pair<int, int>> braces;    // sounding: how far a staff sounds from what is written, for a clarinet and the like
    std::vector<Measure> measures; std::vector<Visit> order;

    double end() const { return order.empty() ? 0 : order.back().beat + measures[(size_t) order.back().measure].length; }
    size_t visitAt (double beat) const { size_t i = 0, n = order.size(); while (n > 0) { const size_t half = n / 2; if (order[i + half].beat <= beat + 1.0e-6) { i += half + 1; n -= half + 1; } else n = half; } return i > 0 ? i - 1 : 0; }
};

inline int keyAlter (int fifths, int step)                                      // what the key signature does to a step
{
    static constexpr int place[] { 1, 3, 5, 0, 2, 4, 6 };                       // C comes second in F C G D A E B
    return fifths > 0 && place[step] < fifths ? 1 : fifths < 0 && 6 - place[step] < -fifths ? -1 : 0;
}

inline double beatOf (const Measure& m) { return m.under >= 8 && m.top % 3 == 0 ? 12.0 / m.under : m.under >= 8 ? 1.0 : 4.0 / m.under; }

// Works out what is left to the engraver: accidentals, beams, and which notes share a tuplet
inline void finish (Sheet& sheet)
{
    int nextGroup = 1000000; std::map<int, std::pair<int, juce::String>> habit;   // per voice: how often the same tuplet came in a row
    for (auto& m : sheet.measures)
    {
        std::stable_sort (m.chords.begin(), m.chords.end(), [] (const Chord& a, const Chord& b) { return a.at < b.at - 1.0e-6; });
        std::map<std::pair<int, int>, int> now;                                 // staff and line: the accidental in force
        for (auto& c : m.chords)
        {
            std::stable_sort (c.heads.begin(), c.heads.end(), [] (const Head& a, const Head& b) { return a.line() < b.line(); });
            for (auto& h : c.heads)
            {
                const auto place = std::make_pair (h.staff, h.line()); const auto found = now.find (place); const int was = found != now.end() ? found->second : keyAlter (m.fifths, h.pitch.step);
                h.accidental = ! h.cross && ((was != h.pitch.alter && ! h.tieFrom) || h.courtesy); if (! h.tieFrom || found != now.end()) now[place] = h.pitch.alter;
            }
        }
        std::map<int, std::vector<Chord*>> voices; for (auto& c : m.chords) if (! c.grace) voices[c.voice].push_back (&c);
        const double beat = beatOf (m);
        for (auto& [voice, line] : voices)
        {
            bool given = false; for (auto* c : line) given |= c->beam >= 0;
            if (! given)
                for (size_t i = 0; i < line.size();)
                {
                    const auto fits = [&] (size_t k) { return k < line.size() && ! line[k]->rest && line[k]->type >= 3; }; size_t to = i + 1;
                    if (fits (i)) while (fits (to) && (int) (line[to]->at / beat + 1.0e-6) == (int) (line[i]->at / beat + 1.0e-6) && std::abs (line[to - 1]->at + line[to - 1]->length - line[to]->at) < 0.01) ++to;
                    if (to > i + 1) { for (size_t k = i; k < to; ++k) line[k]->beam = nextGroup; ++nextGroup; } i = to;
                }
            std::vector<Chord*> group; double sum = 0, unit = 99;
            for (auto* c : line)
            {
                if (c->in == c->of) { group.clear(); sum = 0; unit = 99; habit[voice] = {}; continue; }
                group.push_back (c); sum += c->length; unit = juce::jmin (unit, 4.0 / (1 << juce::jmax (0, c->type)));
                if (sum < c->of * unit - 0.01) continue;
                juce::String shape; for (auto* x : group) shape << x->type << "." << x->in << " "; auto& h = habit[voice]; h = { h.second == shape ? h.first + 1 : 1, shape };
                for (auto* x : group) { x->tuplet = nextGroup; x->showTuplet = h.first <= 4; } ++nextGroup; group.clear(); sum = 0; unit = 99;      // a pattern that goes on is numbered only at first, as printed music does
            }
        }
    }
}
}
