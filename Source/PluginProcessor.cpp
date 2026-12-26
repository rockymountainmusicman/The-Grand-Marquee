#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "bookends/BookendsStrip.h"

using namespace marquee;

namespace
{
    const char* const order[] = { "blend", "dazzle", "lights", "size", "scatter", "wander", "spread", "linger", "snap", "pattern", "harmony", "timing",
                                  "touch", "hammer", "knock", "strings", "age", "release", "bright", "width", "room", "level" };
}

juce::AudioProcessorValueTreeState::ParameterLayout MarqueeProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    using R = juce::NormalisableRange<float>;
    auto id = [] (const char* s) { return juce::ParameterID { s, 1 }; };
    auto knob = [&] (const char* s, const char* name, float lo, float hi, float step, float def, float centre = 0)
    { R r (lo, hi, step); if (centre > 0) r.setSkewForCentre (centre); layout.add (std::make_unique<juce::AudioParameterFloat> (id (s), name, r, def)); };
    auto list = [&] (const char* s, const char* name, const juce::StringArray& items, int def) { layout.add (std::make_unique<juce::AudioParameterChoice> (id (s), name, items, def)); };
    juce::StringArray names; for (const auto& k : pianos()) names.add (k.name);

    list ("first", "First Piano", names, 0); list ("second", "Second Piano", names, 1);
    knob ("blend", "Blend", 0, 100, 1, 0);
    knob ("dazzle", "Dazzle", 0, 100, 1, 0);
    knob ("lights", "Lights", 1, 60, 0.1f, 14, 14);
    knob ("size", "Size", 15, 800, 1, 140, 140);
    knob ("scatter", "Scatter", 0, 100, 1, 40);
    knob ("wander", "Wander", 0, 100, 1, 6, 20);
    knob ("spread", "Spread", 0, 100, 1, 70);
    knob ("linger", "Linger", 0.05f, 8, 0.01f, 0.6f, 1);
    knob ("snap", "Snap", 0, 100, 1, 20);
    list ("pattern", "Pattern", { "Twinkle", "Chase Up", "Chase Down", "Bouncing Ball", "Searchlight" }, twinkle);
    list ("harmony", "Notes", { "Same Note", "Octaves", "Fifths", "Major", "Minor", "Five Notes", "Keys You Hold" }, octaves);
    list ("timing", "Timing", { "Free", "1/4", "1/8", "1/8 Triplet", "1/16", "1/16 Triplet", "1/32" }, freeTime);
    knob ("touch", "Touch", 0, 100, 1, 50);
    knob ("hammer", "Hammer", -100, 100, 1, 0);
    knob ("knock", "Knock", 0, 200, 1, 100);
    knob ("strings", "Strings", 0, 100, 1, 50);
    knob ("age", "Age", 0, 100, 1, 15);
    knob ("release", "Dampers", 20, 500, 1, 100, 100);
    knob ("bright", "Bright", -12, 12, 0.1f, 0);
    knob ("width", "Width", 0, 150, 1, 100);
    knob ("room", "Room", 0, 100, 1, 18);
    knob ("level", "Level", -30, 12, 0.1f, 0);
    layout.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "transpose", 2 }, "Transpose", -12, 12, 0));       // not in "order": presets leave it alone
    return layout;
}

MarqueeProcessor::MarqueeProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)), juce::Thread ("Marquee"), apvts (*this, nullptr, "STATE", umberfield::Bookends::with (createLayout()))
{
    choice = { apvts.getRawParameterValue ("first"), apvts.getRawParameterValue ("second") };
    for (auto* s : order) knobs.push_back (apvts.getRawParameterValue (s));
    transpose = apvts.getRawParameterValue ("transpose");
    show.prepare (fs);
}
MarqueeProcessor::~MarqueeProcessor() { stopThread (4000); }

