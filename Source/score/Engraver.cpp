#include "ScoreView.h"
#include "Glyphs.h"

namespace score
{
namespace
{
using glyphs::Glyph;
constexpr float headWidth = 1.18f, stemWidth = 0.13f, lineWidth = 0.12f, beamThick = 0.5f, beamStep = 0.75f;

const juce::Path& outline (const Glyph& g) { static std::map<const char*, juce::Path> kept; auto& p = kept[g.path]; if (p.isEmpty()) p = juce::Drawable::parseSVGPath (g.path); return p; }       // message thread only
void put (juce::Path& to, const Glyph& g, float x, float y, float size = 1) { to.addPath (outline (g), juce::AffineTransform::scale (size).translated (x, y)); }
// everything goes round the same way as the signs do, so that shapes that cross never cut holes in each other
void box (juce::Path& to, float x0, float y0, float x1, float y1) { const float a = juce::jmin (x0, x1), b = juce::jmax (x0, x1), c = juce::jmin (y0, y1), d = juce::jmax (y0, y1); to.startNewSubPath (a, c); to.lineTo (b, c); to.lineTo (b, d); to.lineTo (a, d); to.closeSubPath(); }
void slant (juce::Path& to, float x0, float y0, float x1, float y1, float thick) { juce::Path p; p.startNewSubPath (x0, y0); p.lineTo (x1, y1); p.lineTo (x1, y1 + thick); p.lineTo (x0, y0 + thick); p.closeSubPath(); to.addPath (p); }
void line (juce::Path& to, float x0, float y0, float x1, float y1, float thick) { const float dx = x1 - x0, dy = y1 - y0, l = juce::jmax (0.001f, std::sqrt (dx * dx + dy * dy)), nx = -dy / l * thick / 2, ny = dx / l * thick / 2; juce::Path p; p.startNewSubPath (x0 - nx, y0 - ny); p.lineTo (x1 - nx, y1 - ny); p.lineTo (x1 + nx, y1 + ny); p.lineTo (x0 + nx, y0 + ny); p.closeSubPath(); to.addPath (p); }
void bow (juce::Path& to, float x0, float y0, float x1, float y1, float cy, float thick)       // a tie or a slur: thin at the ends
{
    const float a = x0 + (x1 - x0) * 0.25f, b = x1 - (x1 - x0) * 0.25f; juce::Path p; p.startNewSubPath (x0, y0); const float upper = juce::jmin (cy, cy + thick), lower = juce::jmax (cy, cy + thick); p.cubicTo (a, upper, b, upper, x1, y1); p.cubicTo (b, lower, a, lower, x0, y0); p.closeSubPath(); to.addPath (p);
}
float wide (const juce::String& s, float size) { return (float) s.length() * size * 0.43f; }

struct Skyline                                                      // how far the ink reaches over and under a staff, for every space of its width
{
    std::vector<float> up, down;
    explicit Skyline (float width) : up ((size_t) width + 4, 0.0f), down ((size_t) width + 4, 4.0f) {}
    size_t bin (float x) const { return (size_t) juce::jlimit (0, (int) up.size() - 1, (int) std::floor (x)); }
    void add (float x0, float x1, float y0, float y1) { for (size_t i = bin (x0), e = bin (x1); i <= e; ++i) { up[i] = juce::jmin (up[i], y0); down[i] = juce::jmax (down[i], y1); } }
    float over (float x0, float x1) const { float y = 0; for (size_t i = bin (x0), e = bin (x1); i <= e; ++i) y = juce::jmin (y, up[i]); return y; }
    float under (float x0, float x1) const { float y = 4; for (size_t i = bin (x0), e = bin (x1); i <= e; ++i) y = juce::jmax (y, down[i]); return y; }
    float place (float x0, float x1, float height, bool above, float air = 0.6f) { const float y = above ? over (x0, x1) - air : under (x0, x1) + air + height; add (x0, x1, y - height, y); return y; }       // gives the lower edge
};

const Glyph& accidentalSign (int alter) { using namespace glyphs; return alter >= 2 ? doubleSharp : alter == 1 ? sharp : alter == 0 ? natural : alter == -1 ? flat : doubleFlat; }

struct Placed { const Chord* chord; float x; int dir; float tip = 0; bool drawn = false; };

class Engraver
{
public:
    Engraver (const Sheet& s, float w) : sheet (s), width (w) {}
    Engraving run()
    {
        Engraving out; out.width = width; out.height = 3; if (sheet.measures.empty()) return out;
        clefs.assign ((size_t) sheet.staves, {}); measure(); float y = sheet.title.isNotEmpty() ? 5.0f : 1.5f; int first = 0; const int count = (int) sheet.measures.size();
        while (first < count)
        {
            const float start = margin() + prefix (first, true); float sum = start + natural[(size_t) first].total; int last = first;
            while (last + 1 < count && sum + natural[(size_t) last + 1].total + extra (last + 1) <= width - 1.0f) sum += natural[(size_t) ++last].total + extra (last);
            auto s = system (first, last, sum, last + 1 == count); s.y = y; y += s.height + 3.2f; out.systems.push_back (std::move (s)); first = last + 1;
        }
        if (sheet.title.isNotEmpty()) { auto& w = out.systems.front().words; const float at = -out.systems.front().y; w.push_back ({ width / 2, at + 3.6f, 3.4f, sheet.title, true, 0 }); if (sheet.composer.isNotEmpty()) w.push_back ({ width - 1.5f, at + 4.6f, 1.9f, sheet.composer, false, 1 }); }
        out.height = y; return out;
    }

private:
    struct Column { double at; float left = 0, right = headWidth, lyric = 0, wish = 0; };
    struct Natural { std::vector<Column> columns; float total = 0, lead = 0; };
    const Sheet& sheet; const float width; std::vector<Natural> natural; std::vector<Clef> clefs;                      // the clefs in force, staff by staff
    struct Loose { float x, y; int dir; }; std::map<std::pair<int, int>, Loose> ties; std::map<int, Loose> slurs; struct Open { float x; Mark mark; }; std::map<int, Open> hairpins, octaves; bool inEnding = false; juce::String endingText;

