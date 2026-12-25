// Checks of the score reader, the same in every instrument: reading, writing down, and engraving. Used by PluginTest.
#pragma once
#include "score/ScoreView.h"
#include "score/SongScore.h"

namespace scoretest
{
inline const char* xml()
{   // a pickup, a repeat with two endings, two staves, a chord, a tie over the bar, a triplet, a clarinet's transposition is left out
    return R"(<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 3.1 Partwise//EN" "http://www.musicxml.org/dtds/partwise.dtd">
<score-partwise><work><work-title>Test Rag</work-title></work><identification><creator type="composer">Nobody</creator></identification><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list><part id="P1">
<measure number="0" implicit="yes"><attributes><divisions>6</divisions><key><fifths>2</fifths></key><time><beats>3</beats><beat-type>4</beat-type></time><staves>2</staves><clef number="1"><sign>G</sign><line>2</line></clef><clef number="2"><sign>F</sign><line>4</line></clef></attributes><direction placement="above"><direction-type><words>Lively</words></direction-type><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>90</per-minute></metronome></direction-type></direction><note><pitch><step>A</step><octave>4</octave></pitch><duration>6</duration><voice>1</voice><type>quarter</type><staff>1</staff></note></measure>
<measure number="1"><barline location="left"><repeat direction="forward"/></barline><note><pitch><step>F</step><alter>1</alter><octave>4</octave></pitch><duration>12</duration><voice>1</voice><type>half</type><staff>1</staff></note><note><chord/><pitch><step>D</step><octave>5</octave></pitch><duration>12</duration><voice>1</voice><type>half</type><staff>1</staff></note>
<note><pitch><step>E</step><octave>5</octave></pitch><duration>2</duration><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><staff>1</staff></note><note><pitch><step>F</step><alter>0</alter><octave>5</octave></pitch><duration>2</duration><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><staff>1</staff></note><note><pitch><step>G</step><octave>5</octave></pitch><duration>2</duration><tie type="start"/><voice>1</voice><type>eighth</type><time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><staff>1</staff></note>
<backup><duration>18</duration></backup><note><pitch><step>D</step><octave>3</octave></pitch><duration>18</duration><voice>5</voice><type>half</type><dot/><staff>2</staff></note></measure>
<measure number="2"><barline location="left"><ending number="1" type="start"/></barline><note><pitch><step>G</step><octave>5</octave></pitch><duration>18</duration><tie type="stop"/><voice>1</voice><type>half</type><dot/><staff>1</staff></note><backup><duration>18</duration></backup><note><rest measure="yes"/><duration>18</duration><voice>5</voice><staff>2</staff></note><barline location="right"><ending number="1" type="stop"/><repeat direction="backward"/></barline></measure>
<measure number="3"><barline location="left"><ending number="2" type="start"/></barline><note><pitch><step>D</step><octave>5</octave></pitch><duration>18</duration><voice>1</voice><type>half</type><dot/><staff>1</staff></note><backup><duration>18</duration></backup><note><pitch><step>D</step><octave>2</octave></pitch><duration>18</duration><voice>5</voice><type>half</type><dot/><staff>2</staff></note><barline location="right"><ending number="2" type="stop"/></barline></measure></part></score-partwise>)";
}

