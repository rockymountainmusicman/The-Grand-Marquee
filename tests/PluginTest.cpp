// Draws the panel to PNG, checks the plugin itself, and records the listening clip.   PluginTest <folder>
#include "PluginEditor.h"
#include "ScoreTest.h"
#include "SyncTest.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c, m) do { if (! (c)) { std::printf ("FAIL: %s\n", juce::String (m).toRawUTF8()); ++fails; } } while (0)
using M = juce::MidiMessage;
static void set (MarqueeProcessor& p, const char* id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); }
static juce::AudioBuffer<float> play (MarqueeProcessor& p, const juce::MidiBuffer& notes, int total, int size = 512, int channels = 2)
{
    juce::AudioBuffer<float> all (channels, total); 
    for (int at = 0; at < total; at += size) { const int n = juce::jmin (size, total - at); juce::AudioBuffer<float> b (channels, n); juce::MidiBuffer m; m.addEvents (notes, at, n, -at); p.processBlock (b, m); for (int c = 0; c < channels; ++c) all.copyFrom (c, at, b, c, 0, n); }
    return all;
}
struct Head final : juce::AudioPlayHead { double beat = 0, bpm = 120; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm (bpm); i.setPpqPosition (beat); i.setIsPlaying (true); return i; } };

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "panels"); dir.createDirectory();
    juce::MidiBuffer chord; for (int k : { 48, 55, 60, 64 }) { chord.addEvent (M::noteOn (1, k, 0.8f), 100); chord.addEvent (M::noteOff (1, k), 48000); }
    for (double rate : { 44100.0, 48000.0, 96000.0 }) for (int size : { 32, 333, 2048 })
    {
        MarqueeProcessor p; p.setPlayConfigDetails (0, 2, rate, size); p.prepareToPlay (rate, size); set (p, "room", 0); const auto y = play (p, chord, 144000, size);
        CHECK (y.getMagnitude (0, 0, 100) < 1e-6f && y.getMagnitude (0, 100, 200) > 1e-4f, "the first note sounds at once and on time"); CHECK (y.getMagnitude (0, 0, 144000) < 1.0f, "no overload"); if (rate < 50000) CHECK (y.getMagnitude (0, 130000, 14000) < 1e-3f, "it stops");
    }
    {   // mono, session, junk, keys and pedal
        MarqueeProcessor m; m.setPlayConfigDetails (0, 1, 48000, 512); m.prepareToPlay (48000, 512); CHECK (play (m, chord, 24000, 512, 1).getMagnitude (0, 0, 24000) > 0.02f, "mono");
        MarqueeProcessor a, b; a.applyPreset (8); set (a, "size", 333); juce::MemoryBlock s; a.getStateInformation (s); b.setStateInformation (s.getData(), (int) s.getSize());
        for (auto* q : a.getParameters()) CHECK (std::abs (q->getValue() - b.getParameters()[q->getParameterIndex()]->getValue()) < 1e-5f, "session: " + q->getName (40)); b.setStateInformation ("junk", 4);
        for (auto* q : { &a, &b }) { q->setPlayConfigDetails (0, 2, 48000, 512); q->prepareToPlay (48000, 512); } const auto x = play (a, chord, 48000), y = play (b, chord, 48000); bool same = true; for (int i = 0; i < 48000; ++i) same &= juce::exactlyEqual (x.getSample (0, i), y.getSample (0, i)); CHECK (same, "a session sounds the same again");
        CHECK (a.apvts.getRawParameterValue ("size")->load() == 333.0f, "size kept");
        MarqueeProcessor c; c.setPlayConfigDetails (0, 2, 48000, 512); c.prepareToPlay (48000, 512); c.keys.noteOn (1, 60, 1.0f); CHECK (play (c, {}, 9600).getMagnitude (0, 0, 9600) > 0.03f, "the keys on the panel play"); c.keys.noteOff (1, 60, 0); play (c, {}, 96000); CHECK (play (c, {}, 9600).getMagnitude (0, 0, 9600) < 1e-4f, "and let go");
        c.keys.noteOn (1, 60, 1.0f); play (c, {}, 4800); c.reset(); play (c, {}, 96000); CHECK (play (c, {}, 9600).getMagnitude (0, 0, 9600) < 1e-4f, "reset silences");
    }
    {   // choosing another piano while playing: how long until it plays
        MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 256); p.prepareToPlay (48000, 256); double worst = 0; juce::MidiBuffer note; note.addEvent (M::noteOn (1, 60, 0.7f), 0);
        for (int i = 0; i < 12; ++i) { p.choosePiano (0, (i + 1) % marquee::numPianos); const auto t = juce::Time::getMillisecondCounterHiRes(); while (! p.isReady() && juce::Time::getMillisecondCounterHiRes() - t < 3000) { play (p, i % 2 ? note : juce::MidiBuffer(), 256, 256); juce::Thread::sleep (2); } worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - t); }
        std::printf ("  a new piano plays after at most %.0f ms\n", worst); CHECK (worst < 2000, "pianos arrive");
        juce::MemoryBlock s; p.getStateInformation (s); std::printf ("  a session takes %d bytes\n", (int) s.getSize());
    }
    for (int i = 0; i < MarqueeProcessor().getNumPresets(); ++i)
    {   // every preset: loudness and cost
        MarqueeProcessor p; p.applyPreset (i); p.setPlayConfigDetails (0, 2, 48000, 256); p.prepareToPlay (48000, 256); juce::MidiBuffer held; for (int k : { 48, 55, 60, 64 }) held.addEvent (M::noteOn (1, k, 0.75f), 0);
        const auto t = juce::Time::getMillisecondCounterHiRes(); const auto y = play (p, held, 192000, 256); const double ms = juce::Time::getMillisecondCounterHiRes() - t; const float db = juce::Decibels::gainToDecibels (y.getRMSLevel (0, 0, 192000)), top = juce::Decibels::gainToDecibels (y.getMagnitude (0, 192000));
        std::printf ("  %-22s %6.1f dB, peak %5.1f, %4.1f%% of one core\n", p.getPresetName (i).toRawUTF8(), db, top, ms / 40); CHECK (db > -32 && db < -11 && top < -0.05f, p.getPresetName (i) + " level");
    }
    {   // the panel
        MarqueeProcessor q; q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (q.createEditor()));
        auto shot = [&] (const char* name, float scale) { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, scale), o); };
        shot ("first", 1.5f); q.applyPreset (9); set (q, "blend", 50); set (q, "second", 4); for (int k : { 48, 55, 60, 64, 72 }) q.keys.noteOn (1, k, 0.8f); for (int i = 0; i < 45; ++i) { play (q, {}, 1600); ed->step (1 / 30.0f); } shot ("lights", 1.5f); ed->setSize (660, 479); shot ("small", 1.0f);
    }
    {   // MIDI files: read, play in time, edit while playing, save, session
        using marquee::Song; auto bytes = [] (const Song& s) { juce::MemoryOutputStream o; CHECK (s.write (o), "a song writes"); return o.getMemoryBlock(); };
        juce::MidiFile file; file.setTicksPerQuarterNote (480); juce::MidiMessageSequence lead, tune, drums; auto add = [] (juce::MidiMessageSequence& t, M m, double tick) { m.setTimeStamp (tick); t.addEvent (m); };
        add (lead, M::tempoMetaEvent (500000), 0); add (lead, M::timeSignatureMetaEvent (3, 4), 0); add (lead, M::tempoMetaEvent (1000000), 960); add (tune, M::textMetaEvent (3, "Piano"), 0);
        for (int i = 0; i < 4; ++i) { add (tune, M::noteOn (2, 60 + i, (juce::uint8) (40 + i * 20)), i * 480); add (tune, M::noteOff (2, 60 + i), i * 480 + 240); } add (tune, M::controllerEvent (2, 64, 127), 100); add (tune, M::controllerEvent (2, 64, 0), 1800);
        add (drums, M::noteOn (10, 36, 0.9f), 0); add (drums, M::noteOff (10, 36), 100); for (auto* t : { &lead, &tune, &drums }) file.addTrack (*t);
        juce::MemoryOutputStream raw; file.writeTo (raw); Song s; { juce::MemoryInputStream in (raw.getMemoryBlock(), true); CHECK (Song::read (in, "Test", s).isEmpty(), "a MIDI file opens"); }
        CHECK (s.notes.size() == 4 && s.tracks == 3 && std::abs (s.notes[3].at - 3) < 1e-9 && std::abs (s.notes[3].length - 0.5) < 1e-9 && s.notes[1].channel == 2 && s.notes[2].touch > 0.62f && s.notes[2].touch < 0.64f, "the notes are right"); CHECK (s.bars (7).size() == 3, "bars of three");
        Song again; { const auto b = bytes (s); juce::MemoryInputStream in (b, false); CHECK (Song::read (in, "Test", again).isEmpty(), "a saved file opens"); } CHECK (again.notes.size() == 4 && again.extras.size() == s.extras.size() && bytes (again) == bytes (s), "saving keeps everything"); bool kept = false; for (const auto& e : again.extras) kept |= e.track == 2 && e.message.isNoteOn (true) && e.message.getNoteNumber() == 36; CHECK (kept, "the drums stay in the file");
        for (const char* junk : { "", "MThd", "not a midi file at all, sorry" }) { juce::MemoryInputStream in (junk, std::strlen (junk), false); Song x; CHECK (Song::read (in, "x", x).isNotEmpty(), "junk is refused"); }

        MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 480); p.prepareToPlay (48000, 480); p.setSong (s, true); p.playRoll (true); std::array<int, 4> seen { -1, -1, -1, -1 };
        for (int b = 0; b < 500; ++b) { play (p, {}, 480, 480); for (int i = 0; i < 4; ++i) if (seen[(size_t) i] < 0 && p.keys.isNoteOn (1, 60 + i)) seen[(size_t) i] = b * 10; CHECK (! p.keys.isNoteOn (1, 36), "the drums are not played on the piano"); }
        CHECK (std::abs (seen[1] - seen[0] - 500) <= 10 && std::abs (seen[2] - seen[0] - 1000) <= 10 && std::abs (seen[3] - seen[2] - 1000) <= 10, "notes on time through a tempo change"); CHECK (! p.isRollPlaying(), "the song ends");
        p.playFrom (2); p.playRoll (true); play (p, {}, 960, 480); CHECK (p.keys.isNoteOn (1, 62) && ! p.keys.isNoteOn (1, 60), "it plays from where you click");
        auto edit = s; edit.notes[2].key = 70; p.setSong (edit, false); play (p, {}, 960, 480); CHECK (p.isRollPlaying() && ! p.keys.isNoteOn (1, 62), "an edit while playing leaves nothing down"); p.playFrom (2); play (p, {}, 960, 480); CHECK (p.keys.isNoteOn (1, 70), "the edited note plays"); p.playRoll (false); play (p, {}, 960, 480); for (int k = 0; k < 128; ++k) CHECK (! p.keys.isNoteOn (1, k), "a key stays down");

        juce::MemoryBlock state; p.getStateInformation (state); MarqueeProcessor q; q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (! q.getSong().builtIn && q.getSong().name == "Test" && bytes (q.getSong()) == bytes (edit), "the song is in the session");
        const auto preset = juce::File::createTempFile ("ufxpreset"); CHECK (ufx::UserPresets::save (p, "The Grand Marquee", preset), "a preset saves"); MarqueeProcessor r; r.setSong (s, true); CHECK (ufx::UserPresets::load (r, "The Grand Marquee", preset).isEmpty() && bytes (r.getSong()) == bytes (s), "a preset leaves the song alone"); preset.deleteFile();
        MarqueeProcessor().getStateInformation (state); q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (q.getSong().builtIn, "an untouched session has Moonlight");

        // the paper roll itself, with a real mouse's worth of events
        MarqueeProcessor w; w.setPlayConfigDetails (0, 2, 48000, 512); w.prepareToPlay (48000, 512); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w.createEditor())); auto& v = ed->getSongView();
        auto shot = [&] (const char* name) { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), o); };
        ed->showSong (true); w.playFrom (8); w.playRoll (true); play (w, {}, 60000); ed->step (0.03f); shot ("roll"); w.playRoll (false); play (w, {}, 512); w.playFrom (0);
        const auto midi = juce::File::createTempFile ("mid"); { juce::FileOutputStream o (midi); s.write (o); } ed->filesDropped ({ midi.getFullPathName() }, 0, 0); midi.deleteFile(); CHECK (w.getSong().notes.size() == 4, "a dropped file opens");
        auto mouse = [&] (juce::Point<float> a, juce::Point<float> b, int clicks) { const auto t = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), b, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &v, &v, t, a, t, clicks, a != b); };
        auto drag = [&] (juce::Point<float> a, juce::Point<float> b) { v.mouseDown (mouse (a, a, 1)); v.mouseDrag (mouse (a, b, 1)); v.mouseUp (mouse (a, b, 1)); };
        const auto area = v.paperForTests(); auto spot = [&] (double beat, int key) { return v.spotForTests (beat, key); }; CHECK (area.contains (spot (0.1, 60)), "the notes are in sight");
        drag (spot (1.1, 61), spot (2.1, 64)); auto now = w.getSong(); CHECK (now.notes[1].key == 64 && std::abs (now.notes[1].at - 2) < 1e-6, "a note moves"); drag (spot (0.5, 60).translated (-2, 0), spot (1.0, 60).translated (-2, 0)); now = w.getSong(); CHECK (std::abs (now.notes[0].length - 1) < 1e-6 && now.notes[0].key == 60, "a note stretches");
        v.mouseDoubleClick (mouse (spot (3.6, 58), spot (3.6, 58), 2)); now = w.getSong(); CHECK (now.notes.size() == 5 && now.notes[4].key == 58 && std::abs (now.notes[4].at - 3.5) < 1e-6 && now.notes[4].channel == 2, "a note is added"); shot ("edited");
        v.mouseDoubleClick (mouse (spot (3.6, 58), spot (3.6, 58), 2)); CHECK (w.getSong().notes.size() == 4, "a note is removed"); const juce::KeyPress z ('z', juce::ModifierKeys::commandModifier, 0); for (int i = 0; i < 4; ++i) v.keyPressed (z); CHECK (bytes (w.getSong()) == bytes (s), "undo goes all the way back");
        v.keyPressed ({ 'a', juce::ModifierKeys::commandModifier, 0 }); v.keyPressed (juce::KeyPress (juce::KeyPress::upKey)); CHECK (w.getSong().notes[0].key == 61 && w.getSong().notes[3].key == 64, "arrows move the chosen notes"); ed->showSong (true, true); shot ("tall"); play (w, {}, 96000); for (int k = 0; k < 128; ++k) CHECK (! w.keys.isNoteOn (1, k), "the roll leaves no key down");
    }
    synctest::all<MarqueeProcessor, marquee::Song> ([] (bool ok, const juce::String& what) { CHECK (ok, "sync: " + what); }, [] (auto& p) { return p.isRollPlaying(); }, [] (auto& p) { return p.rollPosition(); }, [] (auto& p, bool go) { p.playRoll (go); });
    {   // the song to drag out, and our Moonlight, which does not start by itself
        MarqueeProcessor w; w.setPlayConfigDetails (0, 2, 48000, 480); w.prepareToPlay (48000, 480); synctest::Daw daw; daw.playing = true; w.setPlayHead (&daw); play (w, {}, 4800, 480); CHECK (! w.isRollPlaying(), "sync: Moonlight waits to be asked"); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w.createEditor())); ed->showSong (true); ed->step (0.03f);
        const auto out = ed->getSongView().carry(); juce::MemoryBlock b; juce::MemoryOutputStream o; w.getSong().write (o); CHECK (out.getFileName() == w.getSong().name + ".mid" && out.loadFileAsData (b) && b == o.getMemoryBlock(), "the file to drag out is the song"); CHECK (! ed->isInterestedInFileDrag ({ out.getFullPathName() }), "it is not dropped on itself"); out.deleteFile();
        juce::FileOutputStream f (dir.getChildFile ("sync.png")); f.setPosition (0); f.truncate(); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), f); w.setPlayHead (nullptr);
    }
    {   // the space bar: in our own window from any page, in a DAW only when the DAW does not lead
        const juce::KeyPress bar (juce::KeyPress::spaceKey); auto make = [] (bool ours) { juce::AudioProcessor::setTypeOfNextNewPlugin (ours ? juce::AudioProcessor::wrapperType_Standalone : juce::AudioProcessor::wrapperType_VST3); auto w = std::make_unique<MarqueeProcessor>(); juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined); w->setPlayConfigDetails (0, 2, 48000, 480); w->prepareToPlay (48000, 480); return w; };
        for (bool page : { false, true })
        {
            auto w = make (true); juce::Component window; window.setSize (1100, 800); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w->createEditor())); window.addAndMakeVisible (*ed); ed->showSong (page); auto& ear = ed->getSpaceForTests();
           #if ! JUCE_LINUX                                          // the build machine's Linux display has no window manager, and no window opens without one
            window.addToDesktop (juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowAppearsOnTaskbar); window.setVisible (true);
           #endif
            auto press = [&] { if (auto* peer = window.getPeer()) peer->handleKeyPress (bar); else ear.keyPressed (bar, &window); }; auto lift = [&] { if (auto* peer = window.getPeer()) peer->handleKeyUpOrDown (false); else ear.keyStateChanged (false, &window); };
            press(); CHECK (w->isRollPlaying(), "space: it plays"); press(); CHECK (w->isRollPlaying(), "space: held down it counts once"); lift(); press(); CHECK (! w->isRollPlaying(), "space: it stops"); lift();
            w->record(); press(); CHECK (! w->isRollPlaying(), "space: it ends a recording"); lift(); window.removeChildComponent (ed.get()); press(); CHECK (! w->isRollPlaying(), "space: a closed panel hears nothing");
        }
        auto w = make (false); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w->createEditor())); synctest::Daw daw; w->setPlayHead (&daw); play (*w, {}, 480, 480); CHECK (! ed->keyPressed (bar), "space: not without the page"); ed->showSong (true); CHECK (! ed->keyPressed (bar) && ! ed->getSongView().keyPressed (bar) && ! w->isRollPlaying(), "space: left to the DAW that leads");
        w->clock.on = false; CHECK (ed->getSongView().keyPressed (bar) && w->isRollPlaying() && ed->keyPressed (bar) && ! w->isRollPlaying(), "space: ours again with Sync off"); w->setPlayHead (nullptr);
    }
    {   // sheet music
        scoretest::all<marquee::Song> ([] (bool ok, const juce::String& what) { CHECK (ok, "score: " + what); });
        MarqueeProcessor w; w.setPlayConfigDetails (0, 2, 48000, 512); w.prepareToPlay (48000, 512); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w.createEditor())); auto& v = ed->getSongView(); auto& page = v.getScoreForTests();
        auto shot = [&] (const char* name) { juce::MessageManager::getInstance()->runDispatchLoopUntil (120); auto f = dir.getChildFile (juce::String (name) + ".png"); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), o); };
        ed->showSong (true); v.showScore (true); ed->step (0.03f); CHECK (page.isVisible() && page.engravingForTests().systems.size() > 1, "Moonlight as sheet music"); w.playFrom (17); w.playRoll (true); play (w, {}, 48000); ed->step (0.03f); shot ("score"); const auto band = page.bandForTests(); play (w, {}, 96000); ed->step (0.03f); CHECK (band != page.bandForTests() && ! page.bandForTests().isEmpty(), "the music is followed"); w.playRoll (false); play (w, {}, 512); ed->step (0.03f);
        { const auto t = juce::Time::getCurrentTime(); const auto& y = page.engravingForTests().systems[0]; const float s = page.getSpace(); const juce::Point<float> at (y.slots[4].x * s + 4, (y.y + y.top + 2) * s); w.playFrom (0); ed->step (0.03f); page.key (juce::KeyPress (juce::KeyPress::homeKey)); page.mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &page, &page, t, at, t, 1, false)); CHECK (w.startsFrom() > 0.1 && w.startsFrom() < 16, "a click on a note plays from there"); }
        const auto file = juce::File::createTempFile ("musicxml"); file.replaceWithText (scoretest::xml()); CHECK (ed->isInterestedInFileDrag ({ file.getFullPathName() }), "a score can be dropped"); ed->filesDropped ({ file.getFullPathName() }, 0, 0); file.deleteFile(); ed->step (0.03f); CHECK (w.getSong().written != nullptr && w.getSong().name == "Test Rag", "a dropped score opens"); shot ("score-file");
        juce::MemoryBlock state; w.getStateInformation (state); MarqueeProcessor q; q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (q.getSong().written != nullptr && q.showScore, "the score is in the session"); std::unique_ptr<MarqueeEditor> ed2 (dynamic_cast<MarqueeEditor*> (q.createEditor())); CHECK (ed2->getSongView().getScoreForTests().isVisible(), "and shown again"); MarqueeProcessor().getStateInformation (state); q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (! q.showScore && q.getSong().written == nullptr, "another session has none");
        const auto before = w.getSong().notes.size(); v.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); v.keyPressed ({ 'q', 0, 'q' }); CHECK (w.getSong().notes.size() == before && w.getSong().written != nullptr, "keys do not edit behind the page"); v.showScore (false); v.keyPressed ({ 'a', juce::ModifierKeys::commandModifier, 0 }); v.keyPressed (juce::KeyPress (juce::KeyPress::upKey)); CHECK (w.getSong().written == nullptr, "an edited song is written anew"); v.showScore (true); v.keyPressed ({ 'z', juce::ModifierKeys::commandModifier, 0 }); CHECK (w.getSong().written != nullptr, "undo brings the score back"); ed->step (0.03f);
    }
    {   // the rhythm box and the recorder
        using namespace marquee; for (const auto& b : beats()) for (const auto& l : b.lines) CHECK (l.steps == nullptr || (int) std::strlen (l.steps) == b.length(), juce::String (b.name) + " has the wrong length");
        juce::AudioBuffer<float> tour (2, 0); auto hits = [] (const juce::AudioBuffer<float>& y, double seconds) { return y.getMagnitude (0, (int) (seconds * 48000), 1500); };
        for (int i = 1; i < (int) beats().size(); ++i)
        {
            MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512); p.setSong (Song::fresh (120, beats()[(size_t) i].beats), true); p.beat = i; p.playRoll (true); const auto y = play (p, {}, 48000 * 4); std::printf ("  beat: %-12s %.1f dB, peak %.2f\n", beats()[(size_t) i].name, juce::Decibels::gainToDecibels (y.getRMSLevel (0, 0, y.getNumSamples())), y.getMagnitude (0, y.getNumSamples()));
            CHECK (p.isRollPlaying() && y.getMagnitude (0, y.getNumSamples()) > 0.1f && y.getMagnitude (0, y.getNumSamples()) < 0.95f, "a beat plays along on an empty song"); p.playRoll (false); play (p, {}, 96000); CHECK (play (p, {}, 4800).getMagnitude (0, 4800) < 1e-5f, "the beat stops");
            const int at = tour.getNumSamples(); tour.setSize (2, at + y.getNumSamples(), true, true); for (int c = 0; c < 2; ++c) tour.copyFrom (c, at, y, c, 0, y.getNumSamples());
        }
        { auto f = dir.getChildFile ("Beats.wav"); f.deleteFile(); std::unique_ptr<juce::OutputStream> o (f.createOutputStream()); juce::WavAudioFormat().createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (16))->writeFromAudioSampleBuffer (tour, 0, tour.getNumSamples()); }
        CHECK (std::abs (swung (0.5, 1) - 2.0 / 3) < 1e-9 && std::abs (swung (3.5, 0) - 3.5) < 1e-9 && std::abs (swung (7, 0.7) - 7) < 1e-9, "swing");
        for (float w : { 0.0f, 1.0f }) { MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 333); p.prepareToPlay (48000, 333); p.setSong (Song::fresh (60, 4), true); p.beat = 1; p.beatSwing = w; p.playFrom (4); p.playRoll (true); auto y = play (p, {}, 48000 * 3, 333); CHECK (hits (y, 0) > 0.1f && hits (y, 1) > 0.05f, "kick and snare"); for (int i = y.getNumSamples(); --i > 0;) y.setSample (0, i, y.getSample (0, i) - y.getSample (0, i - 1)); const float straight = y.getMagnitude (0, 24000, 1500), late = y.getMagnitude (0, 32000, 1500); CHECK (w < 0.5f ? straight > 5 * late : late > 5 * straight, "the off-beat is where Swing puts it"); }

        MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 480); p.prepareToPlay (48000, 480); int last = -1; auto wait = [&] { for (int i = 0; i < 200 && p.getRecordedVersion() == last; ++i) juce::Thread::sleep (10); last = p.getRecordedVersion(); };
        p.record(); CHECK (p.isRecording() && p.getSong().notes.empty() && ! p.getSong().demo && juce::roundToInt (p.getSong().tempo()) == 100, "recording starts a new song");
        constexpr double beat = 28800; juce::MidiBuffer mine; for (int i = 0; i < 4; ++i) { mine.addEvent (M::noteOn (3, 60 + i, 0.5f), (int) ((4 + i) * beat)); mine.addEvent (M::noteOff (3, 60 + i), (int) ((4.5 + i) * beat)); } mine.addEvent (M::controllerEvent (3, 64, 127), (int) (4.1 * beat)); mine.addEvent (M::noteOn (3, 40, 0.9f), (int) (1 * beat)); mine.addEvent (M::noteOff (3, 40), (int) (1.5 * beat));
        const auto y = play (p, mine, (int) (7.75 * beat), 480); CHECK (hits (y, 0) > 0.1f && hits (y, 1.8) > 0.1f, "one bar is counted in"); p.keys.noteOn (1, 72, 0.7f); play (p, {}, 14400, 480); p.playRoll (false); play (p, {}, 480, 480); wait();
        auto s = p.getSong(); CHECK (s.notes.size() == 5 && ! p.isRecording(), "the notes are in the song, and the count-in is not"); for (int i = 0; i < 4 && i < (int) s.notes.size(); ++i) CHECK (s.notes[(size_t) i].key == 60 + i && std::abs (s.notes[(size_t) i].at - i) < 0.001 && std::abs (s.notes[(size_t) i].length - 0.5) < 0.001, "recorded in time");
        CHECK (s.notes.back().key == 72 && s.notes.back().length > 0.4 && s.notes.back().length < 0.6, "a key still down ends with the recording"); bool pedal = false; for (const auto& e : s.extras) pedal |= e.message.isSustainPedalOn(); CHECK (pedal, "the pedal is recorded"); p.keys.noteOff (1, 72, 0); play (p, {}, 480, 480);
        p.record(); juce::MidiBuffer over; over.addEvent (M::noteOn (1, 50, 0.5f), (int) (5 * beat)); over.addEvent (M::noteOff (1, 50), (int) (6 * beat)); play (p, over, (int) (7 * beat), 480); p.playRoll (false); play (p, {}, 480, 480); wait(); s = p.getSong(); CHECK (s.notes.size() == 6 && s.notes.back().key == 50 && std::abs (s.notes.back().at - 1) < 0.001, "a second pass goes on top"); for (int k = 0; k < 128; ++k) CHECK (! p.keys.isNoteOn (1, k), "recording leaves no key down");
        s.setTempo (140); p.setSong (s, false); p.beat = 6; p.beatSwing = 0.4f; p.click = false; juce::MemoryBlock state; p.getStateInformation (state); MarqueeProcessor q; q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (std::abs (q.getSong().tempo() - 140) < 0.01 && q.getSong().notes.size() == 6 && q.beat == 6 && std::abs (q.beatSwing - 0.4f) < 1e-5f && ! q.click, "tempo and beat are in the session");
        auto moon = Song::moonlightSonata(); moon.setTempo (108); CHECK (std::abs (moon.tempo() - 108) < 0.01 && moon.demo, "Moonlight at another tempo"); MarqueeProcessor e; e.setSong (Song::fresh (90, 3), true); e.getStateInformation (state); q.setStateInformation (state.getData(), (int) state.getSize()); CHECK (q.getSong().notes.empty() && std::abs (q.getSong().tempo() - 90) < 0.01 && std::abs (q.getSong().barLength (0) - 3) < 1e-9, "an empty song keeps its tempo");

        MarqueeProcessor w; w.setPlayConfigDetails (0, 2, 48000, 480); w.prepareToPlay (48000, 480); std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (w.createEditor())); ed->showSong (true); w.beat = 1; w.record(); play (w, mine, (int) (7.2 * beat), 480); juce::Thread::sleep (60); ed->step (0.03f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (120); auto f = dir.getChildFile ("recording.png"); f.deleteFile(); { juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), o); }
        w.playRoll (false); play (w, {}, 480, 480); for (int i = 0; i < 100 && w.getRecordedVersion() < 0; ++i) juce::Thread::sleep (10); ed->step (0.03f); const auto got = w.getSong().notes.size(); ed->getSongView().keyPressed ({ 'z', juce::ModifierKeys::commandModifier, 0 }); CHECK (got == 4 && w.getSong().notes.empty(), "undo takes a recording back");
    }
    {   // Transpose
        auto heard = [] (MarqueeProcessor& p, const juce::MidiBuffer& m, int n) { return play (p, m, n, 480); }; auto one = [] (M m) { juce::MidiBuffer b; b.addEvent (m, 0); return b; };
        auto fresh = [] (MarqueeProcessor& p) { p.setPlayConfigDetails (0, 2, 48000, 480); p.prepareToPlay (48000, 480); };
        MarqueeProcessor a, b; fresh (a); fresh (b); set (a, "transpose", 5); const auto x = heard (a, one (M::noteOn (1, 60, 0.7f)), 9600), y = heard (b, one (M::noteOn (1, 65, 0.7f)), 9600); bool same = true; for (int i = 0; i < 9600; ++i) same &= juce::exactlyEqual (x.getSample (0, i), y.getSample (0, i)); CHECK (same, "C up five is F"); CHECK (a.keys.isNoteOn (1, 60) && ! a.keys.isNoteOn (1, 65), "the panel shows the key you press");
        set (a, "transpose", -7); CHECK (heard (a, {}, 4800).getMagnitude (0, 4800) > 0.005f, "a held key goes on"); heard (a, one (M::noteOff (1, 60)), 96000); CHECK (heard (a, {}, 4800).getMagnitude (0, 4800) < 1e-4f, "and ends when it is let go");
        heard (a, one (M::noteOn (1, 67, 0.8f)), 4800); set (a, "transpose", 0); heard (a, one (M::noteOn (1, 60, 0.8f)), 4800); heard (a, one (M::noteOff (1, 67)), 28800); CHECK (heard (a, {}, 4800).getMagnitude (0, 4800) > 0.002f, "two keys on one note: it stays for the second"); heard (a, one (M::noteOff (1, 60)), 96000); CHECK (heard (a, {}, 4800).getMagnitude (0, 4800) < 1e-4f, "and ends with the last");
        marquee::Transposer t; CHECK (t.press (1, 120, 12).play < 0 && t.release (1, 120) < 0 && t.press (1, 3, -12).play < 0 && t.press (2, 60, 12).play == 72 && t.noteOf (2, 60) == 72 && t.press (2, 60, 11).end == 72 && t.release (2, 60) == 71, "the edges");
        juce::MemoryBlock s; set (a, "transpose", -5); a.getStateInformation (s); b.setStateInformation (s.getData(), (int) s.getSize()); CHECK (juce::roundToInt (b.apvts.getRawParameterValue ("transpose")->load()) == -5, "in the session");
        if (auto old = juce::AudioProcessor::getXmlFromBinary (s.getData(), (int) s.getSize())) { old->removeChildElement (old->getChildByAttribute ("id", "transpose"), true); juce::AudioProcessor::copyXmlToBinary (*old, s); b.setStateInformation (s.getData(), (int) s.getSize()); CHECK (juce::roundToInt (b.apvts.getRawParameterValue ("transpose")->load()) == 0, "an older session opens at 0"); }
        a.applyPreset (4); CHECK (juce::roundToInt (a.apvts.getRawParameterValue ("transpose")->load()) == -5, "factory presets leave it alone"); const auto f = juce::File::createTempFile ("ufxpreset"); ufx::UserPresets::save (a, "The Grand Marquee", f); CHECK (! f.loadFileAsString().isEmpty(), "saved"); set (b, "transpose", 3); CHECK (ufx::UserPresets::load (b, "The Grand Marquee", f).isEmpty() && juce::roundToInt (b.apvts.getRawParameterValue ("transpose")->load()) == 3, "so do your own"); f.deleteFile();
        MarqueeProcessor r; fresh (r); set (r, "transpose", 4); r.record(); juce::MidiBuffer m; m.addEvent (M::noteOn (1, 60, 0.6f), (int) (4.5 * 28800)); m.addEvent (M::noteOff (1, 60), 5 * 28800); heard (r, m, 6 * 28800); r.playRoll (false); heard (r, {}, 480); for (int i = 0; i < 100 && r.getRecordedVersion() < 0; ++i) juce::Thread::sleep (10); CHECK (r.getSong().notes.size() == 1 && r.getSong().notes[0].key == 64, "Record writes what you hear");
        r.playFrom (0); r.playRoll (true); bool written = false; for (int i = 0; i < 100; ++i) { heard (r, {}, 480); written |= r.keys.isNoteOn (1, 64); CHECK (! r.keys.isNoteOn (1, 68), "the song is moved"); } CHECK (written, "the song plays as written");
        std::unique_ptr<MarqueeEditor> ed (dynamic_cast<MarqueeEditor*> (r.createEditor())); juce::MessageManager::getInstance()->runDispatchLoopUntil (120); auto g = dir.getChildFile ("transpose.png"); g.deleteFile(); { juce::FileOutputStream o (g); juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f), o); }
    }
    {   // the player piano: plays, stops when told, and ends by itself with nothing left ringing
        MarqueeProcessor p; p.setPlayConfigDetails (0, 2, 48000, 512); p.prepareToPlay (48000, 512); p.playRoll (true); CHECK (play (p, {}, 240000).getMagnitude (0, 240000) > 0.02f, "the roll plays");
        p.playRoll (false); play (p, {}, 192000); CHECK (play (p, {}, 9600).getMagnitude (0, 9600) < 1e-4f, "the roll stops"); for (int k = 0; k < 128; ++k) CHECK (! p.keys.isNoteOn (1, k), "a key stays down");
        std::vector<juce::AudioBuffer<float>> takes; int total = 0;
        for (int preset : { 0, 6 })
        {
            MarqueeProcessor q; q.applyPreset (preset); q.setPlayConfigDetails (0, 2, 48000, 512); q.prepareToPlay (48000, 512); q.playRoll (true); auto y = play (q, {}, 53 * 48000);
            CHECK (! q.isRollPlaying(), "the roll ends"); for (int k = 0; k < 128; ++k) CHECK (! q.keys.isNoteOn (1, k), "a key stays down after the roll"); std::printf ("  Moonlight on %s: %.1f dB, peak %.2f, last second %.5f\n", q.getPresetName (preset).toRawUTF8(), juce::Decibels::gainToDecibels (y.getRMSLevel (0, 0, y.getNumSamples())), y.getMagnitude (0, y.getNumSamples()), y.getMagnitude (52 * 48000, 48000));
            y.applyGain (0.09f / y.getRMSLevel (0, 0, y.getNumSamples())); total += y.getNumSamples(); takes.push_back (std::move (y));
        }
        juce::AudioBuffer<float> all (2, total); int at = 0; for (auto& y : takes) { for (int c = 0; c < 2; ++c) all.copyFrom (c, at, y, c, 0, y.getNumSamples()); at += y.getNumSamples(); } all.applyGain (juce::jmin (1.0f, 0.89f / all.getMagnitude (0, total)));
        auto f = dir.getChildFile ("Moonlight-Sonata-listening.wav"); f.deleteFile(); std::unique_ptr<juce::OutputStream> o (f.createOutputStream()); auto w = juce::WavAudioFormat().createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (16)); w->writeFromAudioSampleBuffer (all, 0, total);
    }
    {   // the listening clip: the five pianos on one phrase, then what the lights do with it
        constexpr double rate = 48000, beat = 60.0 / 92; std::vector<juce::AudioBuffer<float>> parts; int length = 0; Head head; head.bpm = 92;
        struct Note { double at, length; int key; float touch; };
        static const Note phrase[] { { 0, 1.8, 41, 0.62f }, { 0, 1.7, 56, 0.5f }, { 0, 1.7, 60, 0.52f }, { 0, 1.7, 63, 0.6f }, { 0.5, 0.4, 67, 0.7f }, { 1, 0.4, 68, 0.78f }, { 1.5, 0.9, 67, 0.66f }, { 2, 1.8, 46, 0.7f }, { 2, 0.3, 56, 0.8f }, { 2, 0.3, 62, 0.85f }, { 2.5, 0.2, 67, 0.95f }, { 2.75, 1.2, 65, 0.7f }, { 3, 0.9, 56, 0.45f }, { 3, 0.9, 62, 0.5f },
                                     { 4, 2.6, 39, 0.6f }, { 4, 2.6, 55, 0.45f }, { 4, 2.6, 58, 0.5f }, { 4, 2.6, 62, 0.55f }, { 4.5, 0.5, 70, 0.6f }, { 5, 0.5, 67, 0.5f }, { 5.5, 1.2, 65, 0.42f } };
        for (int i : { 0, 1, 3, 4, 6, 7, 8, 11, 13 })
        {
            MarqueeProcessor p; p.applyPreset (i); p.setPlayHead (&head); p.setPlayConfigDetails (0, 2, rate, 512); p.prepareToPlay (rate, 512); juce::MidiBuffer m; const bool long_ = i == 13;
            for (const auto& n : phrase) { m.addEvent (M::noteOn (1, n.key, n.touch), (int) (n.at * beat * rate)); m.addEvent (M::noteOff (1, n.key), (int) ((n.at + n.length) * beat * rate)); }
            const int total = (int) ((long_ ? 12 : 9) * beat * rate); juce::AudioBuffer<float> y (2, total);
            for (int at = 0; at < total; at += 512) { const int n = juce::jmin (512, total - at); head.beat = at / rate / beat; juce::AudioBuffer<float> b (2, n); juce::MidiBuffer q; q.addEvents (m, at, n, -at); p.processBlock (b, q); for (int c = 0; c < 2; ++c) y.copyFrom (c, at, b, c, 0, n); }
            y.applyGainRamp (total - 9600, 9600, 1, 0); y.applyGain (0.1f / juce::jmax (0.001f, 0.5f * (y.getRMSLevel (0, 0, total) + y.getRMSLevel (1, 0, total)))); std::printf ("  clip: %-20s from %5.1f s, peak %.2f\n", p.getPresetName (i).toRawUTF8(), length / rate, y.getMagnitude (0, total)); length += total; parts.push_back (std::move (y));
        }
        juce::AudioBuffer<float> all (2, length); int at = 0; for (auto& y : parts) { for (int c = 0; c < 2; ++c) all.copyFrom (c, at, y, c, 0, y.getNumSamples()); at += y.getNumSamples(); }
        all.applyGain (juce::jmin (1.0f, 0.89f / all.getMagnitude (0, length))); auto f = dir.getChildFile ("Grand-Marquee-listening.wav"); f.deleteFile(); std::unique_ptr<juce::OutputStream> o (f.createOutputStream());
        auto w = juce::WavAudioFormat().createWriterFor (o, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24)); w->writeFromAudioSampleBuffer (all, 0, length);
    }
    std::printf (fails ? "%d FAILURES\n" : "All plugin tests passed\n", fails); return fails ? 1 : 0;
}