bool MarqueeProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void MarqueeProcessor::prepareToPlay (double rate, int)
{
    bookends.prepare (rate);
    stopThread (4000);
    const bool sameRate = juce::exactlyEqual (rate, fs) && ready[0] >= 0;
    fs = rate; show.prepare (rate); box.prepare (rate); both.ensureSize (4096); mine.ensureSize (4096); pressed.ensureSize (4096);
    for (int s = 0; s < 2; ++s)
        if (! sameRate || ready[(size_t) s] != wanted (s))
        {   // ready before the first note, also in a bounce. Twice, so nothing worked out for another rate stays behind
            const int w = wanted (s); const auto made = House::make (w, rate);
            for (int i = 0; i < 2; ++i) { auto r = made; show.offer (s, r); }
            const juce::SpinLock::ScopedLockType sl (handLock); handedNew[(size_t) s] = false; handed[(size_t) s] = nullptr; ready[(size_t) s] = w;
        }
    startThread (juce::Thread::Priority::normal);
}

void MarqueeProcessor::run()
{
    std::array<int, 2> made { ready[0].load(), ready[1].load() };
    while (! threadShouldExit())
    {
        { const bool done = recordDone.exchange (false); writeDown(); if (done) keepTake(); }
        { std::shared_ptr<const Performance> old; const juce::SpinLock::ScopedLockType sl (handLock); if (! nextRollNew) std::swap (old, nextRoll); }
        for (int s = 0; s < 2; ++s)
        {
            const auto q = (size_t) s; std::shared_ptr<const House> old, fresh;
            { const juce::SpinLock::ScopedLockType sl (handLock); std::swap (old, spent[q]); }            // freed here, outside the lock
            old = nullptr;
            if (const int w = wanted (s); w != made[q])
            {
                fresh = House::make (w, fs); made[q] = w;
                const juce::SpinLock::ScopedLockType sl (handLock); std::swap (handed[q], fresh); handedNew[q] = true;
            }
        }
        wait (15);
    }
}

Settings MarqueeProcessor::read()
{
    size_t n = 0; auto next = [&] { return knobs[n++]->load(); };
    Settings s;
    s.blend = next() / 100; s.dazzle = next() / 100; s.lights = next(); s.sizeMs = next(); s.scatter = next() / 100; s.wander = next(); s.spread = next() / 100; s.linger = next(); s.snap = next() / 100;
    s.pattern = (int) next(); s.harmony = (int) next(); s.timing = (int) next();
    s.touch = next() / 100; s.hammer = next() / 100; s.knock = next() / 100; s.strings = next() / 100; s.age = next() / 100; s.release = next() / 100;
    s.bright = next(); s.width = next() / 100; s.room = next() / 100; s.level = juce::Decibels::decibelsToGain (next());
    bool hosted = false;
    if (auto* head = getPlayHead())
        if (const auto at = head->getPosition())
        {
            if (const auto b = at->getBpm()) { s.bpm = juce::jlimit (20.0, 400.0, *b); hosted = true; }
            if (const auto b = at->getPpqPosition()) { s.beat = *b; s.playing = at->getIsPlaying(); }
        }
    if (! hosted && ! roll->demo) { s.bpm = juce::jlimit (20.0, 400.0, roll->tempos[rolling ? rollTempo : 0].bpm); if (rolling) { s.beat = rollBeat; s.playing = true; } }     // no DAW: our own tempo
    return s;
}

void MarqueeProcessor::event (const juce::MidiMessage& m, const Settings& s)
{
    if (m.isNoteOn()) show.noteOn (m.getNoteNumber(), m.getFloatVelocity(), s);
    else if (m.isNoteOff()) show.noteOff (m.getNoteNumber());
    else if (m.isControllerOfType (64)) show.setPedal ((float) m.getControllerValue() / 127.0f);        // a pedal that sends half-way positions gives half pedalling
    else if (m.isControllerOfType (66)) show.setSostenuto (m.getControllerValue() >= 64);
    else if (m.isControllerOfType (67)) show.setSoft (m.getControllerValue() >= 64);
    else if (m.isAllSoundOff()) show.panic();
    else if (m.isAllNotesOff()) { show.setPedal (0); for (int k = 0; k < 128; ++k) show.noteOff (k); }
}

// The player piano presses the same keys you do, so they move on the panel too.
void MarqueeProcessor::setSong (Song fresh, bool isNew)
{
    if (isNew) { rollWanted = false; rollFrom = 0; rollAt = 0; }
    std::shared_ptr<const Performance> made = std::make_shared<const Performance> (fresh);
    { const juce::ScopedLock sl (songLock); song = std::move (fresh); }
    { const juce::SpinLock::ScopedLockType sl (handLock); std::swap (nextRoll, made); nextRollNew = true; }     // whatever was there is freed out here
    ++songVersion;
}

