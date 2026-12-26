#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Show.h"
#include "dsp/RhythmBox.h"
#include "dsp/Transposer.h"
#include "Song.h"
#include "HostClock.h"
#include "bookends/Bookends.h"

// The Grand Marquee: a granular acoustic piano without samples. The engine is dsp/Show.h and the pianos are worked out in
// dsp/Strings.h. A background thread works out a newly chosen piano and hands it to the audio thread, which never waits.
class MarqueeProcessor final : public juce::AudioProcessor, private juce::Thread
{
public:
    MarqueeProcessor();
    ~MarqueeProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { panic = true; }

    juce::AudioProcessorEditor* createEditor() override;
    class MarqueeEditor* createPanel();                     // the instrument's own panel, without the Bookends strip
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "The Grand Marquee"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    umberfield::Bookends bookends { *this, apvts, umberfield::Bookends::Place::behind };   // the pedal's booster and Fetzer Valve, after the instrument
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    int getNumPresets() const;
    juce::String getPresetName (int index) const;
    void applyPreset (int index);
    void choosePiano (int slot, int which);
    bool isReady() const { return ready[0].load() == wanted (0) && ready[1].load() == wanted (1); }

    // the player piano
    void playRoll (bool start) { rollWanted = start; }
    bool isRollPlaying() const { return rollWanted.load(); }
    void playFrom (double beat) { rollFrom = juce::jmax (0.0, beat); rollMoved = true; }    // where it starts, and where it goes on when it is playing
    void record();                                                  // one bar counted in, then everything you play goes into the song until it stops
    bool isRecording() const { return recordWanted.load() || recording.load(); }
    std::vector<marquee::Note> getTake() const { const juce::ScopedLock sl (songLock); return take; }       // what has been recorded so far
    int getRecordedVersion() const { return recordedVersion.load(); }                                       // the song version that a recording made
    std::atomic<int> beat { 0 }; std::atomic<float> beatLevel { 0.7f }, beatSwing { 0.0f }; std::atomic<bool> click { true }, showScore { false }; HostClock clock;   // the rhythm box, and the click while recording
    double startsFrom() const { return rollFrom.load(); }
    double rollPosition() const { return rollAt.load(); }           // in quarter notes
    marquee::Song getSong() const { const juce::ScopedLock sl (songLock); return song; }
    int getSongVersion() const { return songVersion.load(); }
    void setSong (marquee::Song, bool isNew);                       // isNew: another song, so stop and begin at the beginning

    juce::MidiKeyboardState keys;
    bool nextLight (marquee::Light&);                                   // for the picture, on the message thread

private:
    void run() override;
    int wanted (int slot) const { return (int) choice[(size_t) slot]->load(); }
    marquee::Settings read();
    void event (const juce::MidiMessage&, const marquee::Settings&);
    void turnRoll (juce::MidiBuffer&, int samples);
    void letGo (juce::MidiBuffer&);
    void findPlace (juce::MidiBuffer&, double beat); double barOf (double b) const { const double bar = juce::jmax (1.0, countIn.load()); return juce::jmax (0.0, std::floor (b / bar) * bar); }

    std::array<std::atomic<float>*, 2> choice {};
    std::vector<std::atomic<float>*> knobs;
    marquee::Show show;
    juce::MidiBuffer both;

    marquee::Song song { marquee::Song::moonlightSonata() }; juce::CriticalSection songLock; std::atomic<int> songVersion { 0 };       // never touched by the audio thread
    std::shared_ptr<const marquee::Performance> roll { std::make_shared<const marquee::Performance> (song) }, nextRoll; bool nextRollNew = false;     // nextRoll changes hands under handLock
    std::atomic<bool> rollWanted { false }, rollMoved { false }; std::atomic<double> rollFrom { 0 }, rollAt { 0 };

    // recording: the audio thread writes down what is played, the background thread makes notes of it
    struct Played { double beat; juce::uint8 bytes[3]; }; juce::AbstractFifo playedFifo { 4096 }; std::array<Played, 4096> played {};
    std::atomic<bool> recordWanted { false }, recording { false }, recordDone { false }; std::atomic<double> countIn { 4 }, recordEnd { 0 }, recordFrom { 0 }; std::atomic<int> recordedVersion { -1 };
    std::vector<marquee::Note> take; std::vector<marquee::Song::Extra> takeExtras;             // under songLock
    void writeDown(); void keepTake(); void capture (const juce::MidiBuffer&, double beat, double perSample);
    marquee::RhythmBox box; struct Hit { int when; marquee::Drum drum; float touch; }; std::array<Hit, 64> hits {}; int numHits = 0; void strike (double from, double to, double at, double perSample);
    juce::MidiBuffer mine, pressed; marquee::Transposer transposer; std::atomic<float>* transpose = nullptr; void transposeMine();

    bool rolling = false, alongside = false; double rollBeat = 0; size_t rollNext = 0, rollTempo = 0; std::array<bool, 128> rollHolds {};
    double fs = 48000; std::atomic<bool> panic { false };
    std::array<std::atomic<int>, 2> ready { { { -1 }, { -1 } } };   // which piano is with the audio thread

    // houses on their way in, and old ones on their way out to be freed. The audio thread only ever tries the lock.
    juce::SpinLock handLock; std::array<std::shared_ptr<const marquee::House>, 2> handed, spent; std::array<bool, 2> handedNew { false, false };

    juce::AbstractFifo lightFifo { 256 }; std::array<marquee::Light, 256> lights {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarqueeProcessor)
};
