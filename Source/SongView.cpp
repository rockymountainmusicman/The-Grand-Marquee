#include "SongView.h"
#include "PluginEditor.h"

namespace marquee
{
namespace
{
    const juce::Colour ink (0xff211a17), red (0xffa92c22), cream (0xfff5ead0), paperColour (0xfff0e2be), gold (0xffe8ac3a), wood (0xff6b3f24);
    constexpr float toolbar = 42, ruler = 18, names = 34, foot = 44;
    constexpr double steps[] { 0, 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 };
}

SongView::SongView (MarqueeProcessor& p, const Fonts& f) : processor (p), fonts (f), handle (f), music (f.title, f.label, { ink, cream, gold, red })
{
    setWantsKeyboardFocus (true); setTitle ("Piano roll");
    setTooltip ("Drag a note to move it, its right end to stretch it. Double-click the paper to add a note, or a note to remove it. Click the numbers on top to play from there");
    auto button = [this] (juce::TextButton& b, const char* help, std::function<void()> what) { b.setTooltip (help); b.onClick = std::move (what); addAndMakeVisible (b); };
    button (play, "Play or stop the song (space bar)", [this] { processor.playRoll (! processor.isRollPlaying()); move(); });
    button (back, "Take back the last change (Ctrl+Z). Ctrl+Y brings it back again", [this] { undo (false); });
    button (moonlight, "Put the built-in Moonlight Sonata back", [this] { replace (Song::moonlightSonata()); });
    button (rec, "Counts one bar, then writes down what you play until you press Stop. It goes on top of the notes that are there", [this] { if (processor.isRecording()) processor.playRoll (false); else processor.record(); move(); });
    button (fresh, "An empty song, at this tempo and with this beat. Press Play to play along with the beat", [this] { replace (Song::fresh (song.builtIn ? 100.0 : song.tempo(), beats()[(size_t) processor.beat.load()].beats)); });
    button (tidy, "Move the start of the chosen notes to the nearest line of the grid, or of all notes when none are chosen", [this] { tidyUp(); });
    button (click, "The click while you record. A beat takes its place. The count-in always clicks", [this] { processor.click = click.getToggleState(); }); click.setClickingTogglesState (true); click.setColour (juce::TextButton::buttonOnColourId, gold);
    button (sync, "Plays the song with your DAW: at its tempo, in its place, and it starts and stops with it. The song begins at the start of the project. Off: the song keeps its own time", [this] { processor.clock.on = sync.getToggleState(); move(); }); sync.setClickingTogglesState (true); sync.setColour (juce::TextButton::buttonOnColourId, gold); sync.setVisible (processor.wrapperType != juce::AudioProcessor::wrapperType_Standalone);
    button (sheet, "The song as sheet music, or back to the paper roll. The music follows the playing. Click a note to play from there", [this] { showScore (! scoreShown); });
    button (load, "Open a MIDI file or a score (MusicXML). You can also drop one anywhere on the window", [this] { open(); });
    button (store, "Save the song as a MIDI file, for your DAW", [this] { save(); });
    handle.setTooltip ("Drag this onto a track in your DAW: it carries the whole song as MIDI. DAW Sync goes off then, because the track plays it"); handle.setTitle ("Drag to DAW"); addAndMakeVisible (handle);
    handle.onDrag = [this] { dragOut(); };
    button (height, "More or less room for the notes", [this] { if (onHeight) onHeight(); });
    button (close, "Back to the marquee. The song keeps playing", [this] { if (onClose) onClose(); });
    button (closer, "Closer (or Ctrl and the mouse wheel)", [this] { if (scoreShown) music.setSpace (music.getSpace() * 1.15f); else zoom (1.4, paper().getCentreX()); }); button (farther, "Farther away", [this] { if (scoreShown) music.setSpace (music.getSpace() / 1.15f); else zoom (1 / 1.4, paper().getCentreX()); });
    grid.addItemList ({ "No grid", "1/4", "1/8", "1/8 trip.", "1/16", "1/16 trip.", "1/32" }, 1); grid.setSelectedId (5, juce::dontSendNotification); grid.setTitle ("Grid"); grid.setTooltip ("What the notes snap to when you move them"); grid.onChange = [this] { repaint(); }; addAndMakeVisible (grid);

    touch.setSliderStyle (juce::Slider::LinearBar); touch.setRange (1, 127, 1); touch.setTitle ("Touch"); touch.setTooltip ("How hard the chosen notes are struck. A soft touch sounds rounder, a hard one barks");
    touch.setColour (juce::Slider::trackColourId, gold); touch.setColour (juce::Slider::backgroundColourId, cream); touch.setColour (juce::Slider::textBoxTextColourId, ink); touch.setColour (juce::Slider::textBoxOutlineColourId, ink);
    touch.textFromValueFunction = [this] (double v) { return anySelected() ? "Touch " + juce::String (juce::roundToInt (v)) : juce::String ("Touch"); }; touch.setTextBoxIsEditable (false);
    touch.onDragStart = [this] { before = song; touchFrom = touch.getValue(); };
    touch.onValueChange = [this] { if (! touch.isMouseButtonDown()) return; const float by = (float) (touch.getValue() - touchFrom) / 127.0f; for (size_t i = 0; i < song.notes.size() && i < before.notes.size(); ++i) if (chosen[i]) song.notes[i].touch = juce::jlimit (1 / 127.0f, 1.0f, before.notes[i].touch + by); repaint(); };
    touch.onDragEnd = [this] { if (! juce::approximatelyEqual (touch.getValue(), touchFrom)) keep (before); };
    addAndMakeVisible (touch);
    for (const auto& b : beats()) beat.addItem (b.name, beat.getNumItems() + 1);
    beat.setTitle ("Beat"); beat.setTooltip ("A simple rhythm box that plays along with the song and follows its tempo"); addAndMakeVisible (beat);
    beat.onChange = [this] { const int i = juce::jmax (0, beat.getSelectedId() - 1); processor.beat = i; if (i > 0 && song.notes.empty() && ! juce::approximatelyEqual (song.barLength (0), (double) beats()[(size_t) i].beats)) { const auto was = song; song.setBar (beats()[(size_t) i].beats); keep (was); } };
    auto strip = [this] (juce::Slider& c, const char* title, const char* help, const char* word, std::function<void()> what)
    {
        c.setSliderStyle (juce::Slider::LinearBar); c.setRange (0, 100, 1); c.setTitle (title); c.setTooltip (help); c.setTextBoxIsEditable (false); c.textFromValueFunction = [word] (double v) { return word + juce::String (juce::roundToInt (v)) + "%"; };
        c.setColour (juce::Slider::trackColourId, gold); c.setColour (juce::Slider::textBoxTextColourId, ink); c.setColour (juce::Slider::textBoxOutlineColourId, ink); c.onValueChange = std::move (what); addAndMakeVisible (c);
    };
    strip (loud, "Beat loudness", "How loud the beat and the click are", "Beat ", [this] { processor.beatLevel = (float) loud.getValue() / 100; });
    strip (swing, "Swing", "Makes the beat's off-beats come later: 0% is straight, 100% swings like a big band. Swing Band and Slow Rock always swing", "Swing ", [this] { processor.beatSwing = (float) swing.getValue() / 100; });
    tempo.setSliderStyle (juce::Slider::IncDecButtons); tempo.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical); tempo.setRange (20, 300, 1); tempo.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 66, 26); tempo.setTitle ("Tempo"); tempo.setTooltip ("The song's tempo, saved in the MIDI file. Type a number, or drag the buttons up and down");
    tempo.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v)) + " bpm"; }; tempo.setColour (juce::Slider::textBoxTextColourId, ink); tempo.setColour (juce::Slider::textBoxBackgroundColourId, cream); tempo.setColour (juce::Slider::textBoxOutlineColourId, ink);
    tempo.onValueChange = [this] { if (led > 0 || juce::roundToInt (song.tempo()) == juce::roundToInt (tempo.getValue())) return; const auto was = song; song.setTempo (tempo.getValue()); keep (was); }; addAndMakeVisible (tempo);
    bar.setAutoHide (false); bar.addListener (this); bar.setColour (juce::ScrollBar::thumbColourId, red); bar.setColour (juce::ScrollBar::trackColourId, ink.withAlpha (0.4f)); addAndMakeVisible (bar);
    rec.setColour (juce::TextButton::buttonOnColourId, red.brighter (0.4f)); fetch();
    music.setTooltip ("Click a note to play from there. The wheel turns the pages, with Ctrl it comes closer"); music.onSeek = [this] (double beat) { if (! processor.isRecording()) { processor.playFrom (beat); move(); } }; music.onZoom = [this] (float by) { music.setSpace (music.getSpace() * std::exp (by)); }; addChildComponent (music);
    if (processor.showScore) showScore (true);
}

