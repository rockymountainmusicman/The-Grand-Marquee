#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "UserPresets.h"
#include "SongView.h"
#include "SpaceBar.h"

// The face of The Grand Marquee: the front of a 1930s picture palace at night. The name is up in lights, and every bulb that flares
// around it is a grain of sound that was just thrown. The rest stands still, so the picture costs the computer next to nothing.
// All drawn in code.
namespace marquee
{
struct Fonts
{
    juce::Typeface::Ptr title, caps, label;
    Fonts();
    static juce::Font of (const juce::Typeface::Ptr& t, float h) { return juce::Font (juce::FontOptions (t).withHeight (h)); }
};

struct Look final : public juce::LookAndFeel_V4
{
    explicit Look (const Fonts&);
    juce::Font getComboBoxFont (juce::ComboBox&) override               { return Fonts::of (fonts.label, 16.5f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override      { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getLabelFont (juce::Label&) override                     { return Fonts::of (fonts.label, 16.0f); }
    juce::Font getPopupMenuFont() override                              { return Fonts::of (fonts.label, 17.0f); }
    const Fonts& fonts;
};

class Knob final : public juce::Slider
{
public:
    Knob (const juce::String& name, const juce::String& help, float diameter, const Fonts&);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseEnter (const juce::MouseEvent& e) override { over = true;  repaint(); juce::Slider::mouseEnter (e); }
    void mouseExit (const juce::MouseEvent& e) override  { over = false; repaint(); juce::Slider::mouseExit (e); }
    void placeAt (float cx, float cy);
private:
    juce::Point<float> centre() const { return { (float) getWidth() * 0.5f, d * 0.5f + 9.0f }; }
    const float d; const Fonts& fonts; bool over = false;
};

// The bulbs around the sign. Only a bulb that changes is painted again
class Bulbs final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Bulbs();
    void paint (juce::Graphics&) override;
    void add (const Light&);
    void strike (int key);                                          // a key went down: a small flare where it sits
    void move (float seconds);
    static constexpr float boardX = 38, boardY = 36, boardW = 500, boardH = 128;       // the lit board inside the bulbs
private:
    struct Bulb { juce::Point<float> at; float glow = 0, shown = 0; bool second = false; };
    std::vector<Bulb> bulbs; int outer = 0;
    int nearest (float round, bool outside) const;
    void flare (int bulb, float strength, bool second);
};

// Transpose, on the rail over the keys: one semitone a click, and a double-click on the number goes back to 0
class TransposeBox final : public juce::Component
{
public:
    TransposeBox (juce::RangedAudioParameter&, const Fonts&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void step (int by);
    juce::String words() const { return (value > 0 ? "+" : "") + juce::String (value); }
private:
    struct Number final : juce::Component, juce::SettableTooltipClient { TransposeBox* owner = nullptr; void paint (juce::Graphics&) override; void mouseDoubleClick (const juce::MouseEvent&) override { owner->attachment.setValueAsCompleteGesture (0); } };
    const Fonts& fonts; int value = 0; Number number; juce::TextButton down { "-" }, up { "+" }; juce::ParameterAttachment attachment;
};

// All 88 keys, to play with the mouse
class Keys final : public juce::MidiKeyboardComponent, public juce::SettableTooltipClient
{
public:
    explicit Keys (juce::MidiKeyboardState&);
    void drawWhiteNote (int, juce::Graphics&, juce::Rectangle<float>, bool down, bool over, juce::Colour, juce::Colour) override;
    void drawBlackNote (int, juce::Graphics&, juce::Rectangle<float>, bool down, bool over, juce::Colour) override;
};
}

class MarqueeEditor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MarqueeEditor (MarqueeProcessor&);
    ~MarqueeEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void step (float seconds);                                      // moves the picture on (the timer does this, and the tests)
    void showSong (bool shown, bool tall = false);                  // the paper roll, in front of the sign
    marquee::SongView& getSongView() { return roll; }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() == 1 && marquee::SongView::opens (f[0]) && ! juce::File (f[0]).isAChildOf (marquee::SongView::carried()); }
    void filesDropped (const juce::StringArray& f, int, int) override { if (isInterestedInFileDrag (f)) { showSong (true, rollTall); roll.openFile (juce::File (f[0])); } }
    bool keyPressed (const juce::KeyPress&) override;
    void parentHierarchyChanged() override;
    SpaceBar& getSpaceForTests() { return space; }
    static constexpr int baseW = 1100, baseH = 798;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    void timerCallback() override { step (1.0f / 30.0f); }
    float get (const char* id) const { return processor.apvts.getRawParameterValue (id)->load(); }
    void paintBack (juce::Graphics&);
    void paintPoster (juce::Graphics&, juce::Rectangle<float>, int slot);
    void paintTheater (juce::Graphics&);
    struct Back final : juce::Component { MarqueeEditor* owner = nullptr; void paint (juce::Graphics& g) override { owner->paintBack (g); } };

    MarqueeProcessor& processor;
    marquee::Fonts fonts;                // before everything that draws with them
    marquee::Look look { fonts };
    juce::Component content; Back back; juce::Path emblem;
    std::unique_ptr<ufx::PresetBar> presets;
    marquee::Bulbs bulbs;
    juce::OwnedArray<marquee::Knob> knobs;
    juce::TextButton player { "Play" }, midiFile { "MIDI" };
    marquee::SongView roll { processor, fonts }; bool rollTall = false;
    juce::ComboBox boards[2], pattern, harmony, timing;
    marquee::Keys keys; std::unique_ptr<marquee::TransposeBox> transpose;
    std::vector<std::unique_ptr<SA>> attachments; std::vector<std::unique_ptr<CA>> boxAttachments;
    int shown[2] { -1, -1 }; bool both = false; std::array<bool, 128> down {};
    SpaceBar space;
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarqueeEditor)
};
