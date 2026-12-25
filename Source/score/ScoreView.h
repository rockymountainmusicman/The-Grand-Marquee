#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Sheet.h"

namespace score
{
// The engraver: puts a Sheet on systems of a given width. Everything is measured in staff spaces, the distance between two staff lines.
struct Word { float x = 0, y = 0, size = 2; juce::String text; bool title = false; int side = 0; };                 // y is the baseline. side -1: starts at x, 0: centred, 1: ends at x
struct Slot { int measure = 0; double at = 0; float x = 0; };
struct System { int first = 0, last = 0; float y = 0, height = 0, top = 0, bottom = 0; juce::Path ink; std::vector<Word> words; std::vector<Slot> slots; float right = 0; };      // top and bottom: of its staves

struct Engraving { std::vector<System> systems; float width = 0, height = 0; };
Engraving engrave (const Sheet&, float width);

// A page of sheet music that follows the playing. The page is drawn once and kept, so following costs next to nothing.
class ScoreView final : public juce::Component, public juce::SettableTooltipClient, private juce::ScrollBar::Listener
{
public:
    struct Colours { juce::Colour ink, paper, mark, bar; };
    ScoreView (juce::Typeface::Ptr title, juce::Typeface::Ptr label, Colours);

    void setSheet (std::shared_ptr<const Sheet>, bool stayHere = false);
    void setPlace (double beat, bool playing);                      // where the song is, in quarter notes
    void setSpace (float pixels);                                   // the distance between two staff lines
    float getSpace() const { return space; }
    std::function<void (double beat)> onSeek;                       // a click on the music
    std::function<void (float)> onZoom;                             // Ctrl and the mouse wheel: closer above 0
    bool key (const juce::KeyPress&);

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    const Engraving& engravingForTests() const { return page; }
    juce::Rectangle<int> bandForTests() const { return band.getBounds(); }

private:
    struct Paper final : juce::Component { ScoreView* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintPage (g); } };
    struct Band final : juce::Component { juce::Colour colour; void paint (juce::Graphics& g) override { g.fillAll (colour); } };
    void paintPage (juce::Graphics&);
    void layOut();
    void scrollTo (float newTop);
    void placeBand();
    int systemOf (int measure) const;
    void scrollBarMoved (juce::ScrollBar*, double start) override { scrollTo ((float) start); }

    juce::Typeface::Ptr title, label; Colours colours; std::shared_ptr<const Sheet> sheet; Engraving page; Paper paper; Band band; juce::ScrollBar bar { true };
    float space = 7, top = 0; double place = 0; bool playing = false; int shownSystem = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScoreView)
};
}