// ---------------------------------------------------------------- sheet music
void SongView::showScore (bool on)
{
    scoreShown = on; processor.showScore = on; sheet.setButtonText (on ? "Roll" : "Score"); for (auto* c : std::initializer_list<juce::Component*> { &grid, &tidy, &touch, &bar }) c->setVisible (! on);
    if (on) { std::fill (chosen.begin(), chosen.end(), false); showTouch(); if (! tall && onHeight) onHeight(); } showMusic(); music.setVisible (on); repaint();
}
void SongView::showMusic()
{
    if (! scoreShown) return; if (sheetVersion != version) { const bool first = sheetVersion < 0; sheetVersion = version; const auto s = song.sheet(); music.setSheet (s, ! first && s->title == shownTitle); shownTitle = s->title; }
    music.setPlace (processor.isRollPlaying() ? processor.rollPosition() : processor.startsFrom(), processor.isRollPlaying());
}

// ---------------------------------------------------------------- the song in and out
void SongView::fetch()
{
    song = processor.getSong(); version = processor.getSongVersion(); chosen.assign (song.notes.size(), false); undos.clear(); redos.clear(); back.setEnabled (false); doing = Doing::nothing; held = -1; fit(); showTouch(); showSettings();
}
void SongView::replace (Song other) { const auto was = song; processor.setSong (std::move (other), true); fetch(); undos.push_back (was); back.setEnabled (true); }
void SongView::showSettings() { tempo.setValue (led > 0 ? led : song.tempo(), juce::dontSendNotification); tempo.updateText(); beat.setSelectedId (processor.beat.load() + 1, juce::dontSendNotification); loud.setValue (processor.beatLevel.load() * 100, juce::dontSendNotification); swing.setValue (processor.beatSwing.load() * 100, juce::dontSendNotification); loud.updateText(); swing.updateText(); click.setToggleState (processor.click.load(), juce::dontSendNotification); sync.setToggleState (processor.clock.on.load(), juce::dontSendNotification); }
void SongView::fit()
{
    int low = 127, up = 0; for (const auto& n : song.notes) { low = juce::jmin (low, n.key); up = juce::jmax (up, n.key); } if (up < low) { low = 48; up = 72; }
    lines = song.bars (song.end() + 512); high = juce::jlimit (4.2f, 13.0f, paper().getHeight() / (float) (up - low + 3)); look (0, (low + up + rows()) / 2);
}
void SongView::look (double newLeft, int newTop)
{
    const double shown = paper().getWidth() / wide, all = juce::jmax (shown, song.end() + 8, processor.isRollPlaying() ? processor.rollPosition() + shown : 0.0); left = juce::jlimit (0.0, all - shown, newLeft); top = juce::jlimit (juce::jmin (127, rows() - 1), 127, newTop);
    bar.setRangeLimits (0, all, juce::dontSendNotification); bar.setCurrentRange (left, shown, juce::dontSendNotification); repaint();
}
void SongView::zoom (double factor, float x) { const double at = beatAt (x); wide = juce::jlimit (2.0, 400.0, wide * factor); look (at - (x - paper().getX()) / wide, top); }
void SongView::trouble (const juce::String& words) { juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::NoIcon).withTitle ("The Grand Marquee").withMessage (words).withButton ("OK").withAssociatedComponent (this), nullptr); }