void MarqueeProcessor::letGo (juce::MidiBuffer& out)
{
    using M = juce::MidiMessage;
    out.addEvent (M::controllerEvent (1, 64, 0), 0); out.addEvent (M::pitchWheel (1, 8192), 0); out.addEvent (M::controllerEvent (1, 1, 0), 0);
    for (int k = 0; k < 128; ++k) if (std::exchange (rollHolds[(size_t) k], false)) out.addEvent (M::noteOff (1, k), 0);
}

void MarqueeProcessor::findPlace (juce::MidiBuffer& out, double beat)
{
    const auto& e = roll->events; rollBeat = beat; rollTempo = 0; rollNext = 0; const juce::MidiMessage *pedal = nullptr, *bend = nullptr, *wheel = nullptr;
    for (; rollNext < e.size() && e[rollNext].beat < beat; ++rollNext) { const auto& m = e[rollNext].message; if (m.isPitchWheel()) bend = &m; else if (m.isControllerOfType (64)) pedal = &m; else if (m.isController()) wheel = &m; }
    for (auto* m : { pedal, bend, wheel }) if (m != nullptr) out.addEvent (*m, 0);
}

void MarqueeProcessor::turnRoll (juce::MidiBuffer& out, int samples)
{
    bool edited = false;
    if (const juce::SpinLock::ScopedTryLockType sl (handLock); sl.isLocked() && nextRollNew) { std::swap (roll, nextRoll); nextRollNew = false; edited = true; }
    clock.look (getPlayHead()); const bool alone = recording && ! alongside;                       // a take that was begun without the DAW is left in peace
    if (clock.started && ! alone && ! roll->demo) rollWanted = true; else if (clock.stopped && ! alone) rollWanted = false;         // our Moonlight waits until you ask for it
    const bool want = rollWanted.load(), moved = rollMoved.exchange (false);
    if (want && recordWanted.exchange (false))
    {
        if (recording.exchange (false)) { recordEnd = rollBeat; recordDone = true; }
        letGo (out); rolling = true; recording = true; alongside = clock.playing;
        if (alongside) { recordFrom = barOf (clock.beat); findPlace (out, clock.beat); }       // the DAW is running: straight in, at its place
        else { recordFrom = rollFrom.load(); findPlace (out, rollFrom.load() - countIn.load()); }
    }
    else if (want && ! rolling) { rolling = true; const double from = rollFrom.load(); findPlace (out, clock.playing ? clock.beat : from > 0 ? from : -0.3); }
    else if (! want && rolling) { rolling = false; letGo (out); if (recording) { recordEnd = rollBeat; recordDone = true; recording = false; } }
    else if (rolling && (moved || edited)) { letGo (out); findPlace (out, moved && ! recording ? rollFrom.load() : rollBeat); }
    if (! rolling) return;
    const bool follows = clock.playing && ! (recording && ! alongside);
    if (follows && std::abs (clock.beat - rollBeat) > juce::jmax (0.1, 1.5 * samples * clock.bpm / 60 / fs)) { letGo (out); findPlace (out, clock.beat); if (recording) recordFrom = juce::jmin (recordFrom.load(), barOf (clock.beat)); }      // the DAW jumped, or went round its loop
    const double steady = ! clock.there ? 0.0 : ! follows ? clock.bpm / 60 / fs : juce::jmax (1.0e-9, (clock.beat + samples * clock.bpm / 60 / fs - rollBeat) / samples);      // up to exactly where the DAW will be

    const auto& e = roll->events; const auto& t = roll->tempos;
    for (double at = 0;;)
    {
        while (rollTempo + 1 < t.size() && t[rollTempo + 1].beat <= rollBeat) ++rollTempo;
        const double perSample = steady > 0 ? steady : t[rollTempo].bpm / 60 / fs, whole = rollBeat + (samples - at) * perSample; const bool change = steady <= 0 && rollTempo + 1 < t.size() && t[rollTempo + 1].beat < whole;
        const double end = change ? t[rollTempo + 1].beat : whole;
        for (; rollNext < e.size() && e[rollNext].beat < end; ++rollNext)
        {
            const auto& m = e[rollNext].message; if (m.isNoteOnOrOff()) { auto& holds = rollHolds[(size_t) m.getNoteNumber()]; if (m.isNoteOff() && ! holds) continue; holds = m.isNoteOn(); }
            out.addEvent (m, juce::jlimit (0, samples - 1, (int) (at + (e[rollNext].beat - rollBeat) / perSample)));
        }
        if (at <= 0 && recording) capture (mine, rollBeat, perSample);
        strike (rollBeat, end, at, perSample); at += (end - rollBeat) / perSample; rollBeat = end; if (! change) break;
    }
    rollAt = juce::jmax (0.0, rollBeat); if (rollBeat > roll->end && ! follows && ! recording && ! roll->empty) { rolling = false; rollWanted = false; rollFrom = 0; rollAt = 0; letGo (out); }
}

