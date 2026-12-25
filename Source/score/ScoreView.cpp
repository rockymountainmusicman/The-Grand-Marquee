#include "ScoreView.h"

namespace score
{
ScoreView::ScoreView (juce::Typeface::Ptr t, juce::Typeface::Ptr l, Colours c) : title (std::move (t)), label (std::move (l)), colours (c)
{
    setTitle ("Sheet music"); paper.owner = this; paper.setBufferedToImage (true); paper.setInterceptsMouseClicks (false, false); band.setInterceptsMouseClicks (false, false); band.colour = c.mark.withAlpha (0.38f);
    addAndMakeVisible (paper); addChildComponent (band); bar.setAutoHide (false); bar.addListener (this); bar.setColour (juce::ScrollBar::thumbColourId, c.bar); bar.setColour (juce::ScrollBar::trackColourId, c.ink.withAlpha (0.15f)); addAndMakeVisible (bar);
}
void ScoreView::setSheet (std::shared_ptr<const Sheet> s, bool stay) { const float was = top; sheet = std::move (s); shownSystem = -1; if (! stay) top = 0; layOut(); if (stay) scrollTo (was); }
void ScoreView::setSpace (float pixels) { pixels = juce::jlimit (4.0f, 14.0f, pixels); if (juce::approximatelyEqual (pixels, space)) return; const float at = page.height > 0 ? top / (page.height * space) : 0; space = pixels; layOut(); scrollTo (at * page.height * space); }
void ScoreView::layOut() { page = sheet != nullptr && paper.getWidth() > 0 ? engrave (*sheet, (float) paper.getWidth() / space) : Engraving(); scrollTo (top); paper.repaint(); }
void ScoreView::resized()
{
    auto r = getLocalBounds(); bar.setBounds (r.removeFromRight (14)); const bool wider = r.getWidth() != paper.getWidth(); paper.setBounds (r); if (wider) layOut(); else scrollTo (top); shownSystem = -1; placeBand();
}
void ScoreView::scrollTo (float to)
{
    const float all = page.height * space, seen = (float) getHeight(); to = std::round (juce::jlimit (0.0f, juce::jmax (0.0f, all - seen), to)); const bool moved = ! juce::approximatelyEqual (to, top); top = to;
    bar.setRangeLimits (0, juce::jmax (seen, all), juce::dontSendNotification); bar.setCurrentRange (top, seen, juce::dontSendNotification); if (moved) paper.repaint(); placeBand();
}
int ScoreView::systemOf (int m) const { for (size_t i = 0; i < page.systems.size(); ++i) if (m >= page.systems[i].first && m <= page.systems[i].last) return (int) i; return -1; }

void ScoreView::setPlace (double beat, bool isPlaying)
{
    if (juce::approximatelyEqual (beat, place) && isPlaying == playing) return; const bool started = isPlaying && ! playing; place = beat; playing = isPlaying; if (started) shownSystem = -1;
    if (sheet == nullptr || sheet->order.empty()) return; const int now = systemOf (sheet->order[sheet->visitAt (beat)].measure);
    if (playing && now >= 0 && now != shownSystem)
    {   // turn the page early enough that the next line is in sight
        shownSystem = now; const auto& a = page.systems[(size_t) now]; const auto& next = page.systems[juce::jmin ((size_t) now + 1, page.systems.size() - 1)];
        if (a.y * space < top || (next.y + next.height) * space > top + (float) getHeight()) scrollTo ((a.y - (now == 0 ? 6.0f : 1.6f)) * space);
    }
    placeBand();
}
void ScoreView::placeBand()
{
    juce::Rectangle<int> r;
    if (sheet != nullptr && ! sheet->order.empty() && ! page.systems.empty())
    {
        const auto& v = sheet->order[sheet->visitAt (place)]; const double at = place - v.beat;
        if (const int n = systemOf (v.measure); n >= 0)
        {
            const auto& s = page.systems[(size_t) n]; float x = -1; for (const auto& k : s.slots) if (k.measure == v.measure && (k.at <= at + 0.02 || x < 0)) x = k.x;
            if (x >= 0) r = juce::Rectangle<float> ((x - 0.45f) * space, (s.y + s.top - 1.5f) * space - top, 2.1f * space, (s.bottom - s.top + 3) * space).toNearestInt().getIntersection (paper.getBounds());
        }
    }
    band.setVisible (! r.isEmpty()); if (r != band.getBounds()) band.setBounds (r);
}

void ScoreView::mouseDown (const juce::MouseEvent& e)
{
    if (getParentComponent() != nullptr) getParentComponent()->grabKeyboardFocus(); if (sheet == nullptr) return; const float x = (float) e.x / space, y = ((float) e.y + top) / space;
    for (const auto& s : page.systems) if (y >= s.y - 1.5f && y <= s.y + s.height + 1.5f && ! s.slots.empty())
    {
        const auto* best = &s.slots.front(); for (const auto& k : s.slots) if (std::abs (k.x + 0.6f - x) < std::abs (best->x + 0.6f - x)) best = &k;
        const Visit* visit = nullptr; for (const auto& v : sheet->order) if (v.measure == best->measure && (visit == nullptr || (playing && v.beat <= place))) visit = &v;       // in a repeat: the time round that is playing
        if (visit != nullptr && onSeek) onSeek (visit->beat + best->at); return;
    }
}
void ScoreView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { if (e.mods.isCommandDown()) { if (onZoom) onZoom (w.deltaY); } else scrollTo (top - w.deltaY * 340); }
bool ScoreView::key (const juce::KeyPress& k)
{
    using K = juce::KeyPress; const float whole = (float) getHeight() * 0.85f;
    if (k.isKeyCode (K::pageDownKey)) scrollTo (top + whole); else if (k.isKeyCode (K::pageUpKey)) scrollTo (top - whole); else if (k.isKeyCode (K::downKey)) scrollTo (top + 60); else if (k.isKeyCode (K::upKey)) scrollTo (top - 60); else if (k.isKeyCode (K::homeKey)) scrollTo (0); else if (k.isKeyCode (K::endKey)) scrollTo (1.0e9f); else return false; return true;
}

void ScoreView::paint (juce::Graphics& g) { g.fillAll (colours.paper); }
void ScoreView::paintPage (juce::Graphics& g)
{
    g.fillAll (colours.paper); const auto clip = g.getClipBounds().toFloat();
    if (sheet == nullptr || sheet->measures.empty()) return;
    for (const auto& s : page.systems)
    {
        const float y = s.y * space - top; if (y - 9 * space > clip.getBottom() || y + (s.height + 6) * space < clip.getY()) continue;
        g.setColour (colours.ink); g.fillPath (s.ink, juce::AffineTransform::scale (space).translated (0, y));
        for (const auto& w : s.words)
        {
            const float size = w.size * space; g.setFont (juce::Font (juce::FontOptions (w.title ? title : label).withHeight (size))); const juce::Rectangle<float> r (w.side < 0 ? w.x * space : w.side > 0 ? 0 : w.x * space - 2000, y + w.y * space - size * 0.8f, w.side > 0 ? w.x * space : 4000, size); g.drawText (w.text, r, w.side < 0 ? juce::Justification::centredLeft : w.side > 0 ? juce::Justification::centredRight : juce::Justification::centred, false);
        }
    }
}
}