void SongView::openFile (const juce::File& file)
{
    juce::FileInputStream in (file); Song fresh; juce::String wrong = "This file could not be opened.";
    if (in.openedOk()) wrong = in.getTotalLength() > 16 * 1024 * 1024 ? juce::String ("This file is too big for me.") : score::MusicXml::isScore (file.getFileName()) ? score::readScore (in, file.getFileNameWithoutExtension(), fresh) : Song::read (in, file.getFileNameWithoutExtension(), fresh);
    if (wrong.isNotEmpty()) { trouble (wrong); return; } const bool isScore = fresh.written != nullptr;
    processor.setSong (std::move (fresh), true); fetch(); if (isScore) showScore (true);
}
juce::File SongView::carried() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("The Grand Marquee"); }
juce::File SongView::carry()
{
    if (song.notes.empty()) return {}; const auto name = juce::File::createLegalFileName (song.name).trim(); const auto file = carried().getChildFile ((name.isEmpty() ? juce::String ("Song") : name) + ".mid");
    if (! carried().createDirectory() || ! file.deleteFile()) return {}; juce::FileOutputStream out (file); return out.openedOk() && song.write (out) ? file : juce::File();
}
void SongView::dragOut()
{   // once it is on a track the DAW plays it, so the song in here stops following: nobody wants to hear it twice
    const auto f = carry(); if (! f.existsAsFile()) return;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, &handle, [safe = juce::Component::SafePointer<SongView> (this)]
    {
        if (safe != nullptr && ! safe->getTopLevelComponent()->getScreenBounds().contains (juce::Desktop::getMousePosition())) { safe->processor.clock.on = false; safe->showSettings(); }
    });
}
void SongView::open()
{
    chooser = std::make_unique<juce::FileChooser> ("Open a MIDI file or a score", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mid;*.midi;*.kar;*.smf;*.musicxml;*.mxl;*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<SongView> (this)] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult() != juce::File()) safe->openFile (c.getResult()); });
}
void SongView::save()
{
    chooser = std::make_unique<juce::FileChooser> ("Save the song as a MIDI file", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (song.name.isEmpty() ? juce::String ("Song") : song.name) + " (edited).mid"), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [safe = juce::Component::SafePointer<SongView> (this)] (const juce::FileChooser& c)
    {
        auto file = c.getResult(); if (safe == nullptr || file == juce::File()) return; if (! isMidi (file.getFullPathName())) file = file.withFileExtension ("mid");
        juce::TemporaryFile fresh (file); bool good = false; { juce::FileOutputStream out (fresh.getFile()); good = out.openedOk() && safe->song.write (out); out.flush(); good = good && out.getStatus().wasOk(); }     // the old file goes only when the new one is whole
        if (! good || ! fresh.overwriteTargetFileWithTemporary()) safe->trouble ("The song could not be saved there. Try another folder.");
    });
}

