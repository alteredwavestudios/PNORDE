// ============================================================================
// PnordeBeatFinder.h - on which beat is the song, when the DAW does not say so?   (v1.0 beta)
// ============================================================================
// WHAT IT DOES
//   A DAW normally tells which beat it is on. As LV2 (REAPER, Ardour, Carla) this number does not arrive: the LV2 part of
//   JUCE 9.0.4 passes on "it plays", the tempo, the time and the number of the bar, but not the beat. Without a beat PNORDE
//   cannot know which step comes next, and stays silent. This file works the beat out of the others.
// WHO USES IT
//   PluginProcessor.cpp: processBlock() asks once for every block, transportNow() gives the answer to the whole engine.
//   When the DAW does say the beat (VST3, AU), nothing of this is used.
// HOW IT WORKS
//   1. The song starts or jumps: beat = time x tempo. That is right when the song has one tempo from its beginning.
//   2. It goes on: the beat is counted up with the samples, so a change of the tempo does not make it jump.
//   3. A new bar begins: now we know for sure where a bar starts. If the beat is clearly off (because the tempo changed
//      somewhere before the place where you pressed play), it moves to the start of the bar.
// BE CAREFUL
//   Runs on the audio thread: no memory, no locks. "Clearly off" has to stay longer than two blocks: some DAWs count the bar
//   a block too late, and moving back and forth would play notes twice.
// ============================================================================
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>

class PnordeBeatFinder
{
public:
    // The song stands still, or the DAW tells the beat by itself.
    void forget() noexcept { running = false; }
    // The beat at the start of this block, in quarter notes.
    // samples: the time of the song (hasTime = false: the DAW does not say). bar: its number (hasBar = false: not known).
    double find(long long samples, bool hasTime, long long bar, bool hasBar, double bpm, int numerator, int denominator, double rate, int block) noexcept
    {
        if (!(rate > 0.0)) return 0.0;
        bpm = std::isfinite(bpm) && bpm >= 1.0 && bpm <= 1000.0 ? bpm : 120.0;
        const double barBeats = numerator > 0 && numerator < 1000 && denominator > 0 ? numerator * 4.0 / denominator : 4.0;
        if (!hasTime) samples = running ? expected : 0;
        const bool goesOn = running && std::llabs(samples - expected) <= 1;
        if (!goesOn) { beatThere = static_cast<double>(samples) / rate * (bpm / 60.0); there = samples; }
        else if (bpm != tempo) { beatThere = beatAt(samples, rate); there = samples; }
        const double lastBlock = goesOn ? static_cast<double>(length) / rate * (tempo / 60.0) : 0.0;
        tempo = bpm;
        if (goesOn && hasBar && hadBar && bar == lastBar + 1)
        {
            const double now = beatAt(samples, rate), start = std::round(now / barBeats) * barBeats, off = now - start;
            if (off < -(2.0 * lastBlock + 0.02) || off > 2.0 * lastBlock + 0.02) { beatThere = start + 0.5 * lastBlock; there = samples; }
        }
        lastBar = bar; hadBar = hasBar; length = std::max(0, block); expected = samples + length; running = true;
        return beatAt(samples, rate);
    }
private:
    double beatAt(long long samples, double rate) const noexcept { return beatThere + static_cast<double>(samples - there) / rate * (tempo / 60.0); }
    double beatThere = 0.0, tempo = 120.0;          // at the time `there` the song was on this beat
    long long there = 0, expected = 0, lastBar = 0;
    int length = 0;                                 // of the block before
    bool running = false, hadBar = false;
};