// ---------------------------------------------------------------- the rhythm box and the recorder
void MarqueeProcessor::strike (double from, double to, double at, double perSample)
{
    auto put = [&] (double when, Drum drum, float touch) { if (numHits < (int) hits.size()) hits[(size_t) numHits++] = { juce::jmax (0, (int) (at + (when - from) / perSample)), drum, touch }; };
    auto each = [&] (double step, double origin, auto&& what) { const auto end = (juce::int64) std::ceil ((to - origin) / step - 1.0e-9); for (auto k = (juce::int64) std::ceil ((from - origin) / step - 1.0e-9); k < end; ++k) what (k, origin + (double) k * step); };
    const auto& b = beats()[(size_t) juce::jlimit (0, (int) beats().size() - 1, beat.load())]; const double start = recordFrom.load(); const bool rec = recording.load(), some = beat.load() > 0;
    const double swing = b.perBeat == 3 ? 0.0 : (double) beatSwing.load();              // the ones in threes swing already
    if (some) for (auto k = (juce::int64) std::floor (from * b.perBeat) - 1; k <= (juce::int64) std::ceil (to * b.perBeat) + 1; ++k)
    {
        const double when = swung ((double) k / b.perBeat, swing); if (when < from - 1.0e-9 || when >= to - 1.0e-9) continue;
        if (when < (rec ? start : 0.0) - 1.0e-6) continue; const auto i = (size_t) (k % b.length());
        for (const auto& l : b.lines) if (l.steps != nullptr && l.steps[i] > '0') put (when, l.drum, (float) (l.steps[i] - '0') / 9.0f);
    }
    if (rec) { const double bar = countIn.load(); each (1, start, [&] (juce::int64 k, double when) { if (k >= 0 && (some || ! click.load())) return; const double q = std::fmod ((double) k, bar); put (when, std::abs (q) < 0.01 ? clickHigh : clickLow, 0.9f); }); }
}

void MarqueeProcessor::capture (const juce::MidiBuffer& from, double beatNow, double perSample)
{
    for (const auto m : from) if (m.numBytes == 3 || m.numBytes == 2)
        if (const auto w = playedFifo.write (1); w.blockSize1 > 0) { auto& p = played[(size_t) w.startIndex1]; p.beat = beatNow + m.samplePosition * perSample; for (int i = 0; i < 3; ++i) p.bytes[i] = i < m.numBytes ? m.data[i] : (juce::uint8) 0; }
}

void MarqueeProcessor::record()
{
    auto now = getSong(); if (now.demo) { now = Song::fresh (now.builtIn ? 100.0 : now.tempo(), beats()[(size_t) beat.load()].beats); setSong (now, true); }
    countIn = now.barLength (startsFrom()); recordWanted = true; rollWanted = true;
}

void MarqueeProcessor::writeDown()
{
    const juce::ScopedLock sl (songLock); const double start = recordFrom.load();
    for (;;)
    {
        const auto r = playedFifo.read (1); if (r.blockSize1 == 0) return;
        const auto& p = played[(size_t) r.startIndex1]; const juce::MidiMessage m (p.bytes[0], p.bytes[1], p.bytes[2]);
        if (m.isNoteOnOrOff())
        {   // length 0: the key is still down
            for (auto& n : take) if (n.key == m.getNoteNumber() && n.length <= 0) n.length = juce::jmax (0.03, p.beat - n.at);
            if (m.isNoteOn() && p.beat > start - 0.3) take.push_back ({ juce::jmax (start, p.beat), 0, m.getNoteNumber(), m.getFloatVelocity(), 0, 1 });          // a first note that came a little early counts
        }
        else if ((m.isController() || m.isPitchWheel()) && p.beat > start - 0.3) takeExtras.push_back ({ juce::jmax (start, p.beat), 0, m });
    }
}

