#pragma once

#include "Sheet.h"

// Opens the scores that MuseScore, Sibelius, Finale and Dorico write as MusicXML (.musicxml, .xml, or packed as .mxl), and makes a MIDI file of
// them to play: one track for each staff, with repeats played out.
namespace score
{
struct Written { Sheet sheet; juce::MemoryBlock packed; };                      // packed: the file itself, squeezed, to go with the session

class MusicXml
{
public:
    static bool isScore (const juce::String& path) { return juce::File (path).hasFileExtension ("musicxml;mxl;xml"); }

    // an empty answer means it worked
    static juce::String read (const juce::MemoryBlock& file, const juce::String& name, Written& out)
    {
        juce::MemoryBlock text = file;
        if (file.getSize() > 4 && std::memcmp (file.getData(), "PK\3\4", 4) == 0) if (! unzip (file, text)) return "This score file is damaged, or it has no music in it.";
        if (text.getSize() > most) return "This score is too big for me.";
        juce::XmlDocument doc (juce::String::createStringFromData (text.getData(), (int) text.getSize())); auto xml = doc.getDocumentElement(); if (xml == nullptr) return "This is not a score file I can read.";
        if (xml->hasTagName ("score-timewise")) return "This score is stored measure by measure, which I can't read yet. Open it in MuseScore and save it again as MusicXML.";
        if (! xml->hasTagName ("score-partwise")) return "This is not a MusicXML score.";
        MusicXml r; r.readScore (*xml, name); if (r.sheet.measures.empty()) return "There is no music in this score.";
        r.wholeSlurs(); r.playOrder(); finish (r.sheet); out.sheet = std::move (r.sheet); out.packed.reset(); { juce::MemoryOutputStream m (out.packed, false); juce::GZIPCompressorOutputStream z (m, 9); z.write (text.getData(), text.getSize()); } return {};
    }
    static bool unpack (const juce::MemoryBlock& packed, const juce::String& name, Written& out)
    {
        juce::MemoryInputStream in (packed, false); juce::GZIPDecompressorInputStream z (in); juce::MemoryBlock text; z.readIntoMemoryBlock (text, (juce::pointer_sized_int) most); return text.getSize() > 0 && read (text, name, out).isEmpty();
    }