// ---------------------------------------------------------------- edits
void SongView::keep (Song was)
{
    undos.push_back (std::move (was)); if (undos.size() > 60) undos.erase (undos.begin()); redos.clear(); back.setEnabled (true);
    if (! song.sameNotes (undos.back())) song.written = nullptr; song.builtIn = false; song.demo = song.demo && song.notes.size() == undos.back().notes.size() && std::equal (song.notes.begin(), song.notes.end(), undos.back().notes.begin(), [] (const Note& a, const Note& b) { return a.key == b.key && juce::exactlyEqual (a.at, b.at) && juce::exactlyEqual (a.length, b.length) && juce::exactlyEqual (a.touch, b.touch); });     // a new tempo alone leaves it ours
    processor.setSong (song, false); version = processor.getSongVersion(); lines = song.bars (song.end() + 512); look (left, top); showTouch();
}
void SongView::undo (bool forward)
{
    auto &out = forward ? redos : undos, &in = forward ? undos : redos; if (out.empty()) return;
    in.push_back (song); song = out.back(); out.pop_back(); chosen.assign (song.notes.size(), false); processor.setSong (song, false); version = processor.getSongVersion(); lines = song.bars (song.end() + 512); back.setEnabled (! undos.empty()); look (left, top); showTouch(); showSettings();
}
void SongView::tidyUp()
{
    const double s = step(); if (s <= 0 || song.notes.empty()) return; const auto was = song; const bool all = ! anySelected();
    for (size_t i = 0; i < song.notes.size(); ++i) if (all || chosen[i]) song.notes[i].at = juce::jmax (0.0, toGrid (song.notes[i].at));
    keep (was);
}
void SongView::remove()
{
    if (! anySelected()) return; const auto was = song; std::vector<Note> rest; for (size_t i = 0; i < song.notes.size(); ++i) if (! chosen[i]) rest.push_back (song.notes[i]);
    song.notes = std::move (rest); chosen.assign (song.notes.size(), false); keep (was);
}
void SongView::nudge (double beats, int keys)
{
    if (! anySelected()) return; const auto was = song;
    for (size_t i = 0; i < song.notes.size(); ++i) if (chosen[i]) { auto& n = song.notes[i]; n.at = juce::jmax (0.0, n.at + beats); n.key = juce::jlimit (0, 127, n.key + keys); }
    keep (was);
}
void SongView::showTouch()
{
    double sum = 0; int count = 0; for (size_t i = 0; i < song.notes.size(); ++i) if (chosen[i]) { sum += song.notes[i].touch * 127; ++count; }
    touch.setEnabled (count > 0); touch.setAlpha (count > 0 ? 1.0f : 0.55f); touch.setValue (count > 0 ? sum / count : 1, juce::dontSendNotification); touch.updateText();
}
void SongView::sound (int key, float hard)
{
    if (sounding >= 0 && sounding != key) processor.keys.noteOff (1, sounding, 0);
    if (key >= 0 && sounding != key && ! processor.isRollPlaying()) { processor.keys.noteOn (1, key, hard); sounding = key; } else if (key != sounding) sounding = -1;
}