    float margin() const { return sheet.braces.empty() ? 1.0f : 2.4f; }
    static int digits (int n) { return juce::String (n).length(); }
    static float timeWidth (const Measure& m) { return 1.75f * (float) juce::jmax (digits (m.top), digits (m.under)) + 1.0f; }
    float keyWidth (int m) const { const int now = sheet.measures[(size_t) m].fifths; return (float) std::abs (now) * 0.95f + (now ? 0.9f : 0.0f); }
    float keyChange (int m) const { const auto& x = sheet.measures[(size_t) m]; if (! x.showKey) return 0; const int was = m > 0 ? sheet.measures[(size_t) m - 1].fifths : 0; return x.fifths != 0 ? keyWidth (m) + 0.5f : (float) std::abs (was) * 0.8f + 0.9f; }
    float prefix (int m, bool systemStart) const { const auto& x = sheet.measures[(size_t) m]; return (systemStart ? 4.2f + keyWidth (m) : keyChange (m)) + (x.showTime ? timeWidth (x) : 0.0f) + (x.repeatStart ? 1.6f : 0.0f); }
    float extra (int m) const { return prefix (m, false); }

    static std::vector<std::pair<const Head*, int>> accidentals (const Chord& c)          // each with its column, counted away from the note
    {
        std::vector<std::pair<const Head*, int>> out; std::vector<int> lowest;
        for (auto h = c.heads.rbegin(); h != c.heads.rend(); ++h) if (h->accidental) { size_t col = 0; while (col < lowest.size() && lowest[col] - (h->line() - h->staff * 1000) < 6) ++col; if (col == lowest.size()) lowest.push_back (0); lowest[col] = h->line() - h->staff * 1000; out.push_back ({ &*h, (int) col }); }
        return out;
    }
    static bool hasSecond (const Chord& c) { for (size_t i = 1; i < c.heads.size(); ++i) if (c.heads[i].staff == c.heads[i - 1].staff && c.heads[i].line() - c.heads[i - 1].line() == 1) return true; return false; }

    void measure()                                                  // how much room every measure would like
    {
        for (const auto& m : sheet.measures)
        {
            Natural n; std::map<int, Column> cols; auto col = [&] (double at) -> Column& { auto& c = cols[juce::roundToInt (at * 960)]; c.at = at; return c; }; std::map<int, float> graces;
            for (const auto& c : m.chords)
            {
                if (c.wholeBar) continue; auto& k = col (c.at); if (c.grace) { graces[c.staff * 100000 + juce::roundToInt (c.at * 960)] += 1.5f; continue; }
                int most = -1; for (const auto& a : accidentals (c)) most = juce::jmax (most, a.second); k.left = juce::jmax (k.left, (float) (most + 1) * 1.15f + (hasSecond (c) ? 0.9f : 0.0f) + (c.roll ? 1.0f : 0.0f));
                k.right = juce::jmax (k.right, headWidth + (c.type <= 0 ? 0.5f : 0.0f) + (hasSecond (c) ? 1.0f : 0.0f) + (float) c.dots * 0.75f + (! c.rest && c.type >= 3 && c.beam < 0 ? 0.8f : 0.0f)); if (c.lyric.isNotEmpty()) k.lyric = juce::jmax (k.lyric, wide (c.lyric, 1.9f) * 0.5f + 0.4f);
            }
            for (const auto& g : graces) { auto& k = cols[g.first % 100000]; k.left = juce::jmax (k.left, g.second + 0.4f); }
            for (const auto& c : m.clefs) if (c.at > 0.001) col (c.at).left += 2.6f;
            if (cols.empty()) col (0);
            for (auto& c : cols) n.columns.push_back (c.second); n.lead = 0.9f + n.columns.front().left; n.total = n.lead;
            for (size_t i = 0; i < n.columns.size(); ++i)
            {
                auto& c = n.columns[i]; const bool end = i + 1 == n.columns.size(); const double next = end ? m.length : n.columns[i + 1].at; const float by = 0.7f + 1.15f * (float) std::log2 (1 + 8 * juce::jlimit (0.05, 8.0, next - c.at));
                c.wish = juce::jmax (by, c.right + (end ? 0.5f : n.columns[i + 1].left + 0.35f), end ? c.lyric : c.lyric + n.columns[i + 1].lyric); n.total += c.wish;
            }
            n.total = juce::jmax (n.total, 5.0f); natural.push_back (std::move (n));
        }
    }

    // ---- one system
    struct Staff { juce::Path ink; std::vector<Word> words; Skyline sky; explicit Staff (float w) : sky (w) {} };
    struct Later { const Glyph* sign = nullptr; float x0 = 0, x1 = 0; Mark mark; int staff = 0; };

    void drawKey (juce::Path& ink, float x, const Clef& clef, int fifths, int cancel) const
    {
        static constexpr int sharps[] { 3, 0, 4, 1, 5, 2, 6 }; const int count = std::abs (fifths ? fifths : cancel); const bool up = fifths ? fifths > 0 : cancel > 0;
        for (int i = 0; i < count; ++i)
        {
            const int step = up ? sharps[i] : sharps[6 - i], bottom = clef.bottom(); int l = step - bottom % 7; while (l < 0) l += 7; l %= 7;        // the lowest place in the staff
            const int high = up ? (clef.sign == 'F' ? 7 : 9) : (clef.sign == 'F' ? 5 : 7); while (l + 7 <= high) l += 7;
            put (ink, fifths == 0 ? glyphs::natural : up ? glyphs::sharp : glyphs::flat, x + (float) i * (fifths ? 0.95f : 0.8f), 4 - (float) l * 0.5f);
        }
    }
    static void drawClef (juce::Path& ink, const Clef& c, float x, float size)
    {
        using namespace glyphs; const float y = 4.0f - (float) (c.line - 1);
        if (c.sign == 'P') put (ink, drumClef, x, 2, size); else put (ink, c.sign == 'F' ? (c.octave < 0 ? fClef8vb : fClef) : c.sign == 'C' ? cClef : c.octave > 0 ? gClef8va : c.octave < 0 ? gClef8vb : gClef, x, y, size);
    }
    static void drawTime (juce::Path& ink, float x, const Measure& m)
    {
        static const Glyph* const signs[] { &glyphs::time0, &glyphs::time1, &glyphs::time2, &glyphs::time3, &glyphs::time4, &glyphs::time5, &glyphs::time6, &glyphs::time7, &glyphs::time8, &glyphs::time9 }; const float room = timeWidth (m) - 1.0f;
        auto number = [&] (int n, float y) { const auto s = juce::String (n); float at = x + (room - 1.75f * (float) s.length()) / 2; for (int i = 0; i < s.length(); ++i) { put (ink, *signs[s[i] - '0'], at, y); at += 1.75f; } }; number (m.top, 1); number (m.under, 3);
    }

