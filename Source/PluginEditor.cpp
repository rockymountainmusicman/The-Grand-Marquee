#include "PluginEditor.h"
#include "Fonts.h"
#include "Emblem.h"

namespace marquee
{
namespace
{
    using P = juce::Point<float>;
    const juce::Colour ink (0xff211a17), red (0xffa92c22), redDark (0xff7d1e19), cream (0xfff5ead0), paper (0xffe6d8b6), gold (0xffe8ac3a), butter (0xfff8dc8c), caramel (0xffc77a2c), night (0xff1f3a40), teal (0xff2f6a6a);
    constexpr float sweep = 2.35f;
    P turned (P c, float angle, float r) { return { c.x + std::sin (angle) * r, c.y - std::cos (angle) * r }; }

    void cutLine (juce::Graphics& g, P a, P b, float w)      // a hand-cut line, pointed at the ends
    {
        const auto d = b - a; const float len = std::max (0.01f, d.getDistanceFromOrigin());
        const P n (-d.y / len * w * 0.5f, d.x / len * w * 0.5f), mid = a + d * 0.5f;
        juce::Path p; p.startNewSubPath (a); p.quadraticTo (mid + n * 2.0f, b); p.quadraticTo (mid - n * 2.0f, a); p.closeSubPath(); g.fillPath (p);
    }
    void grain (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, int seed, int count)
    {
        juce::Random q (seed); g.setColour (c);
        for (int i = 0; i < count; ++i) { const float w = 20 + q.nextFloat() * 70, x = r.getX() + q.nextFloat() * std::max (1.0f, r.getWidth() - w), y = r.getY() + 3 + q.nextFloat() * (r.getHeight() - 6); cutLine (g, { x, y }, { x + w, y }, 1.4f); }
    }
    void sign (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour fill, int seed)
    {
        g.setColour (ink); g.fillRoundedRectangle (r.translated (2, 4), 9); g.setColour (fill); g.fillRoundedRectangle (r, 9);
        grain (g, r, ink.withAlpha (0.12f), seed, (int) (r.getWidth() * r.getHeight() / 1700)); g.setColour (ink); g.drawRoundedRectangle (r, 9, 2.6f);
        g.setColour (cream.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (5), 6, 1.1f);
    }
    // a concert grand from the hall, its lid up; box is about 190 by 118
    void drawGrand (juce::Graphics& g, P o, juce::Colour wood, juce::Colour inside, float longer)
    {
        auto at = [&] (float x, float y) { return P (o.x + (x > 60 ? 60 + (x - 60) * longer : x), o.y + y); };
        g.setColour (ink); for (float x : { 26.0f, 112.0f, 160.0f }) { juce::Path leg; leg.addQuadrilateral (at (x, 78).x, o.y + 78, at (x, 78).x + 11, o.y + 78, at (x, 0).x + 8, o.y + 110, at (x, 0).x + 3, o.y + 110); g.fillPath (leg); g.fillEllipse (at (x, 0).x + 2, o.y + 108, 7, 7); }
        g.fillRect (o.x + 55, o.y + 78, 3.0f, 30.0f); g.fillRect (o.x + 65, o.y + 78, 3.0f, 30.0f); g.fillRect (o.x + 48, o.y + 106, 27.0f, 4.0f);
        juce::Path harp; harp.startNewSubPath (at (36, 60)); harp.lineTo (at (50, 14)); harp.quadraticTo (at (120, 10), at (174, 52)); harp.lineTo (at (174, 60)); harp.closeSubPath();
        g.setColour (inside); g.fillPath (harp); { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (harp); g.setColour (ink.withAlpha (0.6f)); for (int i = 0; i < 15; ++i) g.drawLine ({ at (44 + (float) i * 9, 62), at (56 + (float) i * 7.5f, 10) }, 1.1f); }
        juce::Path lid; lid.startNewSubPath (at (34, 58)); lid.lineTo (at (52, 0)); lid.quadraticTo (at (74, -6), at (112, 4)); lid.quadraticTo (at (166, 20), at (178, 52)); lid.quadraticTo (at (134, 20), at (56, 14)); lid.lineTo (at (40, 58)); lid.closeSubPath();
        g.setColour (wood.brighter (0.25f)); g.fillPath (lid); g.setColour (ink); g.strokePath (lid, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved)); g.setColour (gold); g.drawLine ({ at (126, 60), at (118, 16) }, 2.6f);
        juce::Path rim; rim.startNewSubPath (at (10, 58)); rim.lineTo (at (170, 58)); rim.quadraticTo (at (181, 59), at (178, 70)); rim.quadraticTo (at (176, 82), at (162, 82)); rim.lineTo (at (10, 82)); rim.closeSubPath();
        g.setColour (wood); g.fillPath (rim); { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (rim); g.setColour (ink.withAlpha (0.75f)); for (int i = 0; i < 6; ++i) cutLine (g, at (182, 66 + (float) i * 3), at (120 - (float) i * 13, 66 + (float) i * 3), 1.8f); g.setColour (cream.withAlpha (0.5f)); cutLine (g, at (40, 63), at (120, 63), 2.0f); }
        g.setColour (ink); g.strokePath (rim, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved));
        const juce::Rectangle<float> bed (o.x, o.y + 62, 34, 20); g.setColour (wood); g.fillRoundedRectangle (bed, 3); g.setColour (ink); g.drawRoundedRectangle (bed, 3, 2.4f); g.setColour (cream); g.fillRect (o.x + 3, o.y + 65, 28.0f, 5.0f); g.setColour (ink); for (int i = 0; i < 6; ++i) g.fillRect (o.x + 6 + (float) i * 4.3f, o.y + 65, 2.0f, 3.2f);
    }
    // the tall old upright from the parlor
    void drawUpright (juce::Graphics& g, P o, juce::Colour wood)
    {
        const juce::Rectangle<float> body (o.x + 24, o.y - 2, 142, 108); g.setColour (wood); g.fillRect (body); grain (g, body, ink.withAlpha (0.35f), 5, 30); g.setColour (ink); g.drawRect (body, 2.8f);
        g.setColour (wood.brighter (0.2f)); g.fillRect (o.x + 18, o.y - 8, 154.0f, 8.0f); g.setColour (ink); g.drawRect (o.x + 18, o.y - 8, 154.0f, 8.0f, 2.4f);
        for (int i = 0; i < 3; ++i) { const juce::Rectangle<float> p (o.x + 32 + (float) i * 43.5f, o.y + 6, 39, 36); g.setColour (wood.darker (0.35f)); g.fillRoundedRectangle (p, 3); g.setColour (gold); g.drawRoundedRectangle (p.reduced (3), 2, 1.3f); g.setColour (ink); g.drawRoundedRectangle (p, 3, 1.6f); if (i == 1) { g.setColour (cream); g.fillRect (p.reduced (9, 6)); g.setColour (ink); for (int q = 0; q < 5; ++q) g.fillRect (p.getX() + 12, p.getY() + 10 + (float) q * 3.4f, 15.0f, 1.0f); } }
        for (float x : { 27.0f, 157.0f }) { g.setColour (gold); g.fillRect (o.x + x, o.y + 24, 7.0f, 3.0f); g.setColour (cream); g.fillRect (o.x + x + 2, o.y + 12, 3.0f, 12.0f); g.setColour (gold); g.fillEllipse (o.x + x + 1.4f, o.y + 6, 4.2f, 6.5f); }
        const juce::Rectangle<float> bed (o.x + 12, o.y + 48, 166, 17); g.setColour (wood.brighter (0.1f)); g.fillRoundedRectangle (bed, 3); g.setColour (ink); g.drawRoundedRectangle (bed, 3, 2.4f); g.setColour (cream); g.fillRect (o.x + 20, o.y + 51, 150.0f, 8.5f); g.setColour (ink);
        for (int i = 1; i < 30; ++i) g.fillRect (o.x + 20 + (float) i * 5, o.y + 51, 0.8f, 8.5f); for (int i = 0; i < 29; ++i) if (const int q = i % 7; q != 2 && q != 6) g.fillRect (o.x + 23.4f + (float) i * 5, o.y + 51, 3.0f, 5.2f);
        for (float x : { 16.0f, 164.0f }) g.fillRect (o.x + x, o.y + 65, 9.0f, 44.0f); g.setColour (gold); for (int i = 0; i < 2; ++i) g.fillRoundedRectangle (o.x + 84 + (float) i * 14, o.y + 100, 8, 4, 2);
    }
    void drawPiano (juce::Graphics& g, P o, int which)
    {
        if (pianos()[(size_t) which].upright) { drawUpright (g, o, juce::Colour (0xff84502c)); return; }
        static const juce::Colour wood[] { juce::Colour (0xff3a322e), juce::Colour (0xff2b2422), juce::Colour (0xff6e2f22), juce::Colour (0xff57707a) }, inside[] { gold, juce::Colour (0xffd49a3a), gold, juce::Colour (0xffd9dcd6) };
        static constexpr float longer[] { 0.92f, 1.0f, 1.04f, 1.0f }; drawGrand (g, o, wood[which], inside[which], longer[which]);
    }
}