    static juce::MemoryBlock toMidi (const Sheet& sheet)
    {
        using M = juce::MidiMessage; static constexpr double ticks = 960; juce::MidiFile file; file.setTicksPerQuarterNote (960); juce::MidiMessageSequence lead; std::vector<juce::MidiMessageSequence> tracks ((size_t) sheet.staves);
        auto put = [] (juce::MidiMessageSequence& t, M m, double beat) { m.setTimeStamp (std::round (juce::jmax (0.0, beat) * ticks)); t.addEvent (m); };
        put (lead, M::textMetaEvent (3, sheet.title), 0); int top = 0, under = 0, fifths = 99; bool tempo = false; struct Sound { double at, end; int key; float touch; }; std::vector<std::vector<Sound>> sounds ((size_t) sheet.staves); std::map<std::pair<int, int>, std::pair<int, size_t>> open; std::vector<float> loud ((size_t) sheet.staves, 0.62f);
        std::vector<int> blockOf ((size_t) sheet.staves); for (int s = 0; s < sheet.staves; ++s) { blockOf[(size_t) s] = s; for (const auto& b : sheet.braces) if (s >= b.first && s <= b.second) blockOf[(size_t) s] = b.first; }
        for (const auto& v : sheet.order)
        {
            const auto& m = sheet.measures[(size_t) v.measure]; int log = 0; while ((1 << log) < m.under) ++log; if (m.top != top || m.under != under) { put (lead, M::timeSignatureMetaEvent (m.top, m.under), v.beat); top = m.top; under = m.under; } if (m.fifths != fifths) { put (lead, M::keySignatureMetaEvent (m.fifths, false), v.beat); fifths = m.fifths; }
            std::vector<const Mark*> levels;
            for (const auto& k : m.marks)
            {
                if (k.kind == Mark::tempo && k.value > 0) { put (lead, M::tempoMetaEvent (juce::roundToInt (60000000.0 / juce::jlimit (10.0, 600.0, k.value))), v.beat + k.at); tempo = true; }
                if (k.kind == Mark::pedal) put (tracks[(size_t) blockOf[(size_t) k.staff]], M::controllerEvent (1, 64, 127), v.beat + k.at + 0.02); if (k.kind == Mark::pedalEnd) put (tracks[(size_t) blockOf[(size_t) k.staff]], M::controllerEvent (1, 64, 0), v.beat + k.at - 0.01); if (k.kind == Mark::dynamic) levels.push_back (&k);
            }
            std::stable_sort (levels.begin(), levels.end(), [] (auto* a, auto* b) { return a->at < b->at; }); size_t next = 0;
            for (const auto& c : m.chords)
            {
                for (; next < levels.size() && levels[next]->at <= c.at + 0.001; ++next) for (int s = 0; s < sheet.staves; ++s) if (blockOf[(size_t) s] == blockOf[(size_t) levels[next]->staff]) loud[(size_t) s] = level (levels[next]->text, loud[(size_t) s]);
                if (c.rest) continue; const double at = v.beat + c.at; int roll = 0;
                for (const auto& h : c.heads)
                {
                    const int key = juce::jlimit (0, 127, h.pitch.key() + transposed (sheet, h.staff)); auto& line = sounds[(size_t) h.staff]; const auto id = std::make_pair (blockOf[(size_t) h.staff], key); const auto was = open.find (id); const double end = at + c.length;
                    if (h.tieFrom && was != open.end()) { auto& s = sounds[(size_t) was->second.first][was->second.second]; if (std::abs (s.end - at) < 0.05) { s.end = end; if (! h.tieOn) open.erase (was); continue; } }
                    float touch = c.loud > 0 ? c.loud : loud[(size_t) h.staff]; touch = juce::jlimit (0.08f, 1.0f, touch + (c.accent || c.marcato ? 0.12f : 0.0f)); if (c.grace) line.push_back ({ juce::jmax (0.0, at - 0.11), at, key, touch * 0.85f }); else line.push_back ({ at + (c.roll ? 0.04 * roll++ : 0), c.staccato ? at + c.length * 0.5 : end, key, touch });
                    if (h.tieOn) open[id] = { h.staff, line.size() - 1 };
                }
            }
        }
        if (! tempo) put (lead, M::tempoMetaEvent (600000), 0); file.addTrack (lead);
        for (size_t s = 0; s < tracks.size(); ++s) { for (const auto& n : sounds[s]) { put (tracks[s], M::noteOn (1, n.key, n.touch), n.at); put (tracks[s], M::noteOff (1, n.key), juce::jmax (n.at + 0.03, n.end - 0.01)); } file.addTrack (tracks[s]); }
        juce::MemoryOutputStream o; file.writeTo (o); return o.getMemoryBlock();
    }

private:
    static constexpr size_t most = 48 * 1024 * 1024; Sheet sheet; int nextId = 1;
    static int transposed (const Sheet& s, int staff) { return staff < (int) s.sounding.size() ? s.sounding[(size_t) staff] : 0; }
    static float level (const juce::String& t, float was) { static const std::map<juce::String, float> all { { "ppp", 0.2f }, { "pp", 0.3f }, { "p", 0.42f }, { "mp", 0.53f }, { "mf", 0.64f }, { "f", 0.76f }, { "ff", 0.88f }, { "fff", 0.97f }, { "fp", 0.42f } }; const auto f = all.find (t); return f != all.end() ? f->second : was; }

    static bool unzip (const juce::MemoryBlock& file, juce::MemoryBlock& text)
    {
        juce::MemoryInputStream in (file, false); juce::ZipFile zip (in); juce::String path; auto get = [&] (int i, juce::MemoryBlock& to) { std::unique_ptr<juce::InputStream> s (zip.createStreamForEntry (i)); to.reset(); if (s != nullptr) s->readIntoMemoryBlock (to, (juce::pointer_sized_int) most + 1); return to.getSize() > 0; };
        if (const int i = zip.getIndexOfFileName ("META-INF/container.xml"); i >= 0) if (juce::MemoryBlock b; get (i, b)) if (const auto x = juce::parseXML (b.toString())) if (auto* roots = x->getChildByName ("rootfiles")) if (auto* root = roots->getChildByName ("rootfile")) path = root->getStringAttribute ("full-path");
        int at = path.isNotEmpty() ? zip.getIndexOfFileName (path) : -1; for (int i = 0; at < 0 && i < zip.getNumEntries(); ++i) { const auto n = zip.getEntry (i)->filename; if (! n.startsWith ("META-INF") && (n.endsWithIgnoreCase (".xml") || n.endsWithIgnoreCase (".musicxml"))) at = i; } return at >= 0 && get (at, text);
    }
    static juce::String text (const juce::XmlElement& e, const char* child) { auto* c = e.getChildByName (child); return c != nullptr ? c->getAllSubText().trim() : juce::String(); }
    static double number (const juce::XmlElement& e, const char* child, double otherwise = 0) { const auto t = text (e, child); return t.isEmpty() ? otherwise : t.getDoubleValue(); }
    static int stepOf (const juce::String& s) { return juce::jmax (0, juce::String ("CDEFGAB").indexOfChar (s.isEmpty() ? 'C' : s[0])); }