    System system (int first, int last, float sum, bool end)
    {
        System out; out.first = first; out.last = last; const int staves = sheet.staves; std::vector<Staff> staff ((size_t) staves, Staff (width));
        const float left = margin(), room = width - 1.0f - sum; float likes = 0; for (int m = first; m <= last; ++m) likes += natural[(size_t) m].total - natural[(size_t) m].lead; float stretch = 1 + room / juce::jmax (1.0f, likes); if (end) stretch = juce::jmin (stretch, 1.35f); stretch = juce::jmax (0.55f, stretch);

        std::vector<float> starts, ends; std::vector<std::vector<float>> xs; float x = left;
        std::vector<Clef> opening = clefs;
        for (int m = first; m <= last; ++m)
        {
            const auto& me = sheet.measures[(size_t) m]; const auto& n = natural[(size_t) m]; starts.push_back (x);
            for (const auto& c : me.clefs) if (c.at < 0.001 && c.staff < staves) { if (m == first) opening[(size_t) c.staff] = c.clef; }
            x += prefix (m, m == first) + n.lead; std::vector<float> at; for (const auto& c : n.columns) { at.push_back (x); out.slots.push_back ({ m, c.at, x }); x += c.wish * stretch; } if (n.total <= 5.0f) x = juce::jmax (x, starts.back() + prefix (m, m == first) + 5.0f * stretch); xs.push_back (std::move (at)); ends.push_back (x);
        }
        const float right = x; out.right = right;

        std::vector<std::pair<const Chord*, float>> all; std::vector<std::vector<Placed>> later; std::vector<Later> marks; std::vector<std::vector<Clef>> clefAt;
        for (int s = 0; s < staves; ++s)
        {
            auto& st = staff[(size_t) s]; for (int l = 0; l < 5; ++l) box (st.ink, left, (float) l - lineWidth / 2, right, (float) l + lineWidth / 2);
            float px = left + 0.7f; clefs[(size_t) s] = opening[(size_t) s]; drawClef (st.ink, opening[(size_t) s], px, 1); st.sky.add (px, px + 2.7f, opening[(size_t) s].sign == 'G' ? -1.4f : 0.0f, opening[(size_t) s].sign == 'G' ? 5.8f : 4.0f);
            drawKey (st.ink, left + 4.1f, opening[(size_t) s], sheet.measures[(size_t) first].fifths, 0);
        }
        for (int m = first; m <= last; ++m)
        {
            const auto& me = sheet.measures[(size_t) m]; const size_t i = (size_t) (m - first); const auto& n = natural[(size_t) m];
            auto xAt = [&] (double at) { const auto& c = n.columns; size_t k = 0; while (k + 1 < c.size() && c[k + 1].at <= at + 0.001) ++k; const double next = k + 1 < c.size() ? c[k + 1].at : me.length; const float to = k + 1 < c.size() ? xs[i][k + 1] : ends[i]; const double part = juce::jlimit (0.0, 1.0, (at - c[k].at) / juce::jmax (0.001, next - c[k].at)); return xs[i][k] + (float) part * (to - xs[i][k]); };
            auto before = [&] (double at) { for (const auto& c : n.columns) if (std::abs (c.at - at) < 0.001) return c.left - 0.1f; return 2.6f; };
            for (int s = 0; s < staves; ++s)
            {   // changes of clef, key and time
                auto& st = staff[(size_t) s]; float px = starts[i] + (m == first ? 4.2f + keyWidth (m) : 0.0f);
                if (m != first && me.showKey) { for (const auto& c : me.clefs) if (c.staff == s && c.at < 0.001) clefs[(size_t) s] = c.clef; drawKey (st.ink, px + 0.7f, clefs[(size_t) s], me.fifths, m > 0 ? sheet.measures[(size_t) m - 1].fifths : 0); px += keyChange (m); }
                if (me.showTime) drawTime (st.ink, px + 0.4f, me);
            }
            // which way the voices go
            std::map<std::pair<int, int>, std::pair<double, int>> height; for (const auto& c : me.chords) if (! c.grace && ! c.rest) for (const auto& h : c.heads) if (h.staff == c.staff) { auto& a = height[{ c.staff, c.voice }]; a.first += h.line(); ++a.second; }
            std::map<std::pair<int, int>, int> way; for (int s = 0; s < staves; ++s) { std::vector<std::pair<double, int>> v; for (const auto& h : height) if (h.first.first == s) v.push_back ({ -h.second.first / h.second.second, h.first.second }); if (v.size() < 2) continue; std::sort (v.begin(), v.end()); for (size_t k = 0; k < v.size(); ++k) way[{ s, v[k].second }] = k == 0 ? 1 : -1; }

            // beam groups go together, everything else alone
            std::map<int, std::vector<Placed>> beams; std::vector<std::vector<Placed>> groups; std::map<int, int> graceSeen, graceAll; for (const auto& c : me.chords) if (c.grace) ++graceAll[c.staff * 100000 + juce::roundToInt (c.at * 960)];
            std::map<int, float> graceX; std::vector<ClefAt> changes; for (const auto& c : me.clefs) if (c.at > 0.001 || m != first) changes.push_back (c); std::stable_sort (changes.begin(), changes.end(), [] (const ClefAt& a, const ClefAt& b) { return a.at < b.at; }); size_t change = 0; clefTimes.clear(); for (int s = 0; s < staves; ++s) clefTimes.push_back ({ { -1.0, clefs[(size_t) s] } });
            for (; change < changes.size(); ++change) { const auto& c = changes[change]; if (c.staff >= staves) continue; clefs[(size_t) c.staff] = c.clef; clefTimes[(size_t) c.staff].push_back ({ c.at - 0.0005, c.clef }); if (c.at < 0.001 && m == first) continue; const float cx = c.at < 0.001 ? starts[i] - 2.5f : xAt (c.at) - before (c.at); drawClef (staff[(size_t) c.staff].ink, c.clef, cx, 0.75f); }

            for (const auto& c : me.chords)
            {
                if (c.staff >= staves) continue; auto& st = staff[(size_t) c.staff];
                if (c.wholeBar) { const float mid = (starts[i] + prefix (m, m == first) + ends[i]) / 2; put (st.ink, glyphs::restWhole, mid - 0.56f, 1); continue; }
                float cx = xAt (c.at); const auto w = way.find ({ c.staff, c.voice });
                if (c.rest) { drawRest (st, c, cx, w == way.end() ? 0 : w->second); if (c.tuplet >= 0) beams[-2 - c.tuplet].push_back ({ &c, cx, 0 }); continue; }
                if (c.grace) { const int id = c.staff * 100000 + juce::roundToInt (c.at * 960); const int k = graceSeen[id]++; float leftOfNote = 0; for (const auto& o : me.chords) if (! o.grace && ! o.rest && o.staff == c.staff && std::abs (o.at - c.at) < 0.001) { int most = -1; for (const auto& a : accidentals (o)) most = juce::jmax (most, a.second); leftOfNote = juce::jmax (leftOfNote, (float) (most + 1) * 1.15f); } drawGrace (st, c, cx - leftOfNote - 0.3f - 1.5f * (float) (graceAll[id] - k)); continue; }
                int dir = c.stem; if (dir == 0 && w != way.end()) dir = w->second;
                if (w != way.end() && w->second < 0) for (const auto& o : me.chords) if (! o.rest && ! o.grace && &o != &c && o.staff == c.staff && o.voice != c.voice && std::abs (o.at - c.at) < 0.001 && ! o.heads.empty() && ! c.heads.empty()) { const int low = o.heads.front().line(), high = c.heads.back().line(); if (high - low == -1 || high > low || (high == low && (c.type < 2 || o.type < 2) && c.type != o.type)) cx += headWidth + 0.05f; }
                if (c.beam >= 0) beams[c.beam].push_back ({ &c, cx, dir }); else groups.push_back ({ { &c, cx, dir } });
            }
            for (auto& b : beams) if (b.first >= 0) groups.push_back (std::move (b.second));
            std::map<int, std::vector<Placed>> tuplets;
            for (auto& g : groups)
            {
                bool across = false; const int home = g.front().chord->staff; for (const auto& p : g) for (const auto& h : p.chord->heads) across |= h.staff != home; settle (g);
                if (across) { crossClefs.push_back (clefTimes); later.push_back (g); laterClefs.push_back (crossClefs.size() - 1); }
                else { auto& st = staff[(size_t) home]; notes (st.ink, &st.sky, g, [this] (const Head& h, double at) { return yOf (h, at); }); for (const auto& p : g) signs (st, p); }
                for (const auto& p : g) if (p.chord->tuplet >= 0 && p.chord->showTuplet && ! across) tuplets[p.chord->tuplet].push_back (p);
            }
            for (auto& b : beams) if (b.first < -1) for (const auto& p : b.second) if (p.chord->showTuplet) tuplets[-2 - b.first].push_back (p);
            for (auto& t : tuplets) if (auto& v = t.second; ! v.empty()) { std::sort (v.begin(), v.end(), [] (const Placed& a, const Placed& b) { return a.x < b.x; }); number (staff[(size_t) v.front().chord->staff], v); }

            // ties and slurs, in the order of time
            for (const auto& c : me.chords) if (! c.rest && ! c.grace && c.staff < staves)
            {
                const Placed* p = nullptr; for (const auto& g : groups) for (const auto& q : g) if (q.chord == &c) p = &q; if (p == nullptr) continue; auto& st = staff[(size_t) c.staff]; const bool voiced = way.count ({ c.staff, c.voice }) > 0;
                for (size_t k = 0; k < c.heads.size(); ++k)
                {
                    const auto& h = c.heads[k]; if (h.staff != c.staff) continue; const float y = yOf (h, c.at); const auto id = std::make_pair (h.staff, h.line());
                    if (h.tieFrom) if (const auto from = ties.find (id); from != ties.end()) { const float x0 = from->second.x, d = (float) from->second.dir; if (p->x - x0 > 0.6f) { const float x1 = p->x - 0.15f, tall = juce::jlimit (0.7f, 1.5f, (x1 - x0) * 0.13f); bow (st.ink, x0, y + d * 0.55f, x1, y + d * 0.55f, y + d * (0.55f + tall * 1.25f), -d * 0.24f); st.sky.add (x0, x1, y - (d < 0 ? 0.6f + tall : 0), y + (d > 0 ? 0.6f + tall : 0)); } ties.erase (from); }
                    if (h.tieOn) { int d = voiced ? -p->dir : p->dir; if (voiced) d = -p->dir; else if (c.heads.size() > 1) d = k * 2 >= c.heads.size() ? -1 : 1; ties[id] = { p->x + headWidth + 0.15f + (float) c.dots * 0.7f, 0, d }; }
                }
                for (int id : c.slurOff) if (const auto f = slurs.find (id); f != slurs.end()) { slur (st, f->second.x, p->x + headWidth / 2, f->second.dir); slurs.erase (f); }
                for (int id : c.slurOn) slurs[id] = { p->x + headWidth / 2, (float) c.staff, voiced ? -p->dir : p->dir > 0 ? 1 : -1 };
            }
            for (const auto& k : me.marks) if (k.staff < staves) marks.push_back ({ nullptr, xAt (k.at), 0, k, k.staff });
            for (const auto& c : me.chords) if (c.lyric.isNotEmpty() && c.staff < staves) marks.push_back ({ nullptr, xAt (c.at) + headWidth / 2, 0, { Mark::words, c.at, c.staff, "\1" + c.lyric, 0, false }, c.staff });
        }
        // what goes on in the next system
        for (auto& t : ties) { auto& st = staff[(size_t) t.first.first]; const float y = 4 - (float) (t.first.second - clefs[(size_t) t.first.first].bottom()) * 0.5f, d = (float) t.second.dir; if (right - t.second.x > 0.5f) bow (st.ink, t.second.x, y + d * 0.55f, right, y + d * 0.55f, y + d * 1.6f, -d * 0.24f); t.second.x = left + 4.2f + keyWidth (juce::jmin (last + 1, (int) sheet.measures.size() - 1)); }
        for (auto& s : slurs) { slur (staff[(size_t) s.second.y], s.second.x, right, s.second.dir); s.second.x = left + 4 + keyWidth (last); }
        writeMarks (staff, marks, left, right);

        // the staves one under the other
        std::vector<float> tops; float y = 0; for (float u : staff[0].sky.up) y = juce::jmax (y, -u); tops.push_back (y);
        for (int s = 1; s < staves; ++s)
        {
            float gap = 0; bool together = false; for (const auto& b : sheet.braces) together |= s > b.first && s <= b.second; const auto &a = staff[(size_t) s - 1].sky, &b = staff[(size_t) s].sky; for (size_t k = 0; k + 1 < a.down.size(); ++k) gap = juce::jmax (gap, juce::jmax (a.down[k], a.down[k + 1]) - juce::jmin (b.up[k], b.up[k + 1]) + 0.9f);
            tops.push_back (tops.back() + juce::jmax (gap, together ? 10.0f : 9.0f));
        }
        for (size_t s = 0; s < staff.size(); ++s) { out.ink.addPath (staff[s].ink, juce::AffineTransform::translation (0, tops[s])); for (auto w : staff[s].words) { w.y += tops[s]; out.words.push_back (w); } }
        for (size_t g = 0; g < later.size(); ++g) { clefTimes = crossClefs[laterClefs[g]]; notes (out.ink, nullptr, later[g], [&] (const Head& h, double at) { return tops[(size_t) juce::jmin (h.staff, staves - 1)] + yOf (h, at); }); } crossClefs.clear(); laterClefs.clear();
        out.top = tops.front(); out.bottom = tops.back() + 4; float low = 4; for (float d : staff.back().sky.down) low = juce::jmax (low, d); out.height = tops.back() + low;

        // bar lines, braces, endings
        std::vector<std::pair<int, int>> blocks = sheet.braces; for (int s = 0; s < staves; ++s) { bool in = false; for (const auto& b : sheet.braces) in |= s >= b.first && s <= b.second; if (! in) blocks.push_back ({ s, s }); }
        auto rule = [&] (float at, float w) { for (const auto& b : blocks) box (out.ink, at, tops[(size_t) b.first] - lineWidth / 2, at + w, tops[(size_t) b.second] + 4 + lineWidth / 2); }; auto dots = [&] (float at) { for (float t : tops) for (float d : { 1.5f, 2.5f }) put (out.ink, glyphs::dot, at, t + d); };
        if (staves > 1) box (out.ink, left, out.top, left + 0.16f, out.bottom);
        for (const auto& b : sheet.braces) { const float tall = tops[(size_t) b.second] + 4 - tops[(size_t) b.first]; out.ink.addPath (outline (glyphs::brace), juce::AffineTransform::scale (juce::jmin (4.2f, 1.0f + tall / 5), tall / 4).translated (left - 1.35f, tops[(size_t) b.second] + 4)); }
        for (int m = first; m <= last; ++m)
        {
            const auto& me = sheet.measures[(size_t) m]; const size_t i = (size_t) (m - first); const float e = ends[i]; const bool final = m + 1 == (int) sheet.measures.size();
            if (me.repeatStart) { const float at = starts[i] + (m == first ? prefix (m, true) - 1.5f : 0.0f); if (m == first) rule (at, 0.5f); else rule (at - 0.25f, 0.5f); rule (at + 0.75f, 0.16f); dots (at + 1.1f); }
            if (me.repeatEnd) { dots (e - 1.7f); rule (e - 1.0f, 0.16f); rule (e - 0.5f, 0.5f); } else if (final) { rule (e - 1.0f, 0.16f); rule (e - 0.5f, 0.5f); } else if (me.doubleBar) { rule (e - 0.6f, 0.16f); rule (e - 0.16f, 0.16f); } else rule (e - 0.16f, 0.16f);
            if (me.ending.isNotEmpty() || inEnding)
            {
                const float s0 = starts[i] + 0.2f, e0 = e - 0.3f, h = out.top - 3.4f; if (me.ending.isNotEmpty()) { endingText = me.ending; box (out.ink, s0, h, s0 + 0.14f, h + 1.9f); out.words.push_back ({ s0 + 0.6f, h + 1.7f, 1.9f, endingText + ".", false, -1 }); }
                box (out.ink, s0, h, e0, h + 0.14f); inEnding = ! me.endingStop; if (me.endingStop) box (out.ink, e0 - 0.14f, h, e0, h + 1.9f); lift = juce::jmax (lift, -h);
            }
        }
        if (first > 0) out.words.push_back ({ left + 0.1f, out.top - (sheet.measures[(size_t) first].ending.isNotEmpty() || inEnding ? 3.8f : 1.9f), 1.6f, juce::String (first + 1), false, -1 });
        if (lift > 0) { shift (out, lift); lift = 0; } else if (out.top < 2.2f) shift (out, 2.2f - out.top);
        return out;
    }
    static void shift (System& s, float by) { s.ink.applyTransform (juce::AffineTransform::translation (0, by)); for (auto& w : s.words) w.y += by; s.top += by; s.bottom += by; s.height += by; }