Fonts::Fonts()
{
    using namespace fontdata;
    title = juce::Typeface::createSystemTypefaceFor (abril, sizeof abril);
    caps  = juce::Typeface::createSystemTypefaceFor (spectral, sizeof spectral);
    label = juce::Typeface::createSystemTypefaceFor (barlow, sizeof barlow);
}

Look::Look (const Fonts& f) : fonts (f)
{
    setDefaultSansSerifTypeface (f.label);
    using C = juce::ComboBox; using B = juce::TextButton; using M = juce::PopupMenu; using T = juce::TooltipWindow; using A = juce::AlertWindow; using E = juce::TextEditor;
    setColour (C::backgroundColourId, cream); setColour (C::textColourId, ink); setColour (C::outlineColourId, ink); setColour (C::arrowColourId, ink);
    setColour (B::buttonColourId, cream); setColour (B::textColourOffId, ink); setColour (B::textColourOnId, ink);
    setColour (M::backgroundColourId, cream); setColour (M::textColourId, ink); setColour (M::headerTextColourId, ink.withAlpha (0.65f));
    setColour (M::highlightedBackgroundColourId, redDark); setColour (M::highlightedTextColourId, cream);
    setColour (T::backgroundColourId, ink); setColour (T::textColourId, cream); setColour (T::outlineColourId, ink);
    setColour (A::backgroundColourId, cream); setColour (A::textColourId, ink); setColour (A::outlineColourId, ink);
    setColour (E::backgroundColourId, juce::Colours::white); setColour (E::textColourId, ink); setColour (E::outlineColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
}

// ---------------------------------------------------------------- knobs: the caps of a soda fountain, scalloped, with a butter pointer
Knob::Knob (const juce::String& name, const juce::String& help, float diameter, const Fonts& f) : d (diameter), fonts (f)
{
    setSliderStyle (RotaryHorizontalVerticalDrag); setTextBoxStyle (NoTextBox, false, 0, 0); setMouseDragSensitivity (220);
    setName (name); setTitle (name); setTooltip (help); setWantsKeyboardFocus (true);
}
void Knob::placeAt (float cx, float cy) { const float w = std::max (d + 28.0f, 78.0f); setBounds (juce::Rectangle<float> (cx - w * 0.5f, cy - d * 0.5f - 9.0f, w, d + 50.0f).toNearestInt()); }
bool Knob::hitTest (int x, int y) { return centre().getDistanceFrom ({ (float) x, (float) y }) <= d * 0.5f + 6.0f; }
void Knob::paint (juce::Graphics& g)
{
    const auto c = centre(); const float r = d * 0.5f, angle = ((float) valueToProportionOfLength (getValue()) * 2 - 1) * sweep;
    for (int i = 0; i <= 10; ++i) { const float a = ((float) i / 5 - 1) * sweep; g.setColour (a <= angle + 0.01f ? gold : cream.withAlpha (0.55f)); g.drawLine ({ turned (c, a, r + 3.0f), turned (c, a, r + 8.0f) }, i % 5 == 0 ? 2.4f : 1.6f); }
    juce::Path cap; for (int i = 0; i <= 120; ++i) { const float a = (float) i / 120 * juce::MathConstants<float>::twoPi, q = r * (0.955f + 0.045f * std::cos (14 * (a - angle))); if (i == 0) cap.startNewSubPath (turned (c, a, q)); else cap.lineTo (turned (c, a, q)); } cap.closeSubPath();
    g.setColour (ink); g.fillPath (cap, juce::AffineTransform::translation (1.5f, 3.0f)); g.setColour (cream); g.fillPath (cap); g.setColour (ink); g.strokePath (cap, juce::PathStrokeType (2.2f));
    { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (cap); for (int i = 0; i < 7; ++i) { const float y = c.y + r * (0.16f + 0.12f * (float) i); cutLine (g, { c.x + r * 0.95f, y }, { c.x + r * (0.55f - 0.17f * (float) i), y }, 1.7f); } }
    const float in = r * 0.62f; g.setColour (paper); g.fillEllipse (c.x - in, c.y - in, 2 * in, 2 * in); g.setColour (ink); g.drawEllipse (c.x - in, c.y - in, 2 * in, 2 * in, 1.6f);
    juce::Path p; p.startNewSubPath (turned (c, angle, r * 0.18f)); p.lineTo (turned (c, angle, r * 0.88f));
    g.setColour (ink); g.strokePath (p, juce::PathStrokeType (r * 0.26f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (gold); g.strokePath (p, juce::PathStrokeType (r * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    auto words = getLocalBounds().toFloat().withTop (c.y + r + 5);
    g.setColour (cream); g.setFont (Fonts::of (fonts.title, 15.0f)); g.drawText (getName(), words.removeFromTop (17), juce::Justification::centred, false);
    g.setColour (over || hasKeyboardFocus (false) ? butter : cream.withAlpha (0.88f)); g.setFont (Fonts::of (fonts.label, 15.0f)); g.drawText (getTextFromValue (getValue()), words.removeFromTop (15), juce::Justification::centred, false);
}

// ---------------------------------------------------------------- the bulbs
Bulbs::Bulbs()
{
    setTooltip ("Every bulb that flares is a grain of sound: gold from the first piano, red from the second. Turn up Dazzle and play");
    auto ring = [this] (float grow, int across, int up)
    {
        const juce::Rectangle<float> r (boardX - grow, boardY - grow, boardW + 2 * grow, boardH + 2 * grow); const float dx = r.getWidth() / (float) across, dy = r.getHeight() / (float) up;
        for (int i = 0; i < across; ++i) bulbs.push_back ({ { r.getX() + (float) i * dx, r.getY() } }); for (int i = 0; i < up; ++i) bulbs.push_back ({ { r.getRight(), r.getY() + (float) i * dy } });
        for (int i = 0; i < across; ++i) bulbs.push_back ({ { r.getRight() - (float) i * dx, r.getBottom() } }); for (int i = 0; i < up; ++i) bulbs.push_back ({ { r.getX(), r.getBottom() - (float) i * dy } });
    };
    ring (27, 32, 10); outer = (int) bulbs.size(); ring (11, 30, 9);
}
int Bulbs::nearest (float round, bool outside) const { const int n = outside ? outer : (int) bulbs.size() - outer; return (outside ? 0 : outer) + juce::jlimit (0, n - 1, (int) ((round - std::floor (round)) * (float) n)); }
void Bulbs::flare (int i, float strength, bool second) { auto& b = bulbs[(size_t) i]; b.glow = std::min (1.0f, std::max (b.glow, strength)); b.second = second; }
void Bulbs::add (const Light& p)
{   // low notes start at the left, and the sound goes once around the sign as it climbs. How far to a side it was thrown moves it along
    const float round = (float) (p.key - 21) / 88.0f + (float) p.pan / 100.0f * 0.16f, much = 0.55f + 0.45f * (float) p.strength / 255.0f; const int i = nearest (round, p.which == 0); flare (i, much, p.which == 1);
}
void Bulbs::strike (int key) { const float round = (float) (key - 21) / 88.0f; for (float d : { -0.012f, 0.0f, 0.012f }) { flare (nearest (round + d, true), 0.8f, false); flare (nearest (round + d, false), 0.8f, false); } }
void Bulbs::move (float dt)
{
    const float fade = std::exp (-dt * 5.5f);
    for (auto& b : bulbs) { b.glow *= fade; if (b.glow < 0.015f) b.glow = 0; if (std::abs (b.glow - b.shown) > 0.01f || (juce::exactlyEqual (b.glow, 0.0f) && b.shown > 0)) { b.shown = b.glow; repaint (juce::Rectangle<float> (26, 26).withCentre (b.at).getSmallestIntegerContainer()); } }
}
void Bulbs::paint (juce::Graphics& g)
{
    const auto clip = g.getClipBounds().toFloat().expanded (13);
    for (const auto& b : bulbs)
    {
        if (! clip.contains (b.at)) continue;
        auto dot = [&] (float r) { g.fillEllipse (b.at.x - r, b.at.y - r, 2 * r, 2 * r); }; const auto hot = b.second ? juce::Colour (0xffff6a48) : juce::Colour (0xffffe27a);
        g.setColour (hot.withAlpha (0.13f + 0.27f * b.shown)); dot (8.6f + 3.9f * b.shown); if (b.shown > 0) { g.setColour (hot.withAlpha (0.50f * b.shown)); dot (9.2f); }
        g.setColour (ink); dot (5.7f); g.setColour (juce::Colour (0xffeeb048).interpolatedWith (b.second ? hot : juce::Colour (0xfffff6cf), std::min (1.0f, b.shown * 1.5f))); dot (4.6f + 1.4f * b.shown); g.setColour (juce::Colours::white.withAlpha (0.35f + 0.65f * b.shown)); g.fillEllipse (b.at.x - 2.4f, b.at.y - 2.8f, 2.6f + 1.6f * b.shown, 2.6f + 1.6f * b.shown);
    }
}

// ---------------------------------------------------------------- transpose
TransposeBox::TransposeBox (juce::RangedAudioParameter& p, const Fonts& f)
    : fonts (f), attachment (p, [this] (float v) { value = juce::roundToInt (v); number.setTitle ("Transpose " + words()); number.repaint(); })
{
    const char* help = "Transpose moves what you play up or down, a semitone a click. Double-click the number for 0. The song on the MIDI page plays as written";
    number.owner = this; number.setTooltip (help); addAndMakeVisible (number);
    for (auto* b : { &down, &up }) { b->setTooltip (help); addAndMakeVisible (b); }
    down.setTitle ("Transpose down"); up.setTitle ("Transpose up"); down.onClick = [this] { step (-1); }; up.onClick = [this] { step (1); };
    attachment.sendInitialUpdate();
}
void TransposeBox::step (int by) { attachment.setValueAsCompleteGesture ((float) juce::jlimit (-12, 12, value + by)); }
void TransposeBox::resized() { down.setBounds (86, 0, 30, getHeight()); number.setBounds (120, 0, 52, getHeight()); up.setBounds (176, 0, 30, getHeight()); }
void TransposeBox::paint (juce::Graphics& g) { g.setColour (cream); g.setFont (Fonts::of (fonts.title, 15.0f)); g.drawText ("Transpose", 0, 0, 78, getHeight(), juce::Justification::centredRight, false); }
void TransposeBox::Number::paint (juce::Graphics& g)
{   // a number on the marquee's letter board, lit when it is not 0
    const auto r = getLocalBounds().toFloat().reduced (1); g.setColour (owner->value != 0 ? gold : cream); g.fillRoundedRectangle (r, 4); g.setColour (ink); g.drawRoundedRectangle (r, 4, 1.8f);
    g.setFont (Fonts::of (owner->fonts.label, 18.0f)); g.drawText (owner->words(), getLocalBounds(), juce::Justification::centred, false);
}

// ---------------------------------------------------------------- the keys
Keys::Keys (juce::MidiKeyboardState& s) : juce::MidiKeyboardComponent (s, horizontalKeyboard)
{
    setAvailableRange (21, 108); setScrollButtonsVisible (false); setLowestVisibleKey (21); setBlackNoteLengthProportion (0.62f); setKeyPressBaseOctave (4);
    setColour (whiteNoteColourId, cream); setColour (keySeparatorLineColourId, ink); setTitle ("Keyboard");
}
void Keys::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour)
{
    g.setColour (down ? gold : over ? butter : cream); g.fillRect (r); g.setColour (ink); g.fillRect (r.getX(), r.getY(), 1.6f, r.getHeight()); if (note == 108) g.fillRect (r.getRight() - 1.6f, r.getY(), 1.6f, r.getHeight());
    g.setColour (ink.withAlpha (0.18f)); cutLine (g, { r.getX() + 5, r.getBottom() - 5 }, { r.getRight() - 4, r.getBottom() - 5 }, 2.4f);
    if (note % 12 == 0) { g.setColour (ink.withAlpha (0.7f)); g.setFont (juce::Font (juce::FontOptions (getLookAndFeel().getTypefaceForFont (juce::Font (juce::FontOptions (13.0f)))).withHeight (12))); g.drawText ("C" + juce::String (note / 12 - 1), r.withTop (r.getBottom() - 21), juce::Justification::centredTop, false); }
}
void Keys::drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour)
{
    g.setColour (ink); g.fillRoundedRectangle (r, 2.5f); g.setColour (down ? gold : juce::Colour (0xff4a3b33).brighter (over ? 0.3f : 0)); g.fillRoundedRectangle (r.reduced (3).withTrimmedBottom (5), 2);
}
}

// ---------------------------------------------------------------- the window
using namespace marquee;

MarqueeEditor::MarqueeEditor (MarqueeProcessor& p) : AudioProcessorEditor (&p), processor (p), keys (p.keys)
{
    setLookAndFeel (&look); emblem = juce::Drawable::parseSVGPath (emblemPath);
    addAndMakeVisible (content);
    back.owner = this; back.setInterceptsMouseClicks (false, false); back.setBufferedToImage (true); content.addAndMakeVisible (back);
    juce::StringArray factory; for (int i = 0; i < processor.getNumPresets(); ++i) factory.add (processor.getPresetName (i));
    presets = std::make_unique<ufx::PresetBar> (processor, "The Grand Marquee", factory, [this] (int i) { processor.applyPreset (i); }); content.addAndMakeVisible (*presets);
    content.addAndMakeVisible (bulbs); content.addAndMakeVisible (keys);
    keys.setTooltip ("Play with the mouse: lower on a key is harder. Or use a MIDI keyboard. The three pedals of a real piano work too");

    auto& st = processor.apvts;
    for (int s = 0; s < 2; ++s)
    {
        auto& b = boards[s]; int n = 0; for (const auto& k : pianos()) b.addItem (k.name, ++n);
        b.setTitle (s == 0 ? "First piano" : "Second piano"); b.setTooltip (s == 0 ? "The first piano" : "The second piano. Turn up Blend to hear it");
        b.onChange = [this, s] { if (const int i = boards[s].getSelectedId() - 1; i >= 0 && i != (int) get (s == 0 ? "first" : "second")) processor.choosePiano (s, i); };
        content.addAndMakeVisible (b);
    }
    auto list = [&] (juce::ComboBox& b, const char* id, const char* title, const char* help)
    {
        b.addItemList (dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id))->choices, 1); b.setTitle (title); b.setTooltip (help); content.addAndMakeVisible (b);
        boxAttachments.push_back (std::make_unique<CA> (st, id, b));
    };
    list (pattern, "pattern", "Pattern", "How the lights go. Twinkle: anywhere. Chase Up and Chase Down: one after the other. Bouncing Ball: faster and faster. Searchlight: from side to side");
    list (harmony, "harmony", "Notes", "Which notes the lights land on, counted from the key you press. Keys You Hold passes your whole chord around");
    list (timing, "timing", "Timing", "Free lets the lights go on by themselves. The others lock them to the song's tempo");

    player.setTooltip ("The player piano plays the song on whatever you have set up. Turn the knobs while it plays. It comes with Beethoven's Moonlight Sonata");
    midiFile.setTooltip ("The song's paper roll: open a MIDI file, change its notes and save it. You can also drop a MIDI file on the window");
    midiFile.onClick = [this] { showSong (! roll.isVisible()); }; content.addAndMakeVisible (midiFile);
    space.onPress = [this] { return roll.spaceBar(); }; roll.onClose = [this] { showSong (false); }; roll.onHeight = [this] { showSong (true, ! rollTall); }; content.addChildComponent (roll);
    player.setClickingTogglesState (false); player.onClick = [this] { processor.playRoll (! processor.isRollPlaying()); step (0); }; content.addAndMakeVisible (player);

    transpose = std::make_unique<TransposeBox> (*st.getParameter ("transpose"), fonts); content.addAndMakeVisible (*transpose);

    auto percent = [] (double v) { return juce::String (juce::roundToInt (v)) + "%"; };
    auto time = [] (double v) { return v >= 1000 ? juce::String (v / 1000, 1) + " s" : juce::String (juce::roundToInt (v)) + " ms"; };
    auto knob = [&] (const char* id, const char* name, const char* help, float d, std::function<juce::String (double)> text)
    {
        auto* k = knobs.add (new Knob (name, help, d, fonts)); content.addAndMakeVisible (k); attachments.push_back (std::make_unique<SA> (st, id, *k));
        k->textFromValueFunction = std::move (text); k->updateText(); k->setDoubleClickReturnValue (true, st.getParameter (id)->convertFrom0to1 (st.getParameter (id)->getDefaultValue()));
    };
    auto signedDb = [] (double v) { return (v > 0.04 ? "+" : "") + juce::String (std::abs (v) < 0.05 ? 0.0 : v, 1) + " dB"; };
    knob ("dazzle", "Dazzle", "At 0 you play the piano itself. Turn it up and the sound breaks into lights: short grains that are thrown about", 66, percent);
    knob ("lights", "Lights", "How many lights go on each second when Timing is Free, and how fast the Bouncing Ball goes", 46, [] (double v) { return juce::String (v, v < 10 ? 1 : 0) + " a sec"; });
    knob ("size", "Size", "How long each light lasts: short ones tick, long ones melt together", 46, time);
    knob ("scatter", "Scatter", "How untidy it gets: timing, length, and which moment of the note each light comes from", 46, percent);
    knob ("wander", "Wander", "How far each light may drift out of tune", 46, [] (double v) { return juce::String (juce::roundToInt (v)) + " cents"; });
    knob ("spread", "Spread", "How far left and right the lights are thrown", 46, percent);
    knob ("snap", "Snap", "Soft lights swell and fade. Snappy ones start with a click", 46, percent);
    knob ("linger", "Linger", "How long the lights keep going after you let go", 46, [] (double v) { return juce::String (v, v < 1 ? 2 : 1) + " s"; });
    knob ("blend", "Blend", "From the first piano to the second. The next notes you play follow it", 46, percent);
    knob ("touch", "Touch", "How the keys answer: to the left everything comes out even, to the right only a hard blow is loud", 46, percent);
    knob ("hammer", "Hammer", "The felt on the hammers: soft and mellow to the left, hard and bright to the right", 46, [] (double v) { const int n = juce::roundToInt (v); return n == 0 ? juce::String ("As built") : juce::String (std::abs (n)) + (n < 0 ? " soft" : " hard"); });
    knob ("knock", "Knock", "The thump of the hammer and the wood", 46, percent);
    knob ("strings", "Strings", "How much the other strings answer when the sustain pedal is down", 46, percent);
    knob ("age", "Age", "Fresh from the tuner to the left, years in a saloon to the right", 46, percent);
    knob ("release", "Dampers", "How long the felt takes to stop a string after you let go", 46, percent);
    knob ("bright", "Bright", "Darker to the left, brighter to the right", 46, signedDb);
    knob ("width", "Width", "From one spot in the middle to wider than the piano", 46, percent);
    knob ("room", "Room", "The picture palace around it", 46, percent);
    knob ("level", "Level", "How loud it all is", 46, signedDb);

    setResizable (true, true); setResizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2); getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    step (0); setSize (baseW, baseH); startTimerHz (30);
}
MarqueeEditor::~MarqueeEditor() { stopTimer(); setLookAndFeel (nullptr); }