void MarqueeProcessor::keepTake()
{
    auto s = getSong(); bool some = false;
    {
        const juce::ScopedLock sl (songLock); const double end = recordEnd.load(); some = ! take.empty();
        if (some)
        {
            if (const double led = clock.tempo(); led > 0 && s.notes.empty()) s.setTempo (juce::jlimit (20.0, 300.0, led)); s.written = nullptr;
            const int track = s.tracks > 1 ? s.tracks++ : 0, channel = s.notes.empty() || track > 0 ? 1 : s.notes.front().channel;             // a song with several tracks gets one more
            for (auto n : take) { if (n.length <= 0) n.length = juce::jmax (0.03, end - n.at); n.track = track; n.channel = channel; s.notes.push_back (n); }
            for (auto e : takeExtras) { e.track = track; e.message.setChannel (channel); s.extras.push_back (e); }
        }
        take.clear(); takeExtras.clear();
    }
    if (some) { s.builtIn = s.demo = false; recordedVersion = songVersion.load() + 1; setSong (std::move (s), false); }
}

void MarqueeProcessor::transposeMine()
{
    const int by = juce::roundToInt (transpose->load()); pressed.swapWith (mine); mine.clear();
    for (const auto m : pressed)
    {
        const auto status = m.numBytes == 3 ? m.data[0] & 0xf0 : 0; const int channel = (m.data[0] & 0x0f) + 1, at = m.samplePosition;
        if (status == 0x90 && m.data[2] > 0)
        {
            const auto r = transposer.press (channel, m.data[1], by);
            if (r.end >= 0) mine.addEvent (juce::MidiMessage::noteOff (channel, r.end), at);
            if (r.play >= 0) mine.addEvent (juce::MidiMessage::noteOn (channel, r.play, m.data[2]), at);
        }
        else if (status == 0x80 || status == 0x90) { if (const int n = transposer.release (channel, m.data[1]); n >= 0) mine.addEvent (juce::MidiMessage::noteOff (channel, n, status == 0x80 ? m.data[2] : (juce::uint8) 0), at); }
        else if (status == 0xa0) { if (const int n = transposer.noteOf (channel, m.data[1]); n >= 0) mine.addEvent (juce::MidiMessage::aftertouchChange (channel, n, m.data[2]), at); }
        else { if (status == 0xb0 && (m.data[1] == 120 || m.data[1] == 123)) transposer.clear(); mine.addEvent (m.data, m.numBytes, at); }
    }
}

void MarqueeProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    const auto bookended = bookends.around (buffer);
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples(), outs = buffer.getNumChannels(); if (outs == 0 || total == 0) return;
    buffer.clear();
    if (panic.exchange (false)) { show.panic(); transposer.clear(); }
    if (const juce::SpinLock::ScopedTryLockType sl (handLock); sl.isLocked())
        for (size_t s = 0; s < 2; ++s)
            if (handedNew[s] && spent[s] == nullptr && show.offer ((int) s, handed[s])) { std::swap (spent[s], handed[s]); handedNew[s] = false; ready[s] = show.pianoIn ((int) s); }

    mine.clear(); mine.addEvents (midi, 0, total, 0); keys.processNextMidiBuffer (mine, 0, total, true);         // what you play, on a keyboard or on the panel. The panel shows the keys you press
    transposeMine();                                                                                              // and from here on they are the notes you hear
    both.clear(); numHits = 0; turnRoll (both, total); for (const auto m : both) keys.processNextMidiEvent (m.getMessage()); both.addEvents (mine, 0, total, 0);
    auto s = read(); const double from = s.beat;
    float spare[512]; auto* left = buffer.getWritePointer (0); auto* right = outs > 1 ? buffer.getWritePointer (1) : nullptr;
    auto play = [&] (int at, int end)
    {
        while (at < end)
        {
            const int n = juce::jmin (512, end - at); s.beat = from + at / fs * s.bpm / 60;
            show.render (left + at, right != nullptr ? right + at : spare, n, s, [this] (Light p) { if (const auto w = lightFifo.write (1); w.blockSize1 > 0) lights[(size_t) w.startIndex1] = p; });
            if (right == nullptr) for (int i = 0; i < n; ++i) left[at + i] = 0.5f * (left[at + i] + spare[i]);
            at += n;
        }
    };
    int at = 0;
    for (const auto m : both) { const int when = juce::jlimit (at, total, m.samplePosition); play (at, when); at = when; event (m.getMessage(), s); }
    play (at, total);
    for (int i = 0; i < numHits; ++i) box.hit (hits[(size_t) i].drum, hits[(size_t) i].touch, hits[(size_t) i].when);
    const float loud = beatLevel.load(); for (int q = 0; q < total; q += 512) { const int n = juce::jmin (512, total - q); juce::FloatVectorOperations::clear (spare, 512); box.render (left + q, right != nullptr ? right + q : spare, n, loud); }
    midi.clear();
}