    void readScore (const juce::XmlElement& xml, const juce::String& name)
    {
        if (auto* w = xml.getChildByName ("work")) sheet.title = text (*w, "work-title"); if (sheet.title.isEmpty()) sheet.title = text (xml, "movement-title"); if (sheet.title.isEmpty()) sheet.title = name;
        if (auto* id = xml.getChildByName ("identification")) for (auto* c : id->getChildWithTagNameIterator ("creator")) if (c->getStringAttribute ("type") == "composer") sheet.composer = c->getAllSubText().trim().replaceCharacters ("\r\n", "  ");
        sheet.staves = 0; for (auto* part : xml.getChildWithTagNameIterator ("part")) if (sheet.staves < 40) readPart (*part);
        double at = 0; for (auto& m : sheet.measures) { m.start = at; at += m.length; } sheet.staves = juce::jmax (1, sheet.staves);
    }
    void readPart (const juce::XmlElement& part)
    {
        int staves = 1; for (auto* m : part.getChildWithTagNameIterator ("measure")) for (auto* a : m->getChildWithTagNameIterator ("attributes")) staves = juce::jmax (staves, juce::jlimit (1, 4, (int) number (*a, "staves", 1)));
        const int base = sheet.staves; const bool firstPart = base == 0; sheet.staves += staves; if (staves > 1) sheet.braces.push_back ({ base, base + staves - 1 }); sheet.sounding.resize ((size_t) sheet.staves, 0);
        double divisions = 1; int top = 4, under = 4, fifths = 0; std::vector<int> lift ((size_t) staves, 0); std::map<int, int> slur; std::map<juce::String, int> voices; int measure = 0; std::vector<bool> clefSeen ((size_t) staves, false); bool braced = false; juce::ignoreUnused (braced);
        for (auto* x : part.getChildWithTagNameIterator ("measure"))
        {
            if (measure >= 5000) break; if (measure >= (int) sheet.measures.size()) sheet.measures.emplace_back(); auto& m = sheet.measures[(size_t) measure]; double at = 0, last = 0, far = 0; std::map<int, int> beam; std::vector<Mark> waiting; const auto numberText = x->getStringAttribute ("number"); juce::ignoreUnused (numberText);
            for (auto* e : x->getChildIterator())
            {
                const auto tag = e->getTagName(); auto staffOf = [&] { return base + juce::jlimit (0, staves - 1, (int) number (*e, "staff", 1) - 1); };
                if (tag == "attributes")
                {
                    divisions = juce::jmax (1.0e-3, number (*e, "divisions", divisions));
                    if (auto* k = e->getChildByName ("key")) if (k->getChildByName ("fifths")) { const int f = juce::jlimit (-7, 7, (int) number (*k, "fifths")); if (firstPart) { m.showKey = f != fifths || measure == 0; } fifths = f; }
                    if (auto* t = e->getChildByName ("time")) if (auto* beats = t->getChildByName ("beats")) { int sum = 0; for (const auto& s : juce::StringArray::fromTokens (beats->getAllSubText(), "+", "")) sum += s.getIntValue(); const int b = (int) number (*t, "beat-type", 4); if (sum > 0 && sum < 100 && b > 0 && b <= 64) { if (firstPart) m.showTime = sum != top || b != under || measure == 0; top = sum; under = b; } }
                    for (auto* c : e->getChildWithTagNameIterator ("clef"))
                    {
                        const int s = juce::jlimit (0, staves - 1, c->getIntAttribute ("number", 1) - 1); const auto sign = text (*c, "sign"); Clef clef; clef.sign = sign.startsWith ("p") ? 'P' : sign == "TAB" || sign.isEmpty() ? 'G' : (char) sign[0]; clef.line = (int) number (*c, "line", clef.sign == 'F' ? 4 : clef.sign == 'C' ? 3 : 2); clef.octave = juce::jlimit (-1, 1, (int) number (*c, "clef-octave-change")); if (clef.sign != 'G' && clef.sign != 'F' && clef.sign != 'C') { clef.sign = 'P'; clef.line = 2; }
                        m.clefs.push_back ({ clefSeen[(size_t) s] ? at : 0, base + s, clef }); clefSeen[(size_t) s] = true;
                    }
                    if (auto* t = e->getChildByName ("transpose")) for (int s = 0; s < staves; ++s) sheet.sounding[(size_t) (base + s)] = (int) number (*t, "chromatic") + 12 * (int) number (*t, "octave-change");
                }
                else if (tag == "backup") at = juce::jmax (0.0, at - number (*e, "duration") / divisions);
                else if (tag == "forward") { at += number (*e, "duration") / divisions; far = juce::jmax (far, at); }
                else if (tag == "direction") direction (*e, m, at + number (*e, "offset") / divisions, staffOf(), lift, base);
                else if (tag == "sound") { if (e->hasAttribute ("tempo") && firstPart) tempo (m, at, e->getDoubleAttribute ("tempo")); jumps (*e, m); }
                else if (tag == "harmony") { if (auto* r = e->getChildByName ("root")) { auto alter = [] (double a) { return a > 0 ? "#" : a < 0 ? "b" : ""; }; Mark k; k.kind = Mark::harmony; k.at = at; k.staff = staffOf(); k.text = text (*r, "root-step") + alter (number (*r, "root-alter")); if (auto* q = e->getChildByName ("kind")) k.text << (q->hasAttribute ("text") ? q->getStringAttribute ("text") : kind (q->getAllSubText().trim())); if (auto* b = e->getChildByName ("bass")) k.text << "/" << text (*b, "bass-step") << alter (number (*b, "bass-alter")); m.marks.push_back (k); } }
                else if (tag == "barline") { if (firstPart) barline (*e, m); }
                else if (tag == "note") note (*e, m, at, last, far, divisions, base, staves, lift, beam, slur, voices);
            }
            const double full = 4.0 * top / under; if (firstPart) { m.top = top; m.under = under; m.fifths = fifths; const bool pickup = x->getStringAttribute ("implicit") == "yes" || measure == 0; m.length = far > 0.01 && (pickup || far > full + 0.01) ? far : full; } else m.length = juce::jmax (m.length, juce::jmin (far, full));
            for (auto& c : m.chords) if (c.wholeBar) c.length = m.length; ++measure;
        }
    }
    static juce::String kind (const juce::String& k) { static const std::map<juce::String, juce::String> all { { "major", "" }, { "minor", "m" }, { "dominant", "7" }, { "major-seventh", "maj7" }, { "minor-seventh", "m7" }, { "diminished", "dim" }, { "diminished-seventh", "dim7" }, { "augmented", "aug" }, { "half-diminished", "m7b5" }, { "major-sixth", "6" }, { "minor-sixth", "m6" }, { "dominant-ninth", "9" }, { "major-ninth", "maj9" }, { "minor-ninth", "m9" }, { "suspended-second", "sus2" }, { "suspended-fourth", "sus4" }, { "power", "5" } }; const auto f = all.find (k); return f != all.end() ? f->second : juce::String(); }
    static void tempo (Measure& m, double at, double bpm, const juce::String& words = {}) { if (bpm <= 0) return; for (auto& k : m.marks) if (k.kind == Mark::tempo && std::abs (k.at - at) < 0.01) { k.value = bpm; if (k.text.isEmpty()) k.text = words; return; } Mark k; k.kind = Mark::tempo; k.at = at; k.value = bpm; k.text = words; m.marks.push_back (k); }
    static void jumps (const juce::XmlElement& s, Measure& m) { if (s.getStringAttribute ("dacapo") == "yes") m.jump = "capo"; if (s.hasAttribute ("dalsegno")) m.jump = "segno"; if (s.hasAttribute ("fine")) m.jump = "fine"; if (s.hasAttribute ("tocoda")) m.jump = "tocoda"; }