// ---------------------------------------------------------------- mouse and keys
juce::Rectangle<float> SongView::paper() const { return getLocalBounds().toFloat().withTrimmedTop (toolbar + ruler).withTrimmedBottom (foot).withTrimmedLeft (names + 10).withTrimmedRight (12); }
double SongView::step() const { return steps[(size_t) juce::jlimit (0, (int) std::size (steps) - 1, grid.getSelectedId() - 1)]; }
int SongView::noteAt (juce::Point<float> p) const { if (paper().contains (p)) for (int i = (int) song.notes.size(); --i >= 0;) if (slot (song.notes[(size_t) i]).contains (p)) return i; return -1; }

void SongView::mouseMove (const juce::MouseEvent& e)
{
    const int i = noteAt (e.position); const bool edge = i >= 0 && slot (song.notes[(size_t) i]).getWidth() > 10 && e.position.x > slot (song.notes[(size_t) i]).getRight() - 6;
    setMouseCursor (edge ? juce::MouseCursor::LeftRightResizeCursor : i >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void SongView::mouseDown (const juce::MouseEvent& e)
{
    if (processor.isRecording()) return;
    grabKeyboardFocus(); doing = Doing::nothing; held = -1; const auto p = paper(); from = e.position; before = song;
    if (e.position.y > toolbar && e.position.y < p.getY() && e.position.x >= p.getX() - 4) { processor.playFrom (juce::jmax (0.0, toGrid (beatAt (e.position.x)))); repaint(); return; }
    if (! p.contains (e.position)) return;
    const int i = noteAt (e.position); const bool more = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (i < 0) { if (! more) std::fill (chosen.begin(), chosen.end(), false); doing = Doing::marking; mark = {}; }
    else
    {
        const auto n = (size_t) i; if (more) chosen[n] = ! chosen[n]; else if (! chosen[n]) { std::fill (chosen.begin(), chosen.end(), false); chosen[n] = true; }
        if (chosen[n]) { held = i; const auto r = slot (song.notes[n]); doing = r.getWidth() > 10 && e.position.x > r.getRight() - 6 ? Doing::stretching : Doing::moving; sound (song.notes[n].key, song.notes[n].touch); }
    }
    showTouch(); repaint();
}
void SongView::mouseDrag (const juce::MouseEvent& e)
{
    if (doing == Doing::marking)
    {
        mark = juce::Rectangle<float> (from, e.position).getIntersection (paper());
        for (size_t i = 0; i < song.notes.size(); ++i) chosen[i] = mark.intersects (slot (song.notes[i])) || (chosen[i] && e.mods.isShiftDown());
        showTouch(); repaint(); return;
    }
    if (held < 0 || e.getDistanceFromDragStart() < 3) return;
    const auto& grabbed = before.notes[(size_t) held]; const double by = (e.position.x - from.x) / wide, grain = step();
    double beats = 0; int keys = 0;
    if (doing == Doing::moving)
    {
        keys = juce::roundToInt ((from.y - e.position.y) / high); if (std::abs (e.position.x - from.x) >= 4) beats = toGrid (grabbed.at + by) - grabbed.at;
        for (size_t i = 0; i < before.notes.size(); ++i) if (chosen[i]) { beats = juce::jmax (beats, -before.notes[i].at); keys = juce::jlimit (-before.notes[i].key, 127 - before.notes[i].key, keys); }     // the whole group stops at the edge
    }
    else beats = juce::jmax (grain > 0 ? grain : 0.03, toGrid (grabbed.end() + by) - grabbed.at) - grabbed.length;
    for (size_t i = 0; i < before.notes.size(); ++i) if (chosen[i])
    {
        auto n = before.notes[i]; if (doing == Doing::moving) { n.at += beats; n.key += keys; } else n.length = juce::jmax (0.03, n.length + beats);
        song.notes[i] = n;
    }
    if (doing == Doing::moving) sound (song.notes[(size_t) held].key, song.notes[(size_t) held].touch);
    repaint();
}
void SongView::mouseUp (const juce::MouseEvent&)
{
    sound (-1, 0); const auto was = doing; doing = Doing::nothing; repaint(); if (was != Doing::moving && was != Doing::stretching) return;
    for (size_t i = 0; i < song.notes.size() && i < before.notes.size(); ++i)
    {
        const auto &a = song.notes[i], &b = before.notes[i];
        if (a.key != b.key || ! juce::approximatelyEqual (a.at, b.at) || ! juce::approximatelyEqual (a.length, b.length)) { keep (before); return; }
    }
}
void SongView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (processor.isRecording() || ! paper().contains (e.position)) return; sound (-1, 0); doing = Doing::nothing; held = -1;
    if (const int i = noteAt (e.position); i >= 0) { std::fill (chosen.begin(), chosen.end(), false); chosen[(size_t) i] = true; remove(); return; }
    const auto was = song; Note n; const double s = step(), at = juce::jmax (0.0, beatAt (e.position.x)); n.at = s > 0 ? std::floor (at / s + 1.0e-6) * s : at; n.length = s > 0 ? s : 0.5; n.key = keyAt (e.position.y);
    if (! song.notes.empty()) { const auto near = std::min_element (song.notes.begin(), song.notes.end(), [&] (const Note& a, const Note& b) { return std::abs (a.at - n.at) < std::abs (b.at - n.at); }); n.track = near->track; n.channel = near->channel; n.touch = near->touch; }     // played like its neighbour
    song.notes.push_back (n); chosen.assign (song.notes.size(), false); chosen.back() = true; keep (was);
}
void SongView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown()) { zoom (std::exp (w.deltaY * 1.5), juce::jmax (paper().getX(), e.position.x)); return; }
    const bool sideways = e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY); const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
    if (sideways) look (left - d * 300 / wide, top); else if (! juce::exactlyEqual (d, 0.0f)) look (left, top + (d > 0 ? 1 : -1) * juce::jmax (1, juce::roundToInt (std::abs (d) * 60 / high)));
}
bool SongView::keyPressed (const juce::KeyPress& k)
{
    using K = juce::KeyPress; const auto mods = k.getModifiers(); const int c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
    if (mods.isCommandDown())
    {
        if (processor.isRecording()) return true;
        if (c == 'z') { undo (mods.isShiftDown()); return true; } if (c == 'y') { undo (true); return true; }
        if (scoreShown) return false; if (c == 'a') { std::fill (chosen.begin(), chosen.end(), true); showTouch(); repaint(); return true; }
        return false;
    }
    if (k.isKeyCode (K::spaceKey)) return ! ours() && spaceBar();
    if (scoreShown) return music.key (k);
    if (processor.isRecording()) return false; if (c == 'q') { tidyUp(); return true; }
    if (k.isKeyCode (K::deleteKey) || k.isKeyCode (K::backspaceKey)) { remove(); return true; }
    const double s = step() > 0 ? step() : 0.05;
    if (k.isKeyCode (K::upKey)) { nudge (0, mods.isShiftDown() ? 12 : 1); return true; } if (k.isKeyCode (K::downKey)) { nudge (0, mods.isShiftDown() ? -12 : -1); return true; }
    if (k.isKeyCode (K::leftKey)) { nudge (-s, 0); return true; } if (k.isKeyCode (K::rightKey)) { nudge (s, 0); return true; }
    return false;
}

