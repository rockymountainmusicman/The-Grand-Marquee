#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Show.h"
#include "Song.h"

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
    void findPlace (juce::MidiBuffer&, double beat);

    std::array<std::atomic<float>*, 2> choice {};
    std::vector<std::atomic<float>*> knobs;
    marquee::Show show;
    juce::MidiBuffer both;

    marquee::Song song { marquee::Song::moonlightSonata() }; juce::CriticalSection songLock; std::atomic<int> songVersion { 0 };       // never touched by the audio thread
    std::shared_ptr<const marquee::Performance> roll { std::make_shared<const marquee::Performance> (song) }, nextRoll; bool nextRollNew = false;     // nextRoll changes hands under handLock
    std::atomic<bool> rollWanted { false }, rollMoved { false }; std::atomic<double> rollFrom { 0 }, rollAt { 0 };
    bool rolling = false; double rollBeat = 0; size_t rollNext = 0, rollTempo = 0; std::array<bool, 128> rollHolds {};
    double fs = 48000; std::atomic<bool> panic { false };
    std::array<std::atomic<int>, 2> ready { { { -1 }, { -1 } } };   // which piano is with the audio thread

    // houses on their way in, and old ones on their way out to be freed. The audio thread only ever tries the lock.
    juce::SpinLock handLock; std::array<std::shared_ptr<const marquee::House>, 2> handed, spent; std::array<bool, 2> handedNew { false, false };

    juce::AbstractFifo lightFifo { 256 }; std::array<marquee::Light, 256> lights {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MarqueeProcessor)
};