    void direction (const juce::XmlElement& e, Measure& m, double at, int staff, std::vector<int>& lift, int base)
    {
        const bool above = e.getStringAttribute ("placement", "above") != "below"; Mark k; k.at = juce::jmax (0.0, at); k.staff = staff; double bpm = 0; juce::String words;
        for (auto* type : e.getChildWithTagNameIterator ("direction-type")) for (auto* t : type->getChildIterator())
        {
            auto add = [&] (Mark::Kind kind, juce::String s, double value, bool up) { k.kind = kind; k.text = s; k.value = value; k.above = up; m.marks.push_back (k); };
            if (t->hasTagName ("words")) { const auto w = t->getAllSubText().trim(); if (w.isNotEmpty()) words << (words.isEmpty() ? "" : " ") << w; }
            else if (t->hasTagName ("dynamics")) { for (auto* d : t->getChildIterator()) add (Mark::dynamic, d->hasTagName ("other-dynamics") ? d->getAllSubText().trim().retainCharacters ("pmfrsz") : d->getTagName(), 0, e.getStringAttribute ("placement") == "above"); }
            else if (t->hasTagName ("wedge")) { const auto w = t->getStringAttribute ("type"); if (w == "crescendo" || w == "diminuendo") add (Mark::hairpin, {}, w == "crescendo" ? 1 : -1, false); else if (w == "stop") add (Mark::hairpinEnd, {}, 0, false); }
            else if (t->hasTagName ("metronome")) { const auto unit = text (*t, "beat-unit"); const double per = number (*t, "per-minute"); bpm = per * (unit == "half" ? 2 : unit == "eighth" ? 0.5 : unit == "whole" ? 4 : unit == "16th" ? 0.25 : 1) * (t->getChildByName ("beat-unit-dot") ? 1.5 : 1); }
            else if (t->hasTagName ("pedal")) { const auto p = t->getStringAttribute ("type"); if (p == "start" || p == "change") { if (p == "change") add (Mark::pedalEnd, {}, 0, false); add (Mark::pedal, {}, 0, false); } else if (p == "stop") add (Mark::pedalEnd, {}, 0, false); }
            else if (t->hasTagName ("octave-shift")) { const auto o = t->getStringAttribute ("type"); auto& l = lift[(size_t) (staff - base)]; const int by = juce::jmax (1, (t->getIntAttribute ("size", 8) - 1) / 7); if (o == "stop") { l = 0; add (Mark::octaveEnd, {}, 0, true); } else if (o == "up" || o == "down") { l = o == "down" ? -by : by; add (Mark::octave, {}, -l, o == "down"); } }
            else if (t->hasTagName ("segno")) add (Mark::segno, {}, 0, true); else if (t->hasTagName ("coda")) add (Mark::coda, {}, 0, true);
        }
        double sounds = 0; if (auto* s = e.getChildByName ("sound")) { sounds = s->getDoubleAttribute ("tempo"); jumps (*s, m); }
        if (bpm > 0 || (sounds > 0 && words.isNotEmpty() && above)) { tempo (m, k.at, sounds > 0 ? sounds : bpm, words); return; }
        if (sounds > 0) tempo (m, k.at, sounds); if (words.isNotEmpty()) { k.kind = Mark::words; k.text = words; k.value = 0; k.above = above; m.marks.push_back (k); }
    }
    static void barline (const juce::XmlElement& e, Measure& m)
    {
        if (auto* r = e.getChildByName ("repeat")) { if (r->getStringAttribute ("direction") == "forward") m.repeatStart = true; else { m.repeatEnd = true; m.times = juce::jlimit (2, 16, r->getIntAttribute ("times", 2)); } }
        if (auto* n = e.getChildByName ("ending")) { if (n->getStringAttribute ("type") == "start") m.ending = n->getStringAttribute ("number"); else m.endingStop = true; } if (text (e, "bar-style") == "light-light") m.doubleBar = true;
    }
    void note (const juce::XmlElement& e, Measure& m, double& at, double& last, double& far, double divisions, int base, int staves, const std::vector<int>& lift, std::map<int, int>& beam, std::map<int, int>& slur, std::map<juce::String, int>& voices)
    {
        const bool grace = e.getChildByName ("grace") != nullptr, more = e.getChildByName ("chord") != nullptr; const double length = grace ? 0 : number (e, "duration") / divisions; if (! more) last = at; const double here = more ? last : at; if (! more) { at += length; far = juce::jmax (far, at); }
        if (e.getStringAttribute ("print-object") == "no" || e.getChildByName ("cue") != nullptr) return;
        const int staff = base + juce::jlimit (0, staves - 1, (int) number (e, "staff", 1) - 1); auto* rest = e.getChildByName ("rest"); auto* nots = e.getChildByName ("notations"); Head h; h.staff = staff; h.ottava = lift[(size_t) (staff - base)];
        if (auto* p = e.getChildByName ("pitch")) { h.pitch.step = stepOf (text (*p, "step")); h.pitch.alter = juce::jlimit (-2, 2, juce::roundToInt (number (*p, "alter"))); h.pitch.octave = juce::jlimit (-1, 10, (int) number (*p, "octave", 4)); }
        else if (auto* u = e.getChildByName ("unpitched")) { h.pitch.step = stepOf (text (*u, "display-step")); h.pitch.octave = (int) number (*u, "display-octave", 4); h.cross = text (e, "notehead") == "x"; }
        if (auto* a = e.getChildByName ("accidental")) h.courtesy = a->getStringAttribute ("cautionary") == "yes" || a->getStringAttribute ("parentheses") == "yes";
        for (auto* t : e.getChildWithTagNameIterator ("tie")) (t->getStringAttribute ("type") == "start" ? h.tieOn : h.tieFrom) = true;
        if (nots != nullptr) if (auto* t = nots->getChildByName ("technical")) h.finger = text (*t, "fingering");
        if (more && ! m.chords.empty() && rest == nullptr) { m.chords.back().heads.push_back (h); if (nots != nullptr) slurs (*nots, m.chords.back(), base, slur); return; }

        Chord c; c.at = here; c.length = length; c.staff = staff; c.grace = grace; c.rest = rest != nullptr; c.voice = voices.try_emplace (juce::String (base) + ":" + text (e, "voice"), nextId).first->second; if (c.voice == nextId) ++nextId; if (! c.rest) c.heads.push_back (h);
        static const char* const types[] { "breve", "whole", "half", "quarter", "eighth", "16th", "32nd", "64th", "128th" }; const auto type = text (e, "type"); int found = -9; for (int i = 0; i < 9; ++i) if (type == types[i]) found = i - 1;
        for (auto* d : e.getChildWithTagNameIterator ("dot")) { juce::ignoreUnused (d); c.dots = juce::jmin (3, c.dots + 1); }
        if (found == -9) { found = 2; double l = juce::jmax (0.03, length); for (int i = 0; i < 7; ++i) { const double v = 4.0 / (1 << i); if (std::abs (l - v) < 0.01) { found = i; break; } if (std::abs (l - v * 1.5) < 0.01) { found = i; c.dots = 1; break; } } } c.type = found;
        if (c.rest && (rest->getStringAttribute ("measure") == "yes" || type.isEmpty())) c.wholeBar = true;
        if (auto* t = e.getChildByName ("time-modification")) { c.in = juce::jlimit (1, 99, (int) number (*t, "actual-notes", 1)); c.of = juce::jlimit (1, 99, (int) number (*t, "normal-notes", 1)); }
        const auto stem = text (e, "stem"); c.stem = stem == "up" ? 1 : stem == "down" ? -1 : 0;
        for (auto* b : e.getChildWithTagNameIterator ("beam")) if (b->getIntAttribute ("number", 1) == 1 && ! grace) { const auto s = b->getAllSubText().trim(); if (s == "begin") beam[c.voice] = nextId++; if (beam.count (c.voice)) c.beam = beam[c.voice]; if (s == "end") beam.erase (c.voice); }
        if (auto* s = e.getChildByName ("lyric"); s != nullptr && s->getIntAttribute ("number", 1) == 1) { c.lyric = text (*s, "text"); if (const auto y = text (*s, "syllabic"); y == "begin" || y == "middle") c.lyric << "-"; } if (e.hasAttribute ("dynamics")) c.loud = juce::jlimit (0.05f, 1.0f, (float) e.getDoubleAttribute ("dynamics") * 0.9f / 127.0f);
        if (nots != nullptr)
        {
            slurs (*nots, c, base, slur);
            if (auto* a = nots->getChildByName ("articulations")) { c.staccato = a->getChildByName ("staccato") || a->getChildByName ("staccatissimo") || a->getChildByName ("detached-legato"); c.tenuto = a->getChildByName ("tenuto") || a->getChildByName ("detached-legato"); c.accent = a->getChildByName ("accent"); c.marcato = a->getChildByName ("strong-accent"); }
            if (auto* o = nots->getChildByName ("ornaments")) { c.trill = o->getChildByName ("trill-mark"); c.mordent = o->getChildByName ("mordent") || o->getChildByName ("inverted-mordent"); c.turn = o->getChildByName ("turn") || o->getChildByName ("inverted-turn"); } c.fermata = nots->getChildByName ("fermata"); c.roll = nots->getChildByName ("arpeggiate");
        }
        m.chords.push_back (std::move (c));
    }

