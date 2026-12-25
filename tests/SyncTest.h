// DAW Sync against a pretend DAW, and the file that is dragged out. The same checks in all our keyboards
#pragma once
#include "PluginEditor.h"

namespace synctest
{
struct Daw final : juce::AudioPlayHead
{
    double beat = 0, bpm = 90; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (beat); p.setIsPlaying (playing); return p; }
};

struct Open : juce::AudioProcessor { using juce::AudioProcessor::getXmlFromBinary; using juce::AudioProcessor::copyXmlToBinary; };

// Song: the keyboard's own. wants, at, go: its names for whether the song plays, where it is, and Play
template <class Processor, class Song, class Check, class Wants, class At, class Go>
void all (Check check, Wants wants, At at, Go go)
{
    constexpr int size = 480; Daw daw; Processor p; p.setPlayConfigDetails (0, 2, 48000, size); p.prepareToPlay (48000, size); p.setPlayHead (&daw); juce::AudioBuffer<float> y (2, size);
    auto run = [&] (int blocks, juce::MidiBuffer in = {}) { for (int b = 0; b < blocks; ++b) { y.clear(); p.processBlock (y, in); in.clear(); if (daw.playing) daw.beat += size * daw.bpm / 60 / 48000; } };
    auto down = [&] (int k) { return p.keys.isNoteOn (1, k); };
    Song s = Song::fresh (120, 4); for (int i = 0; i < 16; ++i) s.notes.push_back ({ (double) i, 0.5, 60 + i, 0.7f, 0, 1 }); p.setSong (s, true); run (5); check (! wants (p), "it waits for the DAW");
    check (std::abs (p.clock.tempo() - 90) < 1e-9, "the DAW's tempo is known"); daw.beat = 4; daw.playing = true; run (2); check (wants (p) && down (64) && ! down (60), "it starts with the DAW, at its place");
    int first = -1; for (int b = 0; b < 200 && first < 0; ++b) { run (1); if (down (65)) first = b; } check (std::abs (daw.beat - 5) < 0.04, "the next note is on the DAW's beat");
    double off = 0; for (int b = 0; b < 300; ++b) { daw.bpm = 90 + b * 0.2; run (1); off = juce::jmax (off, std::abs (at (p) - daw.beat)); } check (off < 0.002, "it stays with a tempo that changes, off by " + juce::String (off, 5)); daw.bpm = 90;
    daw.beat = 2; run (2); check (down (62) && std::abs (at (p) - daw.beat) < 0.002, "it goes round a loop"); int stuck = 0; for (int k = 63; k < 80; ++k) stuck += down (k); check (stuck == 0, "nothing hangs after a jump");
    daw.playing = false; run (2); check (! wants (p) && ! down (62), "it stops with the DAW"); daw.beat = 40; daw.playing = true; run (20); check (wants (p), "past its end it goes along quietly"); daw.beat = 0; run (2); check (down (60), "and is there again when the DAW comes back");
    go (p, false); run (30); check (! wants (p), "Stop stops only the song"); go (p, true); run (1); check (std::abs (at (p) - daw.beat) < 0.002, "Play joins in where the DAW is"); daw.playing = false; run (2);

    {   // a DAW whose place runs up to a block ahead, with a long block and a quick song: a held note is not cut
        constexpr int big = 4096; Processor h; h.setPlayConfigDetails (0, 2, 48000, big); h.prepareToPlay (48000, big); h.setPlayHead (&daw); juce::AudioBuffer<float> z (2, big); Song held = Song::fresh (120, 4); held.notes.push_back ({ 0, 30, 60, 0.7f, 0, 1 }); h.setSong (held, true);
        daw.bpm = 200; daw.playing = true; bool cut = false; for (int b = 0; b < 60; ++b) { daw.beat = (b + (b % 3 == 1 ? 0.9 : 0.0)) * big * daw.bpm / 60 / 48000; juce::MidiBuffer none; z.clear(); h.processBlock (z, none); cut |= b > 1 && ! h.keys.isNoteOn (1, 60); } check (! cut, "an uneven clock cuts no notes"); h.setPlayHead (nullptr); daw.bpm = 90; daw.playing = false; daw.beat = 0; run (2);
    }

    // recording along with the DAW: no count-in, and the notes land where they were played
    p.setSong (Song::fresh (120, 4), true); daw.beat = 8; daw.playing = true; run (10); p.record(); run (1); const double when = daw.beat; juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 72, 0.8f), 0); run (30, m); juce::MidiBuffer up; up.addEvent (juce::MidiMessage::noteOff (1, 72), 0); run (5, up);
    daw.playing = false; run (2); for (int i = 0; i < 300 && p.getSong().notes.empty(); ++i) juce::Thread::sleep (10); const auto took = p.getSong(); check (took.notes.size() == 1 && std::abs (took.notes[0].at - when) < 0.002 && std::abs (took.notes[0].length - 30 * 0.015) < 0.02, "a take lies where it was played"); check (std::abs (took.tempo() - 90) < 0.5, "and has the DAW's tempo"); check (! p.isRecording(), "the DAW's stop ends the take");

    p.setSong (s, true); p.clock.on = false; daw.beat = 4; daw.playing = true; run (10); check (! wants (p) && p.clock.tempo() <= 0, "with Sync off the DAW is left alone");
    juce::MemoryBlock state; p.getStateInformation (state); Processor q; q.setStateInformation (state.getData(), (int) state.getSize()); check (! q.clock.on, "Sync is in the session"); p.clock.on = true; p.getStateInformation (state); q.setStateInformation (state.getData(), (int) state.getSize()); check (q.clock.on.load(), "both ways");
    if (auto xml = Open::getXmlFromBinary (state.getData(), (int) state.getSize())) { xml->removeAttribute ("songSync"); Open::copyXmlToBinary (*xml, state); q.setStateInformation (state.getData(), (int) state.getSize()); check (! q.clock.on, "an older session keeps its own time"); }
    p.setPlayHead (nullptr);
}
}
