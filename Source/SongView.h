#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "score/ScoreView.h"

// The song as the paper roll of a player piano: every note is a slot cut in the paper. Opens and saves MIDI files, and lets you move,
// stretch, add and remove notes. The processor keeps the song; this holds a copy to work on.
namespace marquee
{
struct Fonts;

// take hold of this and drop it on a track in the DAW: it carries the song as a MIDI file
class Handle final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Handle (const Fonts& f) : fonts (f) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    std::function<void()> onDrag;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { going = false; }
    void mouseDrag (const juce::MouseEvent& e) override { if (! going && e.getDistanceFromDragStart() > 6) { going = true; if (onDrag) onDrag(); } }
    void enablementChanged() override { repaint(); }
private:
    const Fonts& fonts; bool going = false;
};

class SongView final : public juce::Component, public juce::SettableTooltipClient, private juce::ScrollBar::Listener
{
public:
    SongView (MarqueeProcessor&, const Fonts&);

    std::function<void()> onClose, onHeight;                        // the window decides what these do
    void move();                                                    // follows the playing (called by the window's timer)
    void openFile (const juce::File&);                              // also for a file dropped on the window
    static bool isMidi (const juce::String& path) { return juce::File (path).hasFileExtension ("mid;midi;kar;smf"); }
    static bool opens (const juce::String& path) { return isMidi (path) || score::MusicXml::isScore (path); }
    void showScore (bool);                                          // sheet music in place of the paper with the notes
    score::ScoreView& getScoreForTests() { return music; }
    void setTall (bool);
    bool ours() const { return processor.wrapperType == juce::AudioProcessor::wrapperType_Standalone; }      // our own window, without a DAW
    bool spaceBar();                                                // plays or stops. false: not for us
    static juce::File carried();                                    // where a song waits while it is dragged out
    juce::File carry();                                             // puts it there
    juce::Rectangle<float> paperForTests() const { return paper(); }
    juce::Point<float> spotForTests (double beat, int key) const { return { xOf (beat), yOf (key) + high * 0.5f }; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Doing { nothing, marking, moving, stretching };
    juce::Rectangle<float> paper() const;                           // where the notes are, without the ruler and the key names
    float xOf (double beat) const { return paper().getX() + (float) ((beat - left) * wide); }
    float yOf (int key) const { return paper().getY() + (float) (top - key) * high; }
    double beatAt (float x) const { return left + (x - paper().getX()) / wide; }
    int keyAt (float y) const { return juce::jlimit (0, 127, top - (int) std::floor ((y - paper().getY()) / high)); }
    juce::Rectangle<float> slot (const Note& n) const { return { xOf (n.at), yOf (n.key), juce::jmax (4.0f, (float) (n.length * wide)), high }; }
    int noteAt (juce::Point<float>) const;
    double step() const;                                            // the grid, in quarter notes. 0: off
    double toGrid (double beat) const { const double s = step(); return s > 0 ? std::round (beat / s) * s : beat; }
    int rows() const { return juce::jmax (1, (int) (paper().getHeight() / high)); }
    bool anySelected() const { return std::find (chosen.begin(), chosen.end(), true) != chosen.end(); }

    void fetch();                                                   // fetch the song from the processor
    void fit();                                                     // show all of its keys, from the start
    void keep (Song before);                                        // an edit is done: remember how it was, and play the new one
    void undo (bool forward);
    void remove();
    void nudge (double beats, int keys);
    void tidyUp();                                                  // puts the chosen notes, or all of them, on the grid
    void replace (Song);                                            // another song in its place. Undo brings the old one back
    void showSettings();
    void showTouch();
    void sound (int key, float touch);                              // hear the note you hold. key -1: let go
    void look (double newLeft, int newTop);
    void zoom (double factor, float aroundX);
    void open(); void save(); void dragOut(); void trouble (const juce::String&);
    void scrollBarMoved (juce::ScrollBar*, double start) override { left = start; repaint(); }

    MarqueeProcessor& processor; const Fonts& fonts;
    Song song, before; std::vector<bool> chosen; std::vector<Song> undos, redos; std::vector<double> lines; int version = -1;
    double left = 0, wide = 40; float high = 7; int top = 84; bool tall = false;
    Doing doing = Doing::nothing; int held = -1, sounding = -1; juce::Point<float> from; juce::Rectangle<float> mark; float shownAt = -1; bool playing = false; double touchFrom = 0;
    juce::TextButton play { "Play" }, back { "Undo" }, moonlight { "Moonlight" }, load { "Open MIDI" }, store { "Save MIDI" }, height { "Taller" }, close { "Close" }, closer { "+" }, farther { "-" }, rec { "Record" }, fresh { "New" }, tidy { "Tidy" }, click { "Click" }, sync { "DAW Sync" };
    Handle handle; juce::ComboBox grid, beat; juce::Slider tempo, loud, swing; std::vector<Note> take; bool wasRecording = false; juce::Slider touch; juce::ScrollBar bar { false };
    juce::TextButton sheet { "Score" }; score::ScoreView music; bool scoreShown = false; int sheetVersion = -1; juce::String shownTitle; void showMusic(); double led = 0;      // the DAW's tempo, while it leads
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SongView)
};
}