    void slurs (const juce::XmlElement& nots, Chord& c, int base, std::map<int, int>& slur)
    {   // with several voices the end of a slur can stand in the file before its beginning
        for (auto* s : nots.getChildWithTagNameIterator ("slur"))
        {
            const int n = s->getIntAttribute ("number", 1) + base * 100, ended = -1 - n; const auto t = s->getStringAttribute ("type");
            if (t == "start") { if (slur.count (ended)) { c.slurOn.push_back (slur[ended]); slur.erase (ended); } else { slur[n] = nextId; c.slurOn.push_back (nextId++); } }
            else if (t == "stop") { if (slur.count (n)) { c.slurOff.push_back (slur[n]); slur.erase (n); } else { slur[ended] = nextId; c.slurOff.push_back (nextId++); } }
        }
    }
    void wholeSlurs()                                               // a slur that never ends is left out
    {
        std::map<int, double> on, off; double at = 0; for (auto& m : sheet.measures) { for (auto& c : m.chords) { for (int i : c.slurOn) on[i] = at + c.at; for (int i : c.slurOff) off[i] = at + c.at; } at += m.length; }
        auto bad = [&] (int i) { return on.count (i) == 0 || off.count (i) == 0 || off[i] <= on[i] || off[i] - on[i] > 48; }; for (auto& m : sheet.measures) for (auto& c : m.chords) for (auto* l : { &c.slurOn, &c.slurOff }) l->erase (std::remove_if (l->begin(), l->end(), bad), l->end());
    }