    std::vector<std::vector<std::pair<double, Clef>>> clefTimes; std::vector<std::vector<std::vector<std::pair<double, Clef>>>> crossClefs; std::vector<size_t> laterClefs; float lift = 0;
    float yOf (const Head& h, double at) const { const auto& l = clefTimes[(size_t) juce::jmin (h.staff, (int) clefTimes.size() - 1)]; int bottom = l.front().second.bottom(); for (const auto& c : l) if (c.first <= at) bottom = c.second.bottom(); return 4 - (float) (h.line() - bottom) * 0.5f; }

    void settle (std::vector<Placed>& g)                            // one direction for the stems of a group
    {
        int dir = 0; for (const auto& p : g) if (p.dir != 0 && dir == 0) dir = p.dir;
        if (dir == 0) { float high = 2, low = 2; for (const auto& p : g) for (const auto& h : p.chord->heads) { high = juce::jmin (high, yOf (h, p.chord->at)); low = juce::jmax (low, yOf (h, p.chord->at)); } dir = low - 2 > 2 - high ? 1 : -1; }
        for (auto& p : g) p.dir = dir;
    }

    template <typename Y> void notes (juce::Path& ink, Skyline* sky, std::vector<Placed>& g, Y&& y)
    {
        std::sort (g.begin(), g.end(), [] (const Placed& a, const Placed& b) { return a.x < b.x; });
        for (auto& p : g)
        {   // heads, accidentals, dots, ledger lines
            const auto& c = *p.chord; const float w = c.type <= 0 ? 1.69f : headWidth; const int n = (int) c.heads.size(); bool aside = false; int was = -1000; std::set<int> dotted;
            for (int k = 0; k < n; ++k)
            {
                const auto& h = c.heads[(size_t) (p.dir > 0 ? k : n - 1 - k)]; const float hy = y (h, c.at); const int at = h.line() + h.staff * 1000; aside = std::abs (at - was) == 1 && ! aside; was = at; const float hx = p.x + (aside ? (float) p.dir * (w - stemWidth) : 0);
                using namespace glyphs; put (ink, h.cross ? headX : c.type < 0 ? headBreve : c.type == 0 ? headWhole : c.type == 1 ? headHalf : headBlack, hx, hy);
                const float own = yOf (h, c.at), base = hy - own; for (float l = 5; l <= own + 0.01f; l += 1) box (ink, hx - 0.4f, base + l - 0.08f, hx + w + 0.4f, base + l + 0.08f); for (float l = -1; l >= own - 0.01f; l -= 1) box (ink, hx - 0.4f, base + l - 0.08f, hx + w + 0.4f, base + l + 0.08f);
                if (c.dots > 0) { int place = juce::roundToInt (own * 2); if (place % 2 == 0) --place; if (! dotted.insert (place + h.staff * 1000).second) { place += 2; dotted.insert (place + h.staff * 1000); } for (int d = 0; d < c.dots; ++d) put (ink, dot, p.x + w + (hasSecond (c) && p.dir > 0 ? 1.1f : 0.0f) + 0.4f + 0.7f * (float) d, base + (float) place * 0.5f); }
                if (sky) sky->add (hx, hx + w, hy - 0.6f, hy + 0.6f);
            }
            const float push = hasSecond (c) && p.dir < 0 ? 1.05f : 0.0f; for (const auto& a : accidentals (c)) { const auto& s = accidentalSign (a.first->pitch.alter); const float ax = p.x - push - 0.25f - s.right - (float) a.second * 1.15f, ay = y (*a.first, c.at); put (ink, s, ax, ay); if (sky) sky->add (ax, ax + 1, ay + s.top, ay + s.bottom); }
            if (c.roll && n > 0) { const float hi = y (c.heads.back(), c.at) - 0.6f, lo = y (c.heads.front(), c.at) + 0.6f; juce::Path wave; wave.startNewSubPath (p.x - push - 0.9f, hi); bool l = true; for (float at = hi; at < lo; at += 0.5f, l = ! l) wave.quadraticTo (p.x - push - 0.9f + (l ? -0.35f : 0.35f), at + 0.25f, p.x - push - 0.9f, at + 0.5f); juce::Path fat; juce::PathStrokeType (0.18f).createStrokedPath (fat, wave, {}, 8.0f); ink.addPath (fat); }
        }
        auto edge = [&] (const Placed& p, bool towardsBeam) { float best = 0; bool some = false; for (const auto& h : p.chord->heads) { const float v = y (h, p.chord->at); const bool less = (p.dir > 0) == towardsBeam; if (! some || (less ? v < best : v > best)) { best = v; some = true; } } return best; };
        auto stemX = [] (const Placed& p) { return p.dir > 0 ? p.x + headWidth - stemWidth : p.x; }; auto beamsOf = [] (const Placed& p) { return juce::jmax (0, p.chord->type - 2); };
        if (g.size() < 2)
        {
            auto& p = g.front(); const auto& c = *p.chord; if (c.type <= 0 || c.heads.empty()) { p.tip = edge (p, true) - (float) p.dir * 0.6f; return; }
            const float from = edge (p, false), near = edge (p, true); float tip = near - (float) p.dir * (3.5f + 0.75f * (float) juce::jmax (0, beamsOf (p) - 2)); const float own = near - yOf (p.dir > 0 ? c.heads.back() : c.heads.front(), c.at) + 2; tip = p.dir > 0 ? juce::jmin (tip, own) : juce::jmax (tip, own); p.tip = tip;
            const float sx = stemX (p); box (ink, sx, from - (float) p.dir * 0.15f, sx + stemWidth, tip); if (sky) sky->add (sx, sx + (beamsOf (p) && p.dir > 0 ? 1.1f : 0.1f), juce::jmin (from, tip), juce::jmax (from, tip));
            using namespace glyphs; static const Glyph* const ups[] { &flag8Up, &flag16Up, &flag32Up, &flag64Up }; static const Glyph* const downs[] { &flag8Down, &flag16Down, &flag32Down, &flag64Down }; if (const int b = juce::jmin (4, beamsOf (p)); b > 0) put (ink, *(p.dir > 0 ? ups : downs)[b - 1], sx, tip);
            return;
        }
        const float d = (float) g.front().dir, x0 = stemX (g.front()), x1 = stemX (g.back()), y0 = edge (g.front(), true), y1 = edge (g.back(), true); float slope = juce::jlimit (-1.0f, 1.0f, (y1 - y0) * 0.5f) / juce::jmax (1.0f, x1 - x0);
        for (size_t i = 1; i + 1 < g.size(); ++i) { const float e = edge (g[i], true); if (d > 0 ? e < juce::jmin (y0, y1) - 0.01f : e > juce::jmax (y0, y1) + 0.01f) slope = 0; }
        float at = d > 0 ? 1.0e6f : -1.0e6f; for (const auto& p : g) { const float e = edge (p, true), len = 3.0f + 0.7f * (float) juce::jmax (0, beamsOf (p) - 1), own = e - yOf (d > 0 ? p.chord->heads.back() : p.chord->heads.front(), p.chord->at) + 2, want = (d > 0 ? juce::jmin (e - len, own) : juce::jmax (e + len, own)) - slope * (stemX (p) - x0); at = d > 0 ? juce::jmin (at, want) : juce::jmax (at, want); }
        auto beamY = [&] (float bx) { return at + slope * (bx - x0); };
        for (auto& p : g) { const float sx = stemX (p); p.tip = beamY (sx); box (ink, sx, edge (p, false) - d * 0.15f, sx + stemWidth, p.tip + d * 0.05f); if (sky) sky->add (sx, sx + 0.1f, juce::jmin (edge (p, false), p.tip), juce::jmax (edge (p, false), p.tip)); }
        auto beam = [&] (float a, float b, int level) { const float off = d * beamStep * (float) level - (d < 0 ? beamThick : 0); slant (ink, a, beamY (a) + off, b, beamY (b) + off, beamThick); }; beam (x0, x1 + stemWidth, 0); if (sky) sky->add (x0, x1, juce::jmin (beamY (x0), beamY (x1)), juce::jmax (beamY (x0), beamY (x1)));
        for (int level = 1; level < 5; ++level) for (size_t i = 0; i < g.size();)
        {
            if (beamsOf (g[i]) <= level) { ++i; continue; } size_t to = i; while (to + 1 < g.size() && beamsOf (g[to + 1]) > level) ++to; const float a = stemX (g[i]), b = stemX (g[to]);
            if (to > i) beam (a, b + stemWidth, level); else { const bool back = i + 1 == g.size() || (i > 0 && g[i - 1].chord->dots > 0); if (back) beam (a - 1.0f, a + stemWidth, level); else beam (a, a + 1.0f, level); } i = to + 1;
        }
    }
    static void drawRest (Staff& st, const Chord& c, float x, int dir)
    {
        using namespace glyphs; static const Glyph* const all[] { &restWhole, &restHalf, &restQuarter, &rest8, &rest16, &rest32, &rest64 }; const float off = dir > 0 ? -2.0f : dir < 0 ? 2.0f : 0.0f, y = (c.type == 0 ? 1.0f : 2.0f) + off; const auto& g = *all[juce::jlimit (0, 6, c.type)]; put (st.ink, g, x, y);
        for (int d = 0; d < c.dots; ++d) put (st.ink, dot, x + g.right + 0.35f + 0.7f * (float) d, 1.5f + off); st.sky.add (x, x + g.right, y + g.top, y + g.bottom);
    }
    void drawGrace (Staff& st, const Chord& c, float x)
    {
        float high = 99, low = -99; for (const auto& h : c.heads) { const float y = yOf (h, c.at); high = juce::jmin (high, y); low = juce::jmax (low, y); put (st.ink, glyphs::headBlack, x, y, 0.62f); if (h.accidental) put (st.ink, accidentalSign (h.pitch.alter), x - 0.75f, y, 0.62f); for (float l = 5; l <= y + 0.01f; l += 1) box (st.ink, x - 0.25f, l - 0.07f, x + 1.0f, l + 0.07f); for (float l = -1; l >= y - 0.01f; l -= 1) box (st.ink, x - 0.25f, l - 0.07f, x + 1.0f, l + 0.07f); }
        if (c.heads.empty()) return; const float sx = x + 0.65f, tip = high - 2.3f; box (st.ink, sx, low, sx + 0.09f, tip); if (c.type >= 3) put (st.ink, c.type == 3 ? glyphs::flag8Up : glyphs::flag16Up, sx, tip, 0.62f); if (c.type == 3) line (st.ink, sx - 0.45f, tip + 1.35f, sx + 0.75f, tip + 0.45f, 0.1f); st.sky.add (x, x + 1.2f, tip, low + 0.5f);
    }
    void number (Staff& st, const std::vector<Placed>& v)           // the 3 of a triplet
    {
        const auto& c = *v.front().chord; bool beamed = c.beam >= 0; int dir = 0; for (const auto& p : v) { beamed &= p.chord->beam == c.beam; if (p.dir != 0 && dir == 0) dir = p.dir; } if (dir == 0) dir = 1;
        const float x0 = v.front().x, x1 = v.back().x + headWidth, mid = (x0 + x1) / 2; const bool above = dir > 0; static const Glyph* const signs[] { &glyphs::tup0, &glyphs::tup1, &glyphs::tup2, &glyphs::tup3, &glyphs::tup4, &glyphs::tup5, &glyphs::tup6, &glyphs::tup7, &glyphs::tup8, &glyphs::tup9 };
        const auto n = juce::String (c.in); const float w = 1.1f * (float) n.length(); const float y = beamed ? st.sky.place (mid - w / 2, mid + w / 2, 1.5f, above, 0.3f) : st.sky.place (x0, x1, 1.5f, above, 0.4f);
        for (int i = 0; i < n.length(); ++i) put (st.ink, *signs[n[i] - '0'], mid - w / 2 + 1.1f * (float) i, y);
        if (! beamed && x1 - x0 > w + 1) { const float b = y - 0.75f, t = above ? 0.8f : -0.8f; box (st.ink, x0, b - 0.06f, mid - w / 2 - 0.4f, b + 0.06f); box (st.ink, mid + w / 2 + 0.4f, b - 0.06f, x1, b + 0.06f); box (st.ink, x0, b, x0 + 0.12f, b + t); box (st.ink, x1 - 0.12f, b, x1, b + t); }
    }
    void signs (Staff& st, const Placed& p)                         // staccato and the like, and fingers
    {
        const auto& c = *p.chord; if (c.heads.empty()) return; using namespace glyphs; const float mid = p.x + headWidth / 2;
        for (const auto* g : { c.staccato ? &staccato : nullptr, c.tenuto ? &tenuto : nullptr, c.accent ? &accent : nullptr })
            if (g) { const bool above = p.dir < 0; const float head = yOf (above ? c.heads.back() : c.heads.front(), c.at); float y = above ? juce::jmin (st.sky.over (p.x, p.x + 0.9f), head - 0.6f) : 0; const float tall = g->bottom - g->top;
                if (g != &accent && head > 0.6f && head < 3.4f && ! (c.staccato && c.tenuto)) { y = head + (above ? -1.0f : 1.0f); if (std::abs (y - std::round (y)) < 0.1f) y += above ? -0.5f : 0.5f; put (st.ink, *g, mid - g->right / 2, y + tall / 2); st.sky.add (p.x, p.x + 1, y - 0.3f, y + 0.3f); }
                else put (st.ink, *g, mid - g->right / 2, st.sky.place (p.x, p.x + 0.9f, tall, above, 0.3f)); }
        for (const auto* g : { c.marcato ? &marcato : nullptr, c.mordent ? &mordent : nullptr, c.turn ? &turn : nullptr, c.trill ? &trill : nullptr, c.fermata ? &fermata : nullptr }) if (g) put (st.ink, *g, mid - (g->left + g->right) / 2, st.sky.place (mid - g->right / 2, mid + g->right / 2, g->bottom - g->top, true, 0.4f));
        bool under = false; for (const auto& b : sheet.braces) under |= c.staff == b.second && b.first != b.second; if (under) { for (auto h = c.heads.rbegin(); h != c.heads.rend(); ++h) if (h->finger.isNotEmpty()) st.words.push_back ({ mid, st.sky.place (p.x, p.x + 0.9f, 1.3f, false, 0.4f), 1.7f, h->finger, false, 0 }); }
        else for (const auto& h : c.heads) if (h.finger.isNotEmpty()) st.words.push_back ({ mid, st.sky.place (p.x, p.x + 0.9f, 1.3f, true, 0.4f), 1.7f, h.finger, false, 0 });
    }
    static void slur (Staff& st, float x0, float x1, int dir)
    {
        if (x1 - x0 < 0.8f) return; const bool above = dir < 0; const float d = above ? -1.0f : 1.0f; const float y0 = above ? st.sky.over (x0, x0) - 0.5f : st.sky.under (x0, x0) + 0.5f, y1 = above ? st.sky.over (x1, x1) - 0.5f : st.sky.under (x1, x1) + 0.5f, clear = above ? st.sky.over (x0 + 1, juce::jmax (x0 + 1, x1 - 1)) - 0.5f : st.sky.under (x0 + 1, juce::jmax (x0 + 1, x1 - 1)) + 0.5f;
        const float tall = juce::jlimit (1.0f, 3.2f, (x1 - x0) * 0.09f + 0.7f); float c = (clear - 0.125f * (y0 + y1)) / 0.75f; c = above ? juce::jmin (c, juce::jmin (y0, y1) - tall) : juce::jmax (c, juce::jmax (y0, y1) + tall); bow (st.ink, x0, y0, x1, y1, c, -d * 0.3f); const float reach = 0.125f * (y0 + y1) + 0.75f * c;
        const int n = juce::jmax (2, (int) (x1 - x0)); for (int i = 0; i <= n; ++i) { const float t = (float) i / (float) n, u = 1 - t, y = u * u * u * y0 + 3 * u * t * c + t * t * t * y1; const float at = x0 + (x1 - x0) * t; st.sky.add (at, at, above ? y : 4.0f, above ? 0.0f : y); } juce::ignoreUnused (reach);
    }