template <typename Song, typename Check> void all (Check&& check)
{
    using namespace score; const juce::String text (xml()); auto near = [] (double a, double b) { return std::abs (a - b) < 0.02; };
    {   // a score file
        Song s; juce::MemoryInputStream in (text.toRawUTF8(), text.getNumBytesAsUTF8(), false); check (readScore (in, "x", s).isEmpty(), "a score opens"); if (s.written == nullptr) return; const auto& sheet = s.written->sheet;
        check (sheet.title == "Test Rag" && sheet.composer == "Nobody" && sheet.staves == 2 && sheet.measures.size() == 4 && s.name == "Test Rag" && near (s.tempo(), 90), "its names and tempo"); std::vector<int> order; for (const auto& v : sheet.order) order.push_back (v.measure); check (order == std::vector<int> { 0, 1, 2, 1, 3 }, "the repeat is played out"); check (near (sheet.measures[0].length, 1) && near (sheet.end(), 13), "the pickup is short");
        int g = 0, d = 0; double held = 0; for (const auto& n : s.notes) { if (n.key == 79) { ++g; held = juce::jmax (held, n.length); } d += n.key == 50; } check (g == 2 && near (held, 3.32) && d == 2, "a tie is one note"); const auto& c = sheet.measures[1].chords; int accidentals = 0; for (const auto& x : c) for (const auto& h : x.heads) accidentals += h.accidental; check (accidentals == 1, "only the F natural has an accidental");
        Song again = s; again.written = nullptr; unpack (packed (s), again); check (again.written != nullptr && again.written->sheet.order.size() == 5 && again.sheet()->title == "Test Rag", "a score goes with the session");
        juce::MemoryBlock z; { juce::ZipFile::Builder b; b.addEntry (new juce::MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), false), 9, "score.xml", {}); juce::MemoryOutputStream o (z, false); b.writeToStream (o, nullptr); } juce::MemoryInputStream packedFile (z, false); Song m; check (readScore (packedFile, "x", m).isEmpty() && m.notes.size() == s.notes.size(), "a packed score opens");
        for (const char* junk : { "", "PK\3\4 nothing", "<a/>", "<score-partwise/>", "<score-partwise><part><measure/></part></score-partwise>", "MThd" }) { juce::MemoryInputStream bad (junk, std::strlen (junk), false); Song x; check (readScore (bad, "x", x).isNotEmpty(), juce::String ("junk is refused: ") + junk); }
        for (int cutAt = 100; cutAt < text.length(); cutAt += 97) { const auto part = text.substring (0, cutAt); juce::MemoryInputStream bad (part.toRawUTF8(), part.getNumBytesAsUTF8(), false); Song x; readScore (bad, "x", x); }
        for (float w : { 20.0f, 60.0f, 150.0f }) { const auto e = engrave (sheet, w); int next = 0; for (const auto& y : e.systems) { check (y.first == next && y.right <= juce::jmax (40.0f, w) + 0.1f && y.height > 0, "every measure is on the page, inside its edges"); next = y.last + 1; } check (next == 4, "all measures"); }
    }
    {   // written down from uneven playing: a scale in eighths over whole notes, in E flat, then triplets
        std::vector<Heard> h; juce::Random r (7); auto loose = [&] (double by) { return by * (r.nextDouble() * 2 - 1); }; const int scale[] { 63, 65, 67, 68, 70, 72, 74, 75 }; int id = 0; juce::ignoreUnused (id);
        for (int bar = 0; bar < 4; ++bar) { for (int i = 0; i < 8; ++i) h.push_back ({ juce::jmax (0.0, bar * 4 + i * 0.5 + loose (0.05)), 0.42, scale[bar % 2 ? 7 - i : i] }); h.push_back ({ juce::jmax (0.0, bar * 4 + loose (0.04)), 3.8, 39 }); h.push_back ({ juce::jmax (0.0, bar * 4 + loose (0.04)), 3.8, 46 }); }
        for (int i = 0; i < 12; ++i) h.push_back ({ 16 + i / 3.0 + loose (0.03), 0.3, 67 + i % 3 });
        const auto s = Transcriber::write (h, {}, 100, 0, "x"); check (s.measures.size() == 5 && s.measures[0].fifths == -3, "the key is found, even when the file says C"); int right = 0, tripled = 0, rests = 0, whole = 0; for (size_t b = 0; b < s.measures.size(); ++b) for (const auto& c : s.measures[b].chords) { rests += c.rest && ! c.wholeBar; if (b < 4 && c.staff == 0 && ! c.rest) right += c.type == 3 && c.in == 1 && c.heads.size() == 1 && c.heads[0].pitch.key() == scale[b % 2 ? 7 - juce::roundToInt (c.at * 2) : juce::roundToInt (c.at * 2)]; if (b == 4 && ! c.rest) tripled += c.in == 3 && c.type == 3; whole += b < 4 && c.staff == 1 && c.type == 0 && c.heads.size() == 2; }
        check (right == 32, "even eighths: " + juce::String (right)); check (tripled == 12, "triplets: " + juce::String (tripled)); check (whole == 4 && rests == 0, "whole notes under them, and no stray rests"); check (Transcriber::spell (61, 2).step == 0 && Transcriber::spell (61, -4).step == 1 && Transcriber::spell (59, -7).step == 0 && Transcriber::spell (59, -7).key() == 59 && Transcriber::spell (60, 7).key() == 60, "C sharp or D flat, by the key");
        for (int k = 0; k < 128; ++k) for (int f = -7; f <= 7; ++f) if (Transcriber::spell (k, f).key() != k) check (false, "spelling " + juce::String (k));
    }
    {   // anything at all must come out whole: every bar full, and quick enough
        juce::Random r (11); double slowest = 0;
        for (int round = 0; round < 60; ++round)
        {
            std::vector<Heard> h; const int n = r.nextInt (round == 0 ? 1 : 300); for (int i = 0; i < n; ++i) h.push_back ({ r.nextDouble() * 40, 0.01 + r.nextDouble() * (r.nextInt (4) ? 1 : 9), r.nextInt (128) }); static const int tops[] { 4, 3, 6, 5, 7, 12, 2, 1 }, unders[] { 4, 4, 8, 4, 8, 8, 2, 16 }; const int q = r.nextInt (8);
            const auto t = juce::Time::getMillisecondCounterHiRes(); const auto s = Transcriber::write (h, { { 0, tops[q], unders[q] }, { 12, 3, 4 } }, 40 + r.nextInt (200), r.nextInt (3) ? 99 : r.nextInt (15) - 7, "x"); const auto e = engrave (s, 120); slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - t); int last = -1; for (const auto& y : e.systems) last = y.last; check (last + 1 == (int) s.measures.size(), "all of it is drawn");
            for (const auto& m : s.measures) { std::map<int, double> filled; for (const auto& c : m.chords) { check (c.at >= -1e-9 && c.at + c.length <= m.length + 1e-6, "a note stays in its bar"); check (c.rest || ! c.heads.empty(), "a chord has notes"); filled[c.voice] += c.length; } double most = 0; for (const auto& f : filled) most = juce::jmax (most, f.second); check (filled.size() >= 2 && most <= m.length + 1e-6, "no bar is too full"); }
        }
        std::printf ("  a random page is written and engraved in at most %.0f ms\n", slowest);
    }
}
}