bool MarqueeProcessor::nextLight (Light& p) { const auto r = lightFifo.read (1); if (r.blockSize1 == 0) return false; p = lights[(size_t) r.startIndex1]; return true; }

// ---------------------------------------------------------------- presets and sessions
namespace
{
    // in the order of "order", after the two pianos
    struct Preset { const char* name; int first, second; std::array<float, 22> v; };
    const Preset presetTable[] = {
        // blend dazzle lights size scatter wander spread linger snap | pattern notes timing | touch hammer knock strings age dampers bright width room level
        { "Studio Grand", 0, 1, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  50, 0, 100, 50, 15, 100, 0, 100, 14, 0 } },
        { "Concert Grand", 1, 0, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  50, 0, 90, 60, 12, 110, 0, 105, 34, 0 } },
        { "Vienna After Dark", 2, 1, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  50, -20, 70, 65, 12, 130, -1, 100, 30, -1 } },
        { "Titanium Strings", 3, 1, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  50, 10, 80, 75, 8, 120, 1, 115, 24, 0 } },
        { "Grandmother's Parlor", 4, 1, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  45, 0, 120, 55, 38, 100, 0, 80, 12, 1 } },
        { "Speakeasy", 4, 0, { 0, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  40, 35, 150, 35, 88, 80, 2, 70, 16, -1 } },
        { "Felt Slippers", 1, 4, { 30, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  55, -85, 160, 50, 15, 140, -3, 90, 22, 3 } },
        { "Cut Through the Band", 0, 3, { 25, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  35, 45, 110, 25, 15, 80, 3, 100, 8, 0 } },
        { "Two Pianists", 2, 3, { 50, 0, 14, 140, 40, 6, 70, .6f, 20,  twinkle, octaves, freeTime,  50, 0, 90, 60, 20, 110, 0, 125, 26, 0 } },
        { "House Lights", 1, 3, { 20, 30, 10, 340, 50, 5, 90, 1.8f, 0,  twinkle, octaves, freeTime,  50, -20, 80, 60, 15, 140, 0, 110, 36, 0 } },
        { "Opening Night", 3, 0, { 30, 65, 18, 90, 55, 6, 95, 1, 60,  twinkle, octaves, freeTime,  50, 10, 80, 60, 10, 120, 1, 115, 34, 0 } },
        { "Chasing Bulbs", 0, 3, { 20, 65, 14, 150, 5, 2, 70, .6f, 55,  chaseUp, majorChord, sixteenth,  50, 0, 80, 40, 10, 100, 1, 110, 28, -2 } },
        { "Curtain Falling", 1, 2, { 40, 70, 14, 170, 8, 3, 85, .8f, 45,  chaseDown, pentatonic, sixteenthTriplet,  50, -10, 70, 50, 12, 120, 0, 110, 36, -2 } },
        { "Follow the Ball", 0, 4, { 20, 75, 14, 110, 0, 2, 60, 2.2f, 75,  bouncingBall, unison, freeTime,  50, 10, 90, 40, 15, 110, 1, 100, 34, -2 } },
        { "Searchlights", 2, 3, { 50, 65, 14, 280, 10, 4, 100, 1.6f, 20,  searchlight, fifths, eighthTriplet,  50, -10, 70, 70, 10, 150, 0, 120, 44, 0 } },
        { "Ushers Whispering", 4, 2, { 50, 100, 30, 60, 100, 12, 100, 2, 40,  twinkle, pentatonic, freeTime,  50, -40, 60, 60, 30, 150, -1, 120, 50, 0 } },
        { "Silver Screen", 2, 3, { 50, 100, 22, 650, 80, 12, 100, 5, 0,  twinkle, fifths, freeTime,  50, -50, 30, 80, 15, 250, -3, 130, 68, 2 } },
        { "Rain on the Awning", 3, 0, { 40, 95, 36, 28, 100, 8, 100, 1.6f, 90,  twinkle, pentatonic, freeTime,  50, 0, 60, 60, 10, 120, 3, 120, 48, 1 } },
    };
}
int MarqueeProcessor::getNumPresets() const { return (int) std::size (presetTable); }
juce::String MarqueeProcessor::getPresetName (int i) const { return juce::isPositiveAndBelow (i, getNumPresets()) ? juce::String (presetTable[i].name) : juce::String(); }
static void setTo (juce::AudioProcessorValueTreeState& s, const char* id, float v) { auto* p = s.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }
void MarqueeProcessor::applyPreset (int i)
{
    if (! juce::isPositiveAndBelow (i, getNumPresets())) return;
    const auto& t = presetTable[i]; setTo (apvts, "first", (float) t.first); setTo (apvts, "second", (float) t.second);
    for (size_t n = 0; n < std::size (order); ++n) setTo (apvts, order[n], t.v[n]);
}
void MarqueeProcessor::choosePiano (int slot, int which) { setTo (apvts, slot == 0 ? "first" : "second", (float) juce::jlimit (0, numPianos - 1, which)); }

