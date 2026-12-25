#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "score/SongScore.h"
#include "dsp/Roll.h"

// The song in the player piano: a MIDI file that was opened, or the built-in Moonlight Sonata. It keeps everything the file held, so a
// song that goes back to a DAW after an edit has its tracks, names, tempos and drums as before.
namespace marquee
{
struct Note { double at = 0, length = 1; int key = 60; float touch = 0.6f; int track = 0, channel = 1; double end() const { return at + length; } };

struct Song
{
    struct Extra { double at; int track; juce::MidiMessage message; };          // everything that is not a note to play
    juce::String name; std::vector<Note> notes; std::vector<Extra> extras; int tracks = 1;
    std::shared_ptr<const score::Written> written;                             // the score it was opened from, until a note is changed
    bool builtIn = false;                                                      // exactly as it comes with the plugin, so a session need not hold it
    bool demo = false;                                                         // still our Moonlight, perhaps at another tempo: recording starts a new song

    double end() const { double e = 0; for (const auto& n : notes) e = juce::jmax (e, n.end()); return e; }

    static Song moonlightSonata()
    {
        Song s; s.name = "Moonlight Sonata"; s.builtIn = s.demo = true; const auto roll = moonlight();
        for (size_t i = 0; i < roll.size(); ++i)
        {
            const auto& e = roll[i];
            if (e.key < 0) s.extras.push_back ({ juce::jmax (0.0, e.beat), 0, juce::MidiMessage::controllerEvent (1, 64, e.touch > 0 ? 127 : 0) });
            else if (e.touch > 0) for (size_t k = i + 1; k < roll.size(); ++k) if (roll[k].key == e.key && roll[k].touch <= 0) { s.notes.push_back ({ e.beat, roll[k].beat - e.beat, e.key, e.touch, 0, 1 }); break; }
        }
        auto tempo = [&] (double at) { s.extras.push_back ({ at, 0, juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / rollTempo (at))) }); };
        tempo (0); for (double at = 32.25; at <= 37; at += 0.25) tempo (at);
        return s;
    }

    std::shared_ptr<const score::Sheet> sheet() const
    {
        if (! demo) return score::sheetOf (*this);
        auto even = *this; for (auto& n : even.notes) if (n.at > 36.2) n.at = 36;      // the last chord is played late and rolled, but written on the beat
        auto s = std::make_shared<score::Sheet> (*score::sheetOf (even)); s->composer = "Ludwig van Beethoven"; return s;
    }

    static Song fresh (double bpm, int beatsInBar) { Song s; s.name = "New Song"; s.setTempo (bpm); s.setBar (beatsInBar); return s; }

    double tempo() const                                                        // the one it starts with
    {
        double bpm = 120, at = -1; for (const auto& e : extras) if (e.message.isTempoMetaEvent() && e.at < 0.001 && e.at >= at) { at = e.at; bpm = 60.0 / juce::jmax (0.01, e.message.getTempoSecondsPerQuarterNote()); }
        return bpm;
    }
    void setTempo (double bpm)                                                  // tempo changes further on keep their proportion
    {
        const double by = bpm / tempo(); bool first = false;
        for (auto& e : extras) if (e.message.isTempoMetaEvent()) { first |= e.at < 0.001; e.message = juce::MidiMessage::tempoMetaEvent (juce::jlimit (100000, 16000000, juce::roundToInt (e.message.getTempoSecondsPerQuarterNote() * 1.0e6 / by))); }
        if (! first) extras.insert (extras.begin(), { 0.0, 0, juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / bpm)) });
        builtIn = false;
    }
    void setBar (int quarters) { extras.erase (std::remove_if (extras.begin(), extras.end(), [] (const Extra& e) { return e.message.isTimeSignatureMetaEvent(); }), extras.end()); extras.push_back ({ 0.0, 0, juce::MidiMessage::timeSignatureMetaEvent (quarters, 4) }); builtIn = false; written = nullptr; }
    double barLength (double at) const { const auto b = bars (at + 64); size_t i = 0; while (i + 2 < b.size() && b[i + 1] <= at + 0.001) ++i; return i + 1 < b.size() ? b[i + 1] - b[i] : 4.0; }

    // an empty answer means it worked
    static juce::String read (juce::InputStream& in, const juce::String& name, Song& out, bool mayBeEmpty = false)
    {
        juce::MidiFile file; if (! file.readFrom (in, true) || file.getNumTracks() == 0) return "This is not a MIDI file I can read.";
        const int format = file.getTimeFormat(); const bool clock = format < 0; if (format == 0) return "This MIDI file has no timing in it.";
        if (clock) file.convertTimestampTicksToSeconds();                       // film timing: there are no beats, so a second is two of them
        const double scale = clock ? 2.0 : 1.0 / format;

        Song s; s.name = name; s.tracks = file.getNumTracks(); bool onlyDrums = true;
        for (int t = 0; t < s.tracks; ++t) for (const auto* e : *file.getTrack (t)) onlyDrums &= ! (e->message.isNoteOn() && e->message.getChannel() != 10);
        for (int t = 0; t < s.tracks; ++t)
        {
            const auto& track = *file.getTrack (t); const double last = track.getEndTime();
            for (const auto* e : track)
            {
                const auto& m = e->message; const double at = m.getTimeStamp() * scale;
                if (m.isEndOfTrackMetaEvent() || (clock && m.isTempoMetaEvent())) continue;
                const bool isNote = m.isNoteOnOrOff(), drums = isNote && m.getChannel() == 10 && ! onlyDrums;
                if (! isNote || drums) s.extras.push_back ({ at, t, m });       // drums stay in the file but a piano does not play them
                else if (m.isNoteOn()) s.notes.push_back ({ at, juce::jmax (0.01, (e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() : last) * scale - at), m.getNoteNumber(), m.getFloatVelocity(), t, m.getChannel() });
            }
        }
        if (s.notes.empty() && ! mayBeEmpty) return "There are no notes in this MIDI file.";
        out = std::move (s); return {};
    }

    bool write (juce::OutputStream& out) const
    {
        static constexpr int ticks = 960; struct Item { juce::int64 at; int order; juce::MidiMessage message; };
        juce::MidiFile file; file.setTicksPerQuarterNote (ticks); auto tick = [] (double beat) { return (juce::int64) std::llround (juce::jmax (0.0, beat) * ticks); };
        for (int t = 0; t < tracks; ++t)
        {
            std::vector<Item> items;
            for (const auto& e : extras) if (e.track == t) items.push_back ({ tick (e.at), 1, e.message });
            for (const auto& n : notes) if (n.track == t)
            {
                const auto from = tick (n.at);
                items.push_back ({ from, 2, juce::MidiMessage::noteOn (n.channel, n.key, n.touch) }); items.push_back ({ juce::jmax (from + 1, tick (n.end())), 0, juce::MidiMessage::noteOff (n.channel, n.key) });
            }
            std::stable_sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { return a.at != b.at ? a.at < b.at : a.order < b.order; });
            juce::MidiMessageSequence track; for (auto& i : items) { i.message.setTimeStamp ((double) i.at); track.addEvent (i.message); }
            file.addTrack (track);
        }
        return file.writeTo (out, tracks > 1 ? 1 : 0);
    }

    juce::String toText() const { juce::MemoryOutputStream m; return write (m) ? m.getMemoryBlock().toBase64Encoding() : juce::String(); }
    static bool fromText (const juce::String& text, const juce::String& name, Song& out) { juce::MemoryBlock b; if (! b.fromBase64Encoding (text)) return false; juce::MemoryInputStream in (b, false); return read (in, name, out, true).isEmpty(); }

    bool sameNotes (const Song& o) const { return notes.size() == o.notes.size() && std::equal (notes.begin(), notes.end(), o.notes.begin(), [] (const Note& a, const Note& b) { return a.key == b.key && juce::exactlyEqual (a.at, b.at) && juce::exactlyEqual (a.length, b.length); }); }

    std::vector<double> bars (double until) const                               // where the bar lines are
    {
        std::vector<std::pair<double, double>> signs { { 0.0, 4.0 } };
        for (const auto& e : extras) if (e.message.isTimeSignatureMetaEvent()) { int top = 4, under = 4; e.message.getTimeSignatureInfo (top, under); if (top > 0 && under > 0) signs.push_back ({ e.at, 4.0 * top / under }); }
        std::stable_sort (signs.begin(), signs.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        std::vector<double> lines; double at = 0; size_t i = 0;
        while (at <= until && lines.size() < 20000) { while (i + 1 < signs.size() && signs[i + 1].first <= at + 0.001) ++i; lines.push_back (at); at += signs[i].second; }
        return lines;
    }
};