    // ---- words, dynamics, pedals
    void writeMarks (std::vector<Staff>& staff, std::vector<Later>& marks, float left, float right)
    {
        auto of = [&] (Mark::Kind k, auto&& what) { for (auto& m : marks) if (m.mark.kind == k) what (m, staff[(size_t) m.staff]); };
        std::map<int, float> lyricLine; for (const auto& m : marks) if (m.mark.kind == Mark::words && m.mark.text.startsWithChar ('\1')) { const float w = wide (m.mark.text, 1.9f); lyricLine[m.staff] = juce::jmax (lyricLine[m.staff], staff[(size_t) m.staff].sky.under (m.x0 - w / 2, m.x0 + w / 2) + 2.0f); }
        of (Mark::words, [&] (Later& m, Staff& st) { if (! m.mark.text.startsWithChar ('\1')) return; const float w = wide (m.mark.text, 1.9f), y = lyricLine[m.staff]; st.words.push_back ({ m.x0, y, 1.9f, m.mark.text.substring (1), false, 0 }); st.sky.add (m.x0 - w / 2, m.x0 + w / 2, 0, y + 0.4f); });
        auto pin = [&] (float x0, float x1, const Mark& from, bool opens, bool closes) { if (x1 - x0 < 1) return; auto& st = staff[(size_t) from.staff]; const float y = st.sky.place (x0, x1, 1.2f, false) - 0.6f, a = from.value > 0 ? 0.0f : 0.6f, b = 0.6f - a; juce::ignoreUnused (opens, closes); line (st.ink, x0, y - a, x1, y - b, 0.13f); line (st.ink, x0, y + a, x1, y + b, 0.13f); };
        auto eight = [&] (float x0, float x1, const Mark& from) { if (x1 - x0 < 1) return; auto& st = staff[(size_t) from.staff]; const bool above = from.value > 0; const float y = st.sky.place (x0, x1, 1.5f, above); st.words.push_back ({ x0, y, 1.9f, above ? "8va" : "8vb", false, -1 }); for (float at = x0 + 3; at < x1 - 0.5f; at += 1.2f) box (st.ink, at, y - 0.75f, juce::jmin (x1, at + 0.7f), y - 0.62f); };
        of (Mark::dynamic, [&] (Later& m, Staff& st)
        {
            float w = 0; auto letter = [] (juce::juce_wchar c) -> std::pair<const Glyph*, float> { using namespace glyphs; switch (c) { case 'p': return { &dynP, 1.45f }; case 'm': return { &dynM, 1.8f }; case 'f': return { &dynF, 1.1f }; case 'r': return { &dynR, 1.0f }; case 's': return { &dynS, 0.85f }; case 'z': return { &dynZ, 1.0f }; default: return { nullptr, 0.0f }; } };
            for (int i = 0; i < m.mark.text.length(); ++i) w += letter (m.mark.text[i]).second; float x = m.x0 - 0.3f; const float y = st.sky.place (x, x + w, 1.8f, m.mark.above) - 0.45f; for (int i = 0; i < m.mark.text.length(); ++i) if (const auto l = letter (m.mark.text[i]); l.first) { put (st.ink, *l.first, x, y); x += l.second; }
        });
        for (auto& m : marks)
        {
            if (m.mark.kind == Mark::hairpin) hairpins[m.staff] = { m.x0, m.mark }; if (m.mark.kind == Mark::hairpinEnd) if (const auto f = hairpins.find (m.staff); f != hairpins.end()) { pin (f->second.x, m.x0, f->second.mark, false, false); hairpins.erase (f); }
            if (m.mark.kind == Mark::octave) octaves[m.staff] = { m.x0, m.mark }; if (m.mark.kind == Mark::octaveEnd) if (const auto f = octaves.find (m.staff); f != octaves.end()) { eight (f->second.x, m.x0, f->second.mark); octaves.erase (f); }
        }
        for (auto& h : hairpins) { pin (h.second.x, right, h.second.mark, false, false); h.second.x = left + 5; } for (auto& o : octaves) { eight (o.second.x, right, o.second.mark); o.second.x = left + 5; }
        of (Mark::pedal, [] (Later& m, Staff& st) { put (st.ink, glyphs::pedalDown, m.x0 - 0.5f, st.sky.place (m.x0 - 0.5f, m.x0 + 2.4f, 1.6f, false), 0.7f); }); of (Mark::pedalEnd, [] (Later& m, Staff& st) { put (st.ink, glyphs::pedalUp, m.x0 - 1.0f, st.sky.place (m.x0 - 1.0f, m.x0 + 0.3f, 1.3f, false), 0.7f); });
        of (Mark::words, [&] (Later& m, Staff& st) { if (m.mark.text.startsWithChar ('\1')) return; const float w = wide (m.mark.text, 2.0f); st.words.push_back ({ m.x0, st.sky.place (m.x0, m.x0 + w, 1.7f, m.mark.above) - 0.3f, 2.0f, m.mark.text, false, -1 }); });
        of (Mark::harmony, [&] (Later& m, Staff& st) { const float w = wide (m.mark.text, 2.3f); st.words.push_back ({ m.x0, st.sky.place (m.x0, m.x0 + w, 1.9f, true, 0.8f), 2.3f, m.mark.text, false, -1 }); });
        for (auto k : { Mark::segno, Mark::coda }) of (k, [&] (Later& m, Staff& st) { put (st.ink, k == Mark::segno ? glyphs::segno : glyphs::coda, m.x0, st.sky.place (m.x0, m.x0 + 2, 2.4f, true), 0.7f); });
        of (Mark::tempo, [&] (Later& m, Staff& st)
        {
            const auto n = "= " + juce::String (juce::roundToInt (m.mark.value)); const float words = m.mark.text.isEmpty() ? 0 : wide (m.mark.text, 2.3f) + 1.2f, all = words + (m.mark.value > 0 ? 1.4f + wide (n, 2.0f) : 0); const float y = st.sky.place (m.x0, m.x0 + all, 2.2f, true, 0.8f);
            if (words > 0) st.words.push_back ({ m.x0, y, 2.3f, m.mark.text, true, -1 }); if (m.mark.value > 0) { const float x = m.x0 + words; put (st.ink, glyphs::headBlack, x, y - 0.4f, 0.7f); box (st.ink, x + 0.74f, y - 0.5f, x + 0.83f, y - 2.5f); st.words.push_back ({ x + 1.4f, y, 2.0f, n, false, -1 }); }
        });
    }
};
}

Engraving engrave (const Sheet& s, float width) { return Engraver (s, juce::jmax (40.0f, width)).run(); }
}