MarqueeEditor* MarqueeProcessor::createPanel() { return new MarqueeEditor (*this); }
juce::AudioProcessorEditor* MarqueeProcessor::createEditor() { return umberfield::withBookends (createPanel(), apvts); }
void MarqueeProcessor::getStateInformation (juce::MemoryBlock& dest)
{   // the song goes with the session. Saved presets leave it out (UserPresets.h)
    if (auto xml = apvts.copyState().createXml()) { const auto now = getSong(); xml->setAttribute ("song", now.builtIn ? juce::String() : now.toText()); xml->setAttribute ("songName", now.name); xml->setAttribute ("songDemo", now.demo); xml->setAttribute ("songBeat", beat.load()); xml->setAttribute ("songBeatLevel", beatLevel.load()); xml->setAttribute ("songSwing", beatSwing.load()); xml->setAttribute ("songClick", click.load()); xml->setAttribute ("songSync", clock.on.load()); xml->setAttribute ("songScore", showScore.load()); if (now.written != nullptr) xml->setAttribute ("songWritten", score::packed (now)); copyXmlToBinary (*xml, dest); }
}
void MarqueeProcessor::setStateInformation (const void* data, int size)
{
    bookends.off();   // songs from before Bookends open without it
    auto xml = getXmlFromBinary (data, size); if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    if (xml->hasAttribute ("song"))
    {
        Song s; const auto text = xml->getStringAttribute ("song");
        if (text.isEmpty()) { if (! getSong().builtIn) setSong (Song::moonlightSonata(), true); }
        else if (Song::fromText (text, xml->getStringAttribute ("songName"), s)) { score::unpack (xml->getStringAttribute ("songWritten"), s); s.demo = xml->getBoolAttribute ("songDemo"); setSong (std::move (s), true); }
        beat = juce::jlimit (0, (int) beats().size() - 1, xml->getIntAttribute ("songBeat")); beatLevel = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("songBeatLevel", 0.7)); beatSwing = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("songSwing")); click = xml->getBoolAttribute ("songClick", true); clock.on = xml->getBoolAttribute ("songSync"); showScore = xml->getBoolAttribute ("songScore");
        for (auto* a : { "song", "songName", "songDemo", "songBeat", "songBeatLevel", "songSwing", "songClick", "songSync", "songScore", "songWritten" }) xml->removeAttribute (a);
    }
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MarqueeProcessor(); }