// The same song made ready for the audio thread
struct Performance
{
    struct Event { double beat; int order; juce::MidiMessage message; }; struct Tempo { double beat, bpm; };
    std::vector<Event> events; std::vector<Tempo> tempos { { -1.0e9, 120.0 } }; double end = 0; bool empty = false, demo = false;

    explicit Performance (const Song& song)
    {
        using M = juce::MidiMessage;
        auto notes = song.notes; std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.key != b.key ? a.key < b.key : a.at < b.at; });
        std::vector<Note> clean;                                                // one string per key: a note ends where the next one on its key begins
        for (const auto& n : notes)
        {
            if (! clean.empty() && clean.back().key == n.key && n.at < clean.back().end())
            {
                auto& l = clean.back(); if (n.at - l.at < 0.02) { l.length = juce::jmax (l.end(), n.end()) - l.at; l.touch = juce::jmax (l.touch, n.touch); continue; }
                l.length = juce::jmax (0.005, n.at - l.at - 0.005);
            }
            clean.push_back (n);
        }
        int channel = 0; bool several = false; for (const auto& n : notes) { several |= channel != 0 && channel != n.channel; channel = n.channel; }
        for (const auto& n : clean) { events.push_back ({ n.at, 2, M::noteOn (1, n.key, juce::jmax (0.01f, n.touch)) }); events.push_back ({ n.end(), 0, M::noteOff (1, n.key) }); }
        for (const auto& e : song.extras)
        {
            auto m = e.message; if (m.isTempoMetaEvent()) { tempos.push_back ({ e.at, juce::jlimit (10.0, 600.0, 60.0 / juce::jmax (0.01, m.getTempoSecondsPerQuarterNote())) }); continue; }
            const bool pedal = m.isControllerOfType (64), bend = ! several && m.getChannel() == channel && (m.isPitchWheel() || m.isControllerOfType (1));
            if (pedal || bend) { m.setChannel (1); events.push_back ({ e.at, 1, m }); }
        }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.beat != b.beat ? a.beat < b.beat : a.order < b.order; });
        std::stable_sort (tempos.begin(), tempos.end(), [] (const Tempo& a, const Tempo& b) { return a.beat < b.beat; });
        for (size_t i = 1; i < tempos.size() && tempos[i].beat < 0.001; ++i) tempos[0].bpm = tempos[i].bpm;       // the count-in goes at the first tempo
        end = song.end() + 0.5; empty = song.notes.empty(); demo = song.demo;
    }
};
}
