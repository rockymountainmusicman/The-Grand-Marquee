#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// The DAW's clock: its tempo, where it is, and when it starts and stops. The same file in all our keyboards. The song follows it while DAW Sync is on.
struct HostClock
{
    std::atomic<bool> on { true };                                  // DAW Sync, saved with the session
    double tempo() const { return on.load() ? heard.load() : 0.0; } // for the panel and the recorder. 0: no DAW to follow

    // the rest belongs to the audio thread
    bool there = false, playing = false, started = false, stopped = false; double beat = 0, bpm = 120;
    void look (juce::AudioPlayHead* head)
    {
        const bool was = playing; there = playing = false;
        if (head != nullptr) if (const auto at = head->getPosition())
        {
            const auto b = at->getBpm(); const auto q = at->getPpqPosition(); if (b && q && *b > 1) { there = true; bpm = *b; beat = *q; playing = at->getIsPlaying(); }
        }
        heard = there ? bpm : 0.0; if (! on.load()) there = playing = false; started = playing && ! was; stopped = was && ! playing;
    }
private:
    std::atomic<double> heard { 0 };
};