void MarqueeEditor::step (float dt)
{
    const int now[2] { (int) get ("first"), (int) get ("second") }; const bool two = get ("blend") > 0.5f;
    if (now[0] != shown[0] || now[1] != shown[1] || two != both) { both = two; for (int s = 0; s < 2; ++s) { shown[s] = now[s]; boards[s].setSelectedId (now[s] + 1, juce::dontSendNotification); } back.repaint(); }
    Light p; while (processor.nextLight (p)) bulbs.add (p);
    for (int k = 21; k <= 108; ++k) { const bool on = processor.keys.isNoteOnForChannels (0xffff, k); if (on && ! down[(size_t) k]) bulbs.strike (k); down[(size_t) k] = on; }
    bulbs.move (dt);
    if (const juce::String words = processor.isRollPlaying() ? "Stop" : "Play"; player.getButtonText() != words) player.setButtonText (words);
    if (roll.isVisible()) roll.move();
}

void MarqueeEditor::paint (juce::Graphics& g) { g.fillAll (night); }

// the glass cases on either side of the doors, with tonight's pianos
void MarqueeEditor::paintPoster (juce::Graphics& g, juce::Rectangle<float> r, int slot)
{
    const int which = juce::jmax (0, shown[slot]); const auto& k = pianos()[(size_t) which];
    g.setColour (ink); g.fillRoundedRectangle (r.translated (2, 4), 5); g.setColour (gold); g.fillRoundedRectangle (r, 5); g.setColour (ink); g.drawRoundedRectangle (r, 5, 2.6f);
    const auto in = r.reduced (8); g.setColour (slot == 0 ? cream : juce::Colour (0xffe9c58d)); g.fillRect (in);
    { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (in.toNearestInt()); const P sun (in.getCentreX(), in.getY() + 186); g.setColour ((slot == 0 ? gold : red).withAlpha (0.22f)); for (int i = 0; i < 22; ++i) { const float a = (float) i / 22 * juce::MathConstants<float>::twoPi; juce::Path ray; ray.addTriangle (sun, turned (sun, a - 0.07f, 330), turned (sun, a + 0.07f, 330)); g.fillPath (ray); } grain (g, in, ink.withAlpha (0.10f), 70 + slot, 40); }
    g.setColour (ink); g.drawRect (in, 2.0f);
    g.setFont (Fonts::of (fonts.title, 19)); g.drawText (slot == 0 ? "First piano" : "Second piano", in.withHeight (24).translated (0, 7), juce::Justification::centred, false);
    { juce::Graphics::ScopedSaveState save (g); g.setColour (ink); drawPiano (g, { in.getCentreX() - 95, in.getY() + 92 }, which); }
    g.setFont (Fonts::of (fonts.caps, 14)); g.setColour (ink); g.drawFittedText (k.about, in.reduced (26, 0).withTop (in.getY() + 208).withBottom (in.getBottom() - 4).toNearestInt(), juce::Justification::centred, 3, 1.0f);
}