// ---------------------------------------------------------------- the picture
void SongView::move()
{
    if (version != processor.getSongVersion() && doing == Doing::nothing)
    {
        if (processor.getSongVersion() == processor.getRecordedVersion())                       // a recording was added
        { undos.push_back (song); redos.clear(); back.setEnabled (true); song = processor.getSong(); version = processor.getSongVersion(); chosen.assign (song.notes.size(), false); lines = song.bars (song.end() + 512); look (juce::jmax (0.0, processor.startsFrom()), top); showTouch(); }
        else fetch();                                                                           // a session was loaded
    }
    const bool nowRecording = processor.isRecording(); if (nowRecording) { take = processor.getTake(); if (! scoreShown) repaint(); } else take.clear();
    if (nowRecording != wasRecording) { wasRecording = nowRecording; if (nowRecording) std::fill (chosen.begin(), chosen.end(), false); rec.setToggleState (nowRecording, juce::dontSendNotification); showTouch(); for (auto* c : std::initializer_list<juce::Component*> { &tempo, &fresh, &load, &store, &moonlight, &tidy, &handle }) c->setEnabled (! nowRecording); back.setEnabled (! nowRecording && ! undos.empty()); }
    if (const double t = processor.clock.tempo(); ! juce::approximatelyEqual (t, led)) { led = t; showSettings(); } tempo.setEnabled (! nowRecording && led <= 0);          // while the DAW leads, this shows its tempo
    const bool now = processor.isRollPlaying(); if (const juce::String words = now ? "Stop" : "Play"; play.getButtonText() != words) play.setButtonText (words);
    const double at = now ? processor.rollPosition() : processor.startsFrom(); const auto p = paper();
    if (now && doing == Doing::nothing && (at > left + p.getWidth() / wide * 0.96 || at < left)) look (at - p.getWidth() / wide * 0.04, top);      // turn the page
    if (const float x = xOf (at); ! juce::approximatelyEqual (x, shownAt) || now != playing) { shownAt = x; playing = now; if (! scoreShown) repaint(); }
    showMusic();
}
bool SongView::spaceBar()
{
    if (! ours() && processor.clock.tempo() > 0) return false;                               // the DAW leads: its own play and stop
    processor.playRoll (! processor.isRollPlaying()); move(); return true;
}
void SongView::setTall (bool t) { tall = t; height.setButtonText (t ? "Shorter" : "Taller"); }
void SongView::resized()
{
    int at = 12; auto low = [&] (juce::Component& c, int w, int gap = 5) { c.setBounds (at, getHeight() - 36, w, 26); at += w + gap; };
    low (tempo, 122); low (beat, 118); low (loud, 86); low (swing, 92); low (click, 50); if (sync.isVisible()) low (sync, 78, 14); else at += 13; low (grid, 92); low (tidy, 48); low (touch, 88, 18); low (farther, 26); low (closer, 26, 10); bar.setBounds (at, getHeight() - 30, getWidth() - at - 14, 14);
    int x = getWidth() - 12; auto place = [&] (juce::Component& c, int w) { x -= w; c.setBounds (x, 9, w, 26); x -= 5; };
    place (close, 58); place (height, 64); place (handle, 112); place (store, 86); place (load, 86); place (moonlight, 84); place (fresh, 50); place (sheet, 58); place (back, 54); play.setBounds (12, 9, 58, 26); rec.setBounds (75, 9, 66, 26); music.setBounds (paper().withTop (toolbar).withLeft (paper().getX() - names).toNearestInt()); fit();
}
void Handle::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1); g.setColour (gold.withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f)); g.fillRoundedRectangle (r, 5); g.setColour (ink); g.drawRoundedRectangle (r, 5, 1.6f);
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) g.fillRect (r.getX() + 8 + (float) i * 5, r.getY() + 6.5f + (float) j * 5, 2.4f, 2.4f);          // something to hold on to
    g.setFont (Fonts::of (fonts.label, 15)); g.drawText ("Drag to DAW", r.withTrimmedLeft (18), juce::Justification::centred, false);
}
void SongView::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat().reduced (1.5f), p = paper(); const double until = beatAt (p.getRight());
    g.setColour (wood); g.fillRoundedRectangle (all, 9); g.setColour (ink); g.drawRoundedRectangle (all, 9, 3); g.setColour (gold.withAlpha (0.6f)); g.drawRoundedRectangle (all.reduced (4), 6, 1);
    g.setColour (cream); g.setFont (Fonts::of (fonts.title, 18)); g.drawText (song.name, juce::Rectangle<int> (152, 9, juce::jmax (10, back.getX() - 160), 26), juce::Justification::centredLeft, true);
    for (auto* c : { &touch, &loud, &swing }) if (c->isVisible()) g.fillRect (c->getBounds());
    const auto sheet = p.withTop (p.getY() - ruler).withLeft (p.getX() - names); g.setColour (paperColour); g.fillRect (sheet);

    {   // the notes on the paper
        juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (p.toNearestInt());
        for (int k = top; k >= 0 && yOf (k) < p.getBottom(); --k) { if (juce::MidiMessage::isMidiNoteBlack (k)) { g.setColour (ink.withAlpha (0.075f)); g.fillRect (p.getX(), yOf (k), p.getWidth(), high); } if (k % 12 == 0) { g.setColour (ink.withAlpha (0.30f)); g.fillRect (p.getX(), yOf (k) + high - 0.5f, p.getWidth(), 1.0f); } }
        double s = step() > 0 ? step() : 1; while (s * wide < 7) s *= 2; 
        if (until - left < 2000) for (auto i = (juce::int64) (left / s); (double) i * s < until; ++i) { const double b = (double) i * s; g.setColour (ink.withAlpha (std::abs (b - std::round (b)) < 1.0e-6 ? 0.17f : 0.08f)); g.fillRect (xOf (b), p.getY(), 1.0f, p.getHeight()); }
        for (double b : lines) if (b >= left && b <= until) { g.setColour (red.withAlpha (0.45f)); g.fillRect (xOf (b) - 0.5f, p.getY(), 1.6f, p.getHeight()); }
        const bool on = processor.isRollPlaying(); const double at = on ? processor.rollPosition() : -1;
        for (size_t i = 0; i < song.notes.size(); ++i)
        {
            const auto& n = song.notes[i]; const auto r = slot (n); if (r.getRight() < p.getX() || r.getX() > p.getRight() || r.getBottom() < p.getY() || r.getY() > p.getBottom()) continue;
            const auto hole = r.reduced (0.5f, high * 0.10f); const float round = juce::jmin (hole.getHeight() * 0.5f, 5.0f);
            g.setColour (on && at >= n.at && at < n.end() ? gold.darker (0.1f) : chosen[i] ? red : ink.withAlpha (0.42f + 0.58f * n.touch)); g.fillRoundedRectangle (hole, round);
            if (chosen[i]) { g.setColour (ink); g.drawRoundedRectangle (hole, round, 1.4f); }
        }
        for (auto n : take) { if (n.length <= 0) n.length = juce::jmax (0.03, processor.rollPosition() - n.at); const auto hole = slot (n).reduced (0.5f, high * 0.10f); g.setColour (red); g.fillRoundedRectangle (hole, juce::jmin (hole.getHeight() * 0.5f, 5.0f)); }      // coming in now
        if (doing == Doing::marking && ! mark.isEmpty()) { g.setColour (red.withAlpha (0.15f)); g.fillRect (mark); g.setColour (red); g.drawRect (mark, 1.2f); }
    }
    {   // the ruler, with where it starts and where it is
        const auto r = p.withTop (p.getY() - ruler).withHeight (ruler); juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (r.getUnion (p).toNearestInt()); g.setColour (ink); g.fillRect (r); g.setFont (Fonts::of (fonts.label, 13));
        float free = -100; for (size_t i = 0; i < lines.size(); ++i) if (const float x = xOf (lines[i]); x > p.getX() - 40 && x < p.getRight() && x > free) { g.setColour (cream); g.fillRect (x, r.getY() + 4, 1.4f, ruler - 4); g.drawText (juce::String ((int) i + 1), juce::Rectangle<float> (x + 4, r.getY(), 40, ruler), juce::Justification::centredLeft, false); free = x + 34; }
        const float s = xOf (processor.startsFrom()); juce::Path flag; flag.addTriangle (s, r.getY() + 3, s, r.getBottom() - 1, s + 11, r.getCentreY()); g.setColour (gold); g.fillPath (flag); g.setColour (red); g.fillRect (s - 0.7f, p.getY(), 1.4f, p.getHeight());
        if (processor.isRollPlaying()) { const float x = xOf (processor.rollPosition()); g.setColour (red); g.fillRect (x - 1.2f, r.getY(), 2.6f, r.getHeight() + p.getHeight()); }
    }
    {   // the key names at the side
        juce::Graphics::ScopedSaveState save (g); const juce::Rectangle<float> side (p.getX() - names, p.getY(), names, p.getHeight()); g.reduceClipRegion (side.toNearestInt()); g.setColour (cream); g.fillRect (side);
        for (int k = top; k >= 0 && yOf (k) < p.getBottom(); --k) if (juce::MidiMessage::isMidiNoteBlack (k)) { g.setColour (ink); g.fillRect (side.getX(), yOf (k), names * 0.55f, high); }
        g.setFont (Fonts::of (fonts.label, 12)); for (int k = 0; k <= top; k += 12) { g.setColour (ink.withAlpha (0.5f)); g.fillRect (side.getX(), yOf (k) + high - 0.5f, names, 1.0f); g.setColour (red); g.drawText ("C" + juce::String (k / 12 - 1), juce::Rectangle<float> (side.getX(), yOf (k) + high - 12.5f, names - 3, 12), juce::Justification::centredRight, false); }
        g.setColour (ink); g.fillRect (side.getRight() - 1.5f, side.getY(), 1.5f, side.getHeight());
    }
    g.setColour (ink); g.drawRect (sheet, 1.6f);
}
}
