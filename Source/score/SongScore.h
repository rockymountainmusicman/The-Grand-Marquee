#pragma once

#include "MusicXml.h"
#include "Transcriber.h"

// Between the sheet music and a plugin's own Song (Song.h), which is the same in every instrument but lives in a namespace of its own
namespace score
{
// the sheet music of a song: the score it came from, or what its notes look like written down
template <typename Song> std::shared_ptr<const Sheet> sheetOf (const Song& song)
{
    if (song.written != nullptr) return { song.written, &song.written->sheet };
    std::vector<Heard> heard; std::map<int, std::pair<double, int>> tracks; for (const auto& n : song.notes) { auto& t = tracks[n.track]; t.first += n.key; ++t.second; }
    int right = -1, left = -1;                                      // two tracks, one clearly over the other: the hands of a pianist
    if (tracks.size() == 2) { const auto a = tracks.begin(), b = std::next (a); const double x = a->second.first / a->second.second, y = b->second.first / b->second.second; if (std::abs (x - y) > 5 && juce::jmin (x, y) < 62 && juce::jmax (x, y) > 56) { right = x > y ? a->first : b->first; left = x > y ? b->first : a->first; } }
    for (const auto& n : song.notes) heard.push_back ({ n.at, n.length, n.key, right < 0 ? -1 : n.track == right ? 0 : n.track == left ? 1 : -1 });
    std::vector<Signature> signs; int fifths = 99; double keyAt = 1.0e9;
    for (const auto& e : song.extras) { int top = 4, under = 4; if (e.message.isTimeSignatureMetaEvent()) { e.message.getTimeSignatureInfo (top, under); if (top > 0 && top < 64 && under > 0 && under <= 32) signs.push_back ({ e.at, top, under }); } if (e.message.isKeySignatureMetaEvent() && e.at < keyAt) { keyAt = e.at; fifths = e.message.getKeySignatureNumberOfSharpsOrFlats(); } }
    auto sheet = std::make_shared<Sheet> (Transcriber::write (std::move (heard), std::move (signs), song.tempo(), fifths, song.name)); if (! sheet->measures.empty()) { Mark m; m.kind = Mark::tempo; m.value = song.tempo(); sheet->measures.front().marks.push_back (m); } return sheet;
}

// a score file as a song. An empty answer means it worked
template <typename Song> juce::String readScore (juce::InputStream& in, const juce::String& name, Song& out)
{
    juce::MemoryBlock file; in.readIntoMemoryBlock (file); auto w = std::make_shared<Written>(); if (const auto wrong = MusicXml::read (file, name, *w); wrong.isNotEmpty()) return wrong;
    const auto midi = MusicXml::toMidi (w->sheet); juce::MemoryInputStream m (midi, false); if (const auto wrong = Song::read (m, w->sheet.title, out); wrong.isNotEmpty()) return "There are no notes in this score."; out.written = std::move (w); return {};
}
template <typename Song> juce::String packed (const Song& s) { return s.written != nullptr ? s.written->packed.toBase64Encoding() : juce::String(); }
template <typename Song> void unpack (const juce::String& text, Song& s) { juce::MemoryBlock b; auto w = std::make_shared<Written>(); if (text.isNotEmpty() && b.fromBase64Encoding (text) && MusicXml::unpack (b, s.name, *w)) s.written = std::move (w); }
}