void MarqueeEditor::paintTheater (juce::Graphics& g)
{
    // searchlights in the night
    for (const auto& [x, a] : { std::pair { 300.0f, -0.55f }, std::pair { 800.0f, 0.55f }, std::pair { 470.0f, 0.22f }, std::pair { 630.0f, -0.22f } })
    { juce::Path beam; const P from (x, 330); beam.addTriangle (from, turned (from, a - 0.06f, 420), turned (from, a + 0.06f, 420)); g.setGradientFill ({ butter.withAlpha (0.30f), from, butter.withAlpha (0.02f), turned (from, a, 340), false }); g.fillPath (beam); }
    { juce::Random q (12); g.setColour (cream.withAlpha (0.6f)); for (int i = 0; i < 60; ++i) { const float s = 0.8f + q.nextFloat() * 1.3f; g.fillEllipse (q.nextFloat() * baseW, q.nextFloat() * 46, s, s); } }

    // the front of the palace: stepped stone with fluted pilasters
    const auto b = bulbs.getBounds().toFloat(); const float x0 = b.getX(), x1 = b.getRight(), ground = 334; const juce::Colour stone (0xffb98a5a);
    g.setColour (ink); g.fillRect (x0 + 26, 226.0f, b.getWidth() - 52, ground - 226); g.setColour (stone); g.fillRect (x0 + 29, 226.0f, b.getWidth() - 58, ground - 226);
    grain (g, { x0 + 30, 226, b.getWidth() - 60, ground - 226 }, ink.withAlpha (0.2f), 33, 50);
    for (int side = 0; side < 2; ++side) for (int i = 0; i < 3; ++i) { const float x = side == 0 ? x0 + 38 + (float) i * 13 : x1 - 46 - (float) i * 13; g.setColour (ink); g.fillRect (x, 246.0f, 8.0f, ground - 246); g.setColour (juce::Colour (0xffd9a970)); g.fillRect (x + 1.6f, 246.0f, 3.0f, ground - 246); }
    // the lobby: warm light behind glass doors, and the ticket booth
    const juce::Rectangle<float> lobby (x0 + 84, 250, b.getWidth() - 168, ground - 250); g.setColour (ink); g.fillRect (lobby.expanded (3, 3)); g.setGradientFill ({ butter, lobby.getCentreX(), 292, juce::Colour (0xffd68f35), lobby.getX(), 300, true }); g.fillRect (lobby);
    for (int i = 0; i < 8; ++i)
    {
        const float w = 42, x = i < 4 ? lobby.getX() + 4 + (float) i * (w + 2) : lobby.getRight() - 4 - (float) (8 - i) * (w + 2) + 2; const juce::Rectangle<float> d (x, 255, w, ground - 255); g.setColour (red); g.drawRect (d, 5.0f); g.setColour (ink); g.drawRect (d, 1.6f); g.drawRect (d.reduced (5), 1.4f);
        g.setColour (juce::Colours::white.withAlpha (0.28f)); juce::Path shine; shine.addQuadrilateral (d.getX() + 16, d.getY() + 7, d.getX() + 24, d.getY() + 7, d.getX() + 14, d.getBottom() - 6, d.getX() + 6, d.getBottom() - 6); g.fillPath (shine); g.setColour (gold); g.fillRoundedRectangle (i % 2 ? d.getX() + 6 : d.getRight() - 9, 292, 3.4f, 16, 1.5f);
    }
    {   const float cx = lobby.getCentreX(); const juce::Rectangle<float> booth (cx - 25, 258, 50, ground - 258); g.setColour (redDark); g.fillRect (booth); g.setColour (ink); g.drawRect (booth, 2.0f); g.setColour (cream); g.fillRect (cx - 18, 280.0f, 36.0f, 25.0f); g.setColour (ink); g.drawRect (cx - 18, 280.0f, 36.0f, 25.0f, 1.8f);
        g.fillEllipse (cx - 5, 284, 10, 11); g.fillRoundedRectangle (cx - 9, 294, 18, 11, 4); g.setColour (gold); g.fillRect (cx - 23, 307.0f, 46.0f, 3.0f); g.setColour (cream); g.setFont (Fonts::of (fonts.label, 14)); g.drawText ("TICKETS", juce::Rectangle<float> (cx - 25, 312, 50, 18), juce::Justification::centred, false); }

    // the sign. A crown of sun rays, then the bulb box, then the board
    const float bx = x0 + Bulbs::boardX, by = b.getY() + Bulbs::boardY; const juce::Rectangle<float> board (bx, by, Bulbs::boardW, Bulbs::boardH), box = board.expanded (36), rail (box.getX() + 6, box.getBottom() - 3, box.getWidth() - 12, 34);
    g.setColour (ink); g.fillRoundedRectangle (box.translated (2, 5), 9); g.setColour (red); g.fillRoundedRectangle (box, 9); grain (g, box, ink.withAlpha (0.14f), 9, 70); g.setColour (ink); g.drawRoundedRectangle (box, 9, 3); g.setColour (redDark); g.drawRoundedRectangle (board.expanded (19), 4, 2.0f);
    g.setColour (ink); g.fillRect (board.expanded (3)); g.setGradientFill ({ juce::Colour (0xfffffaea), board.getCentreX(), board.getCentreY(), juce::Colour (0xfff3d794), board.getX(), board.getCentreY(), true }); g.fillRect (board);
    { juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (board.toNearestInt()); const P sun (board.getCentreX(), board.getBottom() + 14); g.setColour (gold.withAlpha (0.20f)); for (int i = 0; i < 19; ++i) { const float a = ((float) i / 18 - 0.5f) * 3.0f; juce::Path ray; ray.addTriangle (sun, turned (sun, a - 0.04f, 420), turned (sun, a + 0.04f, 420)); g.fillPath (ray); } }
    auto words = [&] (const char* t, juce::Rectangle<float> r, float h) { const auto f = Fonts::of (fonts.title, h); g.setFont (f); g.setColour (ink); g.drawText (t, r.translated (h * 0.035f, h * 0.035f), juce::Justification::centred, false); g.setColour (red); g.drawText (t, r, juce::Justification::centred, false); };
    words ("The Grand", board.withHeight (44).translated (0, 2), 38); words ("Marquee", board.withTop (board.getY() + 34).translated (0, -7), 92);
    g.setColour (ink); for (float s : { -1.0f, 1.0f }) { cutLine (g, { board.getCentreX() + s * 100, board.getY() + 27 }, { board.getCentreX() + s * 226, board.getY() + 27 }, 3.0f); cutLine (g, { board.getCentreX() + s * 100, board.getY() + 33 }, { board.getCentreX() + s * 196, board.getY() + 33 }, 2.0f); }

    // the rail with changeable letters
    g.setColour (ink); g.fillRect (rail.expanded (3)); g.setColour (juce::Colour (0xfffdf6e0)); g.fillRect (rail); g.setColour (ink.withAlpha (0.35f)); g.fillRect (rail.getX(), rail.getY() + 5, rail.getWidth(), 1.0f); g.fillRect (rail.getX(), rail.getBottom() - 6, rail.getWidth(), 1.0f);
    juce::String now = juce::String ("TONIGHT:  ") + juce::String (pianos()[(size_t) juce::jmax (0, shown[0])].name).toUpperCase(); if (both && shown[1] != shown[0]) now << "  AND  " << juce::String (pianos()[(size_t) juce::jmax (0, shown[1])].name).toUpperCase();
    g.setColour (ink); g.setFont (Fonts::of (fonts.label, 25).withExtraKerningFactor (0.10f)); g.drawFittedText (now, rail.reduced (8, 0).toNearestInt(), juce::Justification::centred, 1, 0.6f);
}