    void playOrder()                                                // repeats, first and second endings, da capo and dal segno
    {
        const int n = (int) sheet.measures.size(); int i = 0, from = 0, pass = 1; bool jumped = false; double beat = 0; std::vector<juce::String> ends ((size_t) n); { juce::String now; for (int k = 0; k < n; ++k) { auto& m = sheet.measures[(size_t) k]; if (m.ending.isNotEmpty()) now = m.ending; ends[(size_t) k] = now; if (m.endingStop) now = {}; } }
        auto has = [] (const juce::String& e, int p) { return juce::StringArray::fromTokens (e, ", ", "").contains (juce::String (p)); }; int segno = 0, coda = -1; for (int k = 0; k < n; ++k) for (const auto& q : sheet.measures[(size_t) k].marks) { if (q.kind == Mark::segno) segno = k; if (q.kind == Mark::coda) coda = k; }
        while (i < n && sheet.order.size() < 8000)
        {
            const auto& m = sheet.measures[(size_t) i]; if (m.repeatStart && from != i) { from = i; pass = 1; } const auto& e = ends[(size_t) i];
            if (e.isNotEmpty() && ! has (e, pass) && has (e, jumped ? 99 : pass) == false) { int k = i; while (k < n && ends[(size_t) k] == e) ++k; bool other = false; for (int q = k; q < n && ends[(size_t) q].isNotEmpty(); ++q) other = true; if (other || pass > 1) { i = k; if (! other && pass > 1) { from = k; pass = 1; } continue; } }
            sheet.order.push_back ({ beat, i }); beat += m.length;
            if (jumped && m.jump == "fine") break; if (jumped && m.jump == "tocoda" && coda > i) { i = coda; continue; }
            if (m.repeatEnd && ! jumped) { int rounds = m.times; if (e.isNotEmpty()) for (const auto& t : juce::StringArray::fromTokens (e, ", ", "")) rounds = juce::jmax (rounds, t.getIntValue() + 1); if (pass < rounds) { ++pass; i = from; continue; } from = i + 1; pass = 1; }
            if (! jumped && (m.jump == "capo" || m.jump == "segno")) { jumped = true; i = m.jump == "capo" ? 0 : segno; from = i; pass = 2; continue; }
            ++i;
        }
    }
};
}