void MarqueeEditor::paintBack (juce::Graphics& g)
{
    g.fillAll (night); g.setGradientFill ({ juce::Colour (0xff16262f), 0, 0, night, 0, 330, false }); g.fillRect (0, 0, baseW, 336); paintTheater (g);
    g.setColour (juce::Colour (0xff17292e)); g.fillRect (0, 334, baseW, baseH - 334); grain (g, { 0, 334, (float) baseW, (float) baseH - 334 }, ink.withAlpha (0.3f), 41, 260); g.setColour (ink); g.fillRect (0, 332, baseW, 3);
    paintPoster (g, { 14, 48, 236, 280 }, 0); paintPoster (g, { (float) baseW - 250, 48, 236, 280 }, 1);
    g.setColour (cream); g.fillPath (emblem, emblem.getTransformToScaleToFit ({ 16, 7, 32, 32 }, true)); g.setFont (Fonts::of (fonts.title, 17)); g.drawText ("Umberfield Audio", 56, 8, 200, 30, juce::Justification::centredLeft, false);

    sign (g, { 14, 344, (float) baseW - 28, 128 }, redDark, 90); sign (g, { 14, 482, 676, 128 }, teal.darker (0.35f), 91); sign (g, { 700, 482, (float) baseW - 714, 128 }, teal.darker (0.35f), 92);
    g.setColour (cream); g.setFont (Fonts::of (fonts.title, 14.5f));
    auto tag = [&] (const char* t, const juce::Component& c) { g.drawText (t, juce::Rectangle<int> (c.getX(), c.getY() - 16, 118, 16).toFloat(), juce::Justification::centredLeft, false); };
    tag ("Pattern", pattern); tag ("Notes", harmony); tag ("Timing", timing); tag ("Player Piano", player);

    // the key bed
    const auto k = keys.getBounds().toFloat(); g.setColour (ink); g.fillRoundedRectangle (k.expanded (8, 7).withTop (614), 6); g.setColour (juce::Colour (0xff6b3a20)); g.fillRoundedRectangle (k.expanded (4, 0).withTop (617).withBottom (k.getY() - 9), 4); grain (g, k.expanded (4, 0).withTop (617).withBottom (k.getY() - 9), ink.withAlpha (0.35f), 77, 34); g.setColour (red); g.fillRect (k.getX(), k.getY() - 4, k.getWidth(), 4.0f);
}

bool MarqueeEditor::keyPressed (const juce::KeyPress& k) { return roll.isVisible() && ! roll.ours() && k.isKeyCode (juce::KeyPress::spaceKey) && roll.spaceBar(); }        // in a DAW, also while the keyboard has the keys
void MarqueeEditor::parentHierarchyChanged() { AudioProcessorEditor::parentHierarchyChanged(); space.watch (roll.ours() && getParentComponent() != nullptr ? getTopLevelComponent() : nullptr); }
void MarqueeEditor::showSong (bool shown_, bool tall)
{
    rollTall = tall; roll.setTall (tall); roll.setBounds (14, 48, baseW - 28, tall ? 562 : 288); roll.setVisible (shown_); if (shown_) { roll.toFront (false); roll.move(); }
}

void MarqueeEditor::resized()
{
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW)); content.setBounds (0, 0, baseW, baseH);
    presets->setBounds (280, 9, 540, 28);
    bulbs.setBounds (262, 46, 576, 210);
    boards[0].setBounds (34, 86, 196, 28); boards[1].setBounds (baseW - 230, 86, 196, 28);
    pattern.setBounds (30, 371, 136, 26); harmony.setBounds (30, 423, 136, 26); timing.setBounds (176, 371, 118, 26); player.setBounds (176, 423, 57, 26); midiFile.setBounds (237, 423, 57, 26);
    const float top[8] { 362, 474, 562, 650, 738, 826, 914, 1010 }; for (int i = 0; i < 8; ++i) knobs[i]->placeAt (top[i], i == 0 ? 391.0f : 392.0f);
    for (int i = 0; i < 7; ++i) knobs[8 + i]->placeAt (67.0f + (float) i * 95, 530);
    for (int i = 0; i < 4; ++i) knobs[15 + i]->placeAt (753.0f + (float) i * 93, 530);
    transpose->setBounds (baseW / 2 - 103, 619, 206, 26); keys.setBounds (24, 660, 1052, 122); keys.setKeyWidth (1052.0f / 52.0f);
    back.setBounds (content.getLocalBounds()); back.repaint();
}
