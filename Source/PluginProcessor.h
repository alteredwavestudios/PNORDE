// ============================================================================
// PluginProcessor.h - what the engine offers to everybody else
// ============================================================================
// WHAT IT DOES
//   The list of everything the engine stores (lanes, chords, strums, programs) and every
//   function the interface may call. Read this file first when you want to know what PNORDE
//   can remember.
// WHO USES IT
//   PluginProcessor.cpp fills it in; PluginEditor and the tests call it.
// HOW TO CHANGE IT
//   declare a new value next to its neighbours and give it the value an OLD song should have,
//   because old songs do not contain it.
// BE CAREFUL
//   values shared by the window and the audio thread are std::atomic. Keep it that way: it is
//   what makes it safe to turn a dial while the music plays.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include <limits>

#include <JuceHeader.h>
#include <cstdint>
#include <atomic>
#include <array>
#include <memory>
#include "PnordeLimits.h"
#include "PnordeStringTunings.h"
#include "PnordeLane.h"
#include "PnordeMutate.h"
#include "PnordeChordMemory.h"
#include "PnordeChordBuilderState.h"
#include "PnordePitchPriority.h"
#include "PnordeChordTransform.h"
#include "PnordeStrum.h"
#include "PnordeScales.h"
#include "PnordeMicroOutput.h"
#include "PnordeTuningOutput.h"
#include "PnordeSharedKeys.h"
#include "PnordePlayback.h"
#include "PnordeGlobalReverse.h"
#include "PnordeSwing.h"
#include "PnordeRotation.h"
#include "PnordeDeveloperStats.h"
#include "PnordeMidiBlackBox.h"
#include "PnordeSequenceRender.h"
#include "PnordeHearLoop.h"
#include "PnordeSongRescue.h"
#include "PnordeBass.h"
#include "PnordeChordVolume.h"
#include "PnordeRatchet.h"
#include "PnordeRounds.h"
#include "PnordeNudge.h"
#include "PnordeKeysMove.h"
#include "PnordeTransport.h"
#include "PnordeBeatFinder.h"          // v1.0 beta: LV2 does not tell the beat
#include "PnordeChordFollow.h"
#include "PnordeLearn.h"
#include "PnordeCable.h"
#include <vector>

class PolyrhythmMIDIProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PolyrhythmMIDIProcessor();
    ~PolyrhythmMIDIProcessor() override;

    void prepareToPlay(double sampleRate,
                       int samplesPerBlockExpected) override;

    void releaseResources() override;

    bool isBusesLayoutSupported(
        const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>& audio,
                      juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override
    {
        return JucePlugin_Name;
    }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }

    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }

    void setCurrentProgram(int) override {}
    // LV2 shows this name in a list, the other formats do not show it at all.
    const juce::String getProgramName(int) override { return wrapperType == wrapperType_LV2 ? "New sequence" : juce::String(); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(
        juce::MemoryBlock& destData) override;

    void setStateInformation(
        const void* data, int sizeInBytes) override;

    // Validates a bounded native state before mutating live sequencer data.
    // Intended for loading user-controlled .pnorde files on the message thread.
    bool loadValidatedState(const void* data, int sizeInBytes);

    // ---- A SONG THAT CANNOT BE READ (v0.13.1) -------------------------------
    // PnordeSongRescue.h tells the whole story. While songIsUnread(), PNORDE keeps the data your
    // DAW sent, is silent, and gives the data back when the song is saved.
    bool songIsUnread() const noexcept { return unreadSong.holding(); }
    bool getUnreadSong(juce::MemoryBlock& data) const { return unreadSong.giveBack(data); }
    bool saveUnreadSong(juce::File& where) const;         // into a file; false = that did not work
    void startNewSong() { unreadSong.forget(); }          // from here on the pattern in the window counts
    bool nothingMadeYet();                                // is this still a new PNORDE, in all four programs?
    // PNORDE as it is now. UNDO, presets and DRAG use this one. getStateInformation() is for your
    // DAW: it gives an unread song back instead.
    void writeSong(juce::MemoryBlock& destData) { writeSong(destData, false); }
    // v0.19.0: the same bytes, but only to compare them. A program you never used stays "never used": the
    // moment you go there it still starts as a copy of the one you come from.
    void lookAtSong(juce::MemoryBlock& destData) { writeSong(destData, true); }
    void writeSong(juce::MemoryBlock& destData, bool onlyLooking);
    // v0.19.0: tells your DAW that this song has changes which are not saved yet (PnordeUnsaved.h finds
    // them), so that it asks before it closes. Message thread. songsLoaded() counts the songs the DAW
    // itself put in: those are not changes.
    void tellHostSongChanged() { updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }
    int songsLoaded() const noexcept { return loadedByHost.load(std::memory_order_relaxed); }
    // What the window has to tell. Every kind is told once; programUnread means program 1, and
    // programUnread + 1 to + 3 the other ones.
    enum class News { none, hostDataUnread, oldSongInFile, programUnread };
    News takeNews() noexcept;
    juce::File getRescuedFile() const { const juce::ScopedLock sl(programMutex); return rescuedFile; }

    // Experimental, opt-in diagnostics: NOT saved to projects, NOT automated.
    // String creation happens only when the Settings UI requests a report.
    bool isDeveloperModeEnabled() const noexcept { return developerStats.enabled(); }
    void setDeveloperModeEnabled(bool on) noexcept { developerStats.setEnabled(on); }
    void resetDeveloperStats() noexcept
    {
        developerStats.reset();
        midiBlackBox.requestReset(); // Audio thread will reset its own history.
    }
    juce::String getDeveloperReport() const;

    // Four independent complete scenes. 0..3, host-automatable as "PNORDE Program".
    // Programme changes are applied on the JUCE message thread, never by
    // serialising XML or allocating storage in the real-time audio callback.
    static constexpr int programCount = 4;
    int getSelectedProgram() const noexcept;
    void selectProgram(int index);
    void applyPendingProgramChange(int destination);
    // Program-bank operations run on the message thread. Copy/reset are atomic
    // at the bank level, never on the real-time audio callback.
    bool copyProgram(int source, int destination);
    bool resetProgram(int index);

    // A PROGRAM trigger is active WHENEVER THE PROGRAM LANE IS ON.
    // There is no second AUTO/MANUAL switch to remember. Selecting a Program
    // manually changes it now; the next enabled PROGRAM cell can change it
    // again, just like any other sequenced automation.
    //
    // We keep the old AutoArmed method names as BACKWARD-COMPATIBLE ALIASES:
    // older source code and old project-state attributes may still use them,
    // but they no longer represent a separate user-facing setting.
    bool getProgramLaneEnabled() const noexcept
    { return programLaneEnabled.load(std::memory_order_acquire); }
    void setProgramLaneEnabled(bool enabled) noexcept
    {
        programLaneEnabled.store(enabled, std::memory_order_release);
        // Mirror the historic AUTO flag purely for old state compatibility.
        programLaneAutoArmed.store(enabled, std::memory_order_release);
        // Discard any message prepared under the previous enabled state.
        pendingSequencedProgram.store(0, std::memory_order_release);
        manualProgramEpoch.fetch_add(1, std::memory_order_acq_rel);
        programLaneRestartRequested.store(true, std::memory_order_release);
    }
    // v0.10.0: the CHORD lane (with its STRUM strip) is opt-in. A new PNORDE starts
    // without it; ADD LANE brings it in. Hidden = silent, but its chords are kept.
    // Projects saved before v0.10.0 have no flag and always load with it shown.
    bool getChordLaneShown() const noexcept { return chordLaneShown.load(std::memory_order_acquire); }
    void setChordLaneShown(bool shown) noexcept { chordLaneShown.store(shown, std::memory_order_release); }
    bool getProgramLaneAutoArmed() const noexcept
    { return getProgramLaneEnabled(); }
    void setProgramLaneAutoArmed(bool armed) noexcept
    { setProgramLaneEnabled(armed); }
    // The PROGRAM row can rotate too. Rotation never alters saved step data.
    int getProgramLaneRotation() const noexcept;
    void setProgramLaneRotation(int steps) noexcept;
    int getProgramLaneValue(int step) const noexcept;
    void setProgramLaneValue(int step, int value) noexcept;
    int getProgramLaneLength() const noexcept;
    void setProgramLaneLength(int length) noexcept;
    int getProgramLaneDivision() const noexcept;
    void setProgramLaneDivision(int value) noexcept;
    int getProgramLaneTiming() const noexcept;
    void setProgramLaneTiming(int value) noexcept;
    int getProgramLaneStart() const noexcept;
    void setProgramLaneStart(int value) noexcept;
    int getProgramLaneCurrentStep() const noexcept;
    float getProgramLaneProgress() const noexcept;
    bool duplicateLanePattern(int row); // doubles all relevant step data (<=128)
    // v0.11.0: copy / paste / clear one lane (message thread). `kind` says which
    // lanes may take it: 0..6 the fixed lanes, 100 + type an added lane, 50 CHORD.
    struct LaneClip
    {
        struct Chord { std::array<int, 12> notes {}; int count = 0, semitones = 0, octaves = 0, options = 0, key = 0, recipe = 0, strum = 0; int chance = 100, rounds = 0, strumChance = 100, strumRounds = 0; std::uint64_t slides = 0; int from = 0, matchFrom = 0; bool exception = false; };
        int kind = -1, length = 16, start = 0, rotation = 0, direction = 0, division = 0, timing = 0, swing = 50;
        juce::String name;
        std::array<int, 128> value {}, chance {}, glide {}, extra {};
        std::array<std::int64_t, 128> rolls {};              // v0.23.0: the wishes of RATCHET cells
        std::array<int, 128> rounds {}, nudge {};            // v0.25.0: every Nth time; early / late (SEQ)
        int begin = 0;                                       // v0.23.0: the BEGINNING marker
        std::vector<Chord> chords;
    };
    static constexpr int chordClip = 50;
    int laneClipKind(int row) const noexcept { return row < 0 || row >= laneCount ? -1 : row < baseLanes ? row : 100 + getOptionalLaneType(row); }
    LaneClip copyLane(int row) const;
    bool pasteLane(int row, const LaneClip& clip);
    void clearLane(int row);
    LaneClip copyChordLane() const;
    bool pasteChordLane(const LaneClip& clip);


    // CHORD MEMORY: 128 step slots in EACH Quick Program. Filled steps
    // replace the monophonic PITCH note when SEQ triggers; empty steps use PITCH.
    // Chords store absolute MIDI note numbers, ignoring global key and scale.
    static constexpr int maxChordNotes = PnordeChordMemory::maxNotes;
    // CHORD has its own polymetric length/clock, but SEQ still triggers notes.
    int getChordLaneLength() const noexcept;
    void setChordLaneLength(int length) noexcept;
    int getChordLaneDivision() const noexcept;
    void setChordLaneDivision(int division) noexcept;
    int getChordLaneTiming() const noexcept;
    void setChordLaneTiming(int timing) noexcept;
    int getChordLaneStart() const noexcept;
    void setChordLaneStart(int step) noexcept;
    int getChordLaneCurrentStep() const noexcept;
    // v0.14.0 DIRECTION of the chords and of a FREE strum lane, like the other lanes: PnordePlayback
    // forward, backward, pingPong, randomStep. A LINKED strum always goes along with its chord.
    int getChordDirection() const noexcept { return chordDirection.load(std::memory_order_relaxed); }
    void setChordDirection(int d) noexcept { chordDirection.store(PnordeLimits::direction.keep(d), std::memory_order_relaxed); }
    int getStrumDirection() const noexcept { return strumDirection.load(std::memory_order_relaxed); }
    void setStrumDirection(int d) noexcept { strumDirection.store(PnordeLimits::direction.keep(d), std::memory_order_relaxed); }
    // Do the chords go along with REVERSE? A song from before v0.14.0 is `undecided`: its chords go on
    // forwards as they always did, until you click REVERSE yourself.
    enum ChordReverse { undecided = 0, withReverse = 1, neverReverse = 2 };
    int getChordReverse() const noexcept { return chordReverse.load(std::memory_order_relaxed); }
    void setChordReverse(int v) noexcept { chordReverse.store(PnordeLimits::chordReverse.keep(v), std::memory_order_relaxed); }
    // "Play patterns backwards" of the STRUM menu: is each strum itself read from its end?
    enum StrumBackwards { strumsAsWritten = 0, strumsWithChords = 1, strumsAlwaysBack = 2 };
    int getStrumBackwards() const noexcept { return strumBackwards.load(std::memory_order_relaxed); }
    void setStrumBackwards(int v) noexcept { strumBackwards.store(PnordeLimits::chordReverse.keep(v), std::memory_order_relaxed); }
    float getChordLaneProgress() const noexcept;

    // ---- STRUM (v0.9.0) ------------------------------------------------------
    // A strip under CHORD saying HOW each chord is played (block, strummed,
    // picked, arpeggiated - see PnordeStrum.h). LINKED (default) = it shares
    // CHORD's length / clock / start, so step N styles chord N. FREE = its
    // own length and clock, for polyrhythmic strumming against the chords.
    // Every step defaults to BLOCK, so old projects sound exactly the same.
    bool getStrumShown() const noexcept { return strumShown.load(std::memory_order_relaxed); }
    void setStrumShown(bool shown) noexcept { strumShown.store(shown, std::memory_order_relaxed); }
    bool getStrumLinked() const noexcept { return strumLinked.load(std::memory_order_relaxed); }
    void setStrumLinked(bool linked) noexcept { strumLinked.store(linked, std::memory_order_relaxed); }
    int getStrumLength() const noexcept;          // the length actually used
    int getStrumOwnLength() const noexcept { return strumLength.load(std::memory_order_relaxed); }
    void setStrumLength(int length) noexcept;
    int getStrumDivision() const noexcept;
    void setStrumDivision(int division) noexcept;
    int getStrumTiming() const noexcept;
    void setStrumTiming(int timing) noexcept;
    int getStrumStart() const noexcept;
    void setStrumStart(int step) noexcept;
    // FEEL: how spread the strums are, 25% (tight) .. 300% (lazy).
    int getStrumFeel() const noexcept { return strumFeel.load(std::memory_order_relaxed); }
    void setStrumFeel(int percent) noexcept { strumFeel.store(PnordeLimits::strumFeel.keep(percent), std::memory_order_relaxed); }
    // v0.9.1: patterns are in real note values. LOCK 0 = locked to the bar
    // (the strumming hand never stops), 1 = restart at every STRUM step.
    int getStrumLock() const noexcept { return strumLock.load(std::memory_order_relaxed); }
    void setStrumLock(int mode) noexcept { strumLock.store(PnordeLimits::onOff.keep(mode), std::memory_order_relaxed); }
    // SWING: 0 = each pattern's own feel, otherwise 50 (straight) .. 75 percent.
    int getStrumSwing() const noexcept { return strumSwing.load(std::memory_order_relaxed); }
    // v0.9.2 CHORD PLAY: 0 = chords play when SEQ triggers (classic, one
    // voice: a step plays its chord OR its PITCH note); 1 = OWN CLOCK: every
    // CHORD step plays for its whole length through its STRUM pattern, while
    // SEQ / PITCH play a melody on top (a band: chords + melody together).
    int getChordPlayMode() const noexcept { return chordPlayMode.load(std::memory_order_relaxed); }
    void setChordPlayMode(int mode) noexcept { chordPlayMode.store(PnordeLimits::playMode.keep(mode), std::memory_order_relaxed); }
    // OWN CLOCK chord MIDI channel: 0 = PNORDE's channel, 1..16 = that channel.
    int getChordChannel() const noexcept { return chordChannelSetting.load(std::memory_order_relaxed); }
    void setChordChannel(int channel) noexcept { chordChannelSetting.store(PnordeLimits::channelOrSame.keep(channel), std::memory_order_relaxed); }
    // OWN CLOCK chord velocity (1..127): the VELOCITY lane belongs to the melody.
    int getChordVelocity() const noexcept { return chordVelocitySetting.load(std::memory_order_relaxed); }
    void setChordVelocity(int velocity) noexcept { chordVelocitySetting.store(PnordeLimits::velocity.keep(velocity), std::memory_order_relaxed); }
    // v0.20.0 VOLUME of the chords beside a melody, 0..150 %: the slider in the CHORD header (PnordeChordVolume.h).
    // The last step before a note is sent, so no strum and no velocity that is stored ever changes. 100 = as it always was.
    int getChordVolume() const noexcept { return chordVolumeSetting.load(std::memory_order_relaxed); }
    void setChordVolume(int percent) noexcept { chordVolumeSetting.store(PnordeLimits::chordVolume.keep(percent), std::memory_order_relaxed); }
    // ---- v0.17.0 BASS (PnordeBass.h): a line of its own under the chords ----------------------
    // The lane belongs to the CHORD lane: without that one it is silent. Its cells hold parts to play
    // ("the fifth"), so the notes follow whatever chords are there. Saved with the Quick Program.
    bool getBassOn() const noexcept { return bassOn.load(std::memory_order_relaxed); }
    void setBassOn(bool on) noexcept { bassOn.store(on, std::memory_order_relaxed); }
    bool bassPlays() const noexcept { return getBassOn() && getChordLaneShown(); }
    int getBassCell(int i) const noexcept { return juce::isPositiveAndBelow(i, maxSteps) ? bassCells[static_cast<size_t>(i)].load(std::memory_order_relaxed) : 0; }
    void setBassCell(int i, int packed) noexcept { if (juce::isPositiveAndBelow(i, maxSteps)) bassCells[static_cast<size_t>(i)].store(PnordeLimits::bassCell.keep(packed), std::memory_order_relaxed); }
    int getBassLength() const noexcept { return bassLength.load(std::memory_order_relaxed); }
    void setBassLength(int cells) noexcept { bassLength.store(PnordeLimits::laneLength.keep(cells), std::memory_order_relaxed); }
    int getBassDivision() const noexcept { return bassDivision.load(std::memory_order_relaxed); }
    void setBassDivision(int index) noexcept { bassDivision.store(PnordeLimits::division.keep(index), std::memory_order_relaxed); }
    int getBassTiming() const noexcept { return bassTiming.load(std::memory_order_relaxed); }
    void setBassTiming(int index) noexcept { bassTiming.store(PnordeLimits::timing.keep(index), std::memory_order_relaxed); }
    int getBassSwing() const noexcept { return bassSwing.load(std::memory_order_relaxed); }
    void setBassSwing(int percent) noexcept { bassSwing.store(PnordeLimits::swing.keep(percent), std::memory_order_relaxed); }
    // 0 = PNORDE's channel, 1..16 = that channel.
    int getBassChannel() const noexcept { return bassChannel.load(std::memory_order_relaxed); }
    void setBassChannel(int channel) noexcept { bassChannel.store(PnordeLimits::channelOrSame.keep(channel), std::memory_order_relaxed); }
    // The lowest note the bass may play (28 = the low E of a bass guitar).
    int getBassLowest() const noexcept { return bassLowest.load(std::memory_order_relaxed); }
    void setBassLowest(int note) noexcept { bassLowest.store(PnordeLimits::bassLowest.keep(note), std::memory_order_relaxed); }
    // What the BASS tab was set to, as text.
    juce::String getBassMemory() const { const juce::SpinLock::ScopedLockType lock(memoryLock); return bassMemory; }
    void setBassMemory(const juce::String& text) { const juce::SpinLock::ScopedLockType lock(memoryLock); bassMemory = text.substring(0, 4096); }
    // What THIS PNORDE plays: everything, only the bass, or all but the bass. So a copy on a second track can
    // play the bass on another sound. For the whole song, not per Quick Program.
    enum BassPart { bassAndAll = 0, onlyTheBass, allButTheBass, onlyTheChords };      // onlyTheChords: for renderSequence only, it is never saved
    int getBassPart() const noexcept { return bassPart.load(std::memory_order_relaxed); }
    void setBassPart(int part) noexcept { bassPart.store(PnordeLimits::bassPart.keep(part), std::memory_order_relaxed); }
    // For pictures: the lane as it is now, a chord as the bass sees it, the key, and where the bass is
    // (beats since the first step; below 0 = it does not play).
    PnordeBass::Lane getBassLane() const noexcept;
    PnordeBass::Harmony getChordHarmony(int step) const noexcept;
    int getChordPlayed(int step) const noexcept;             // v0.23.0: the notes that sound, one bit per pitch class (bit 0 = C)
    PnordeBass::Tonality getBassTonality() const noexcept;
    // Which CHORD step sounds in the n-th cell after the song started? (START, DIRECTION and REVERSE count.)
    int getChordStepForTick(std::int64_t tick) const noexcept;
    double getBassStepBeats() const noexcept;
    double getChordStepBeats() const noexcept;
    double getBassBeat() const noexcept { return bassBeat.load(std::memory_order_relaxed); }

    // v0.9.1 KEYS THRU: your MIDI keyboard decides the notes. PNORDE stops
    // sending its own PITCH / CHORD notes but keeps every modulation (CC
    // lanes, SLIDE bends, AFTERTOUCH ...), and plays the keys you hold
    // through STRUM and NOTE REPEAT. Global (not per Quick Program).
    bool getKeysThru() const noexcept { return keysThru.load(std::memory_order_relaxed); }
    void setKeysThru(bool on) noexcept { keysThru.store(on, std::memory_order_relaxed); if (on) keysMoving.fetch_and(~1, std::memory_order_relaxed); }
    // v0.25.0 KEYS: MOVE (PnordeKeysMove.h): the key you press moves the whole sequence. Global, like KEYS THRU, and only
    // one of the two can be on. The lanes stay as they are; the notes are moved on their way out.
    PnordeKeysMove::Settings getKeysMove() const noexcept { return PnordeKeysMove::Settings::from(keysMoving.load(std::memory_order_relaxed)); }
    void setKeysMove(PnordeKeysMove::Settings s) noexcept { if (s.on) keysThru.store(false, std::memory_order_relaxed); keysMoving.store(s.packed(), std::memory_order_relaxed); }
    int getMovingKey() const noexcept { return movingKey.load(std::memory_order_relaxed); }                    // the key that plays now, -1 = as written
    bool isWaitingForKey() const noexcept { return movingWaits.load(std::memory_order_relaxed); }              // LET GO: STOPS, and no key is down
    // v0.15.0 When the DAW stops, all lanes go back to their first step (as RESET does), so the next
    // play starts at the top. false: they stay where they were and go on from there (PNORDE before
    // v0.15). Kept with the song, the same for all four programs.
    bool getResetOnStop() const noexcept { return resetOnStop.load(std::memory_order_relaxed); }
    void setResetOnStop(bool on) noexcept { resetOnStop.store(on, std::memory_order_relaxed); }
    // v0.25.1 What makes it play (PnordeTransport.h). 0 = as always: it plays when the DAW plays. Kept with the song, the same
    // for all four programs. The two switches in the bottom row are these bits.
    // v1.0.0: as a program of its own there is no DAW that could start PNORDE, so the play button always works. The song keeps
    // what it has stored (savedPlayback), and goes back into a DAW as it was (PnordeStandalone.h).
    bool runsAlone() const noexcept { return wrapperType == juce::AudioProcessor::wrapperType_Standalone; }
    int savedPlayback() const noexcept { return playback.load(std::memory_order_relaxed); }
    int getPlayback() const noexcept { return savedPlayback() | (runsAlone() ? static_cast<int>(PnordeTransport::alsoAlone) : 0); }
    void setPlayback(int switches) noexcept;
    bool playsAlsoAlone() const noexcept { return (getPlayback() & PnordeTransport::alsoAlone) != 0; }            // WITH DAW ONLY is off
    bool playsWhileKeyIsDown() const noexcept { return (getPlayback() & PnordeTransport::whileKeyIsDown) != 0; }  // HOLD A KEY
    bool isWaitingForHeldKey() const noexcept { return waitsForHeldKey.load(std::memory_order_relaxed); }         // everything is ready, only the key is missing
    bool isPlayPressed() const noexcept;                      // does the play button show "pause"?
    void pressPlay() noexcept;                                // a click on it
    // v0.25.1 KEYS: MOVE, KEEPS PLAYING: back to the key it was written in (RESTORE in the CHORD lane).
    void forgetMovingKey() noexcept { movingKeyForgotten.store(true, std::memory_order_release); movingKey.store(PnordeKeysMove::never, std::memory_order_relaxed); }
    // v0.9.3: with KEYS THRU, are the held keys played through STRUM patterns?
    // OFF (default): keys pass straight through. Global, like KEYS THRU.
    bool getKeysFollowStrum() const noexcept { return keysFollowStrum.load(std::memory_order_relaxed); }
    void setKeysFollowStrum(bool on) noexcept { keysFollowStrum.store(on, std::memory_order_relaxed); }
    // v0.9.3 HUMAN feel for STRUM / own-clock chords: 0 = machine-exact.
    int getStrumHumanise() const noexcept { return strumHumanise.load(std::memory_order_relaxed); }
    void setStrumHumanise(int v) noexcept { strumHumanise.store(PnordeLimits::percent.keep(v), std::memory_order_relaxed); }
    // v0.13.1 NOTE LENGTH: how long short strokes sound, 0 = as written .. 50 = natural .. 100 = joined
    // (PnordeStrum.h). A new song starts natural; a song from before v0.13.1 has no such value and gets 0.
    int getStrumNoteLength() const noexcept { return strumNoteLength.load(std::memory_order_relaxed); }
    void setStrumNoteLength(int v) noexcept { strumNoteLength.store(PnordeLimits::percent.keep(v), std::memory_order_relaxed); }
    // v0.9.5 GROOVE template (micro-timing + accents), its depth, and VOICE BALANCE.
    int getStrumGroove() const noexcept { return strumGroove.load(std::memory_order_relaxed); }
    void setStrumGroove(int v) noexcept { strumGroove.store(juce::jlimit(0, PnordeGroove::templateCount - 1, v), std::memory_order_relaxed); }
    int getStrumGrooveDepth() const noexcept { return strumGrooveDepth.load(std::memory_order_relaxed); }
    void setStrumGrooveDepth(int v) noexcept { strumGrooveDepth.store(PnordeLimits::percent.keep(v), std::memory_order_relaxed); }
    int getVoiceBalance() const noexcept { return voiceBalance.load(std::memory_order_relaxed); }
    // v0.9.7 HUMAN FEEL: 6 values, -1 = follows HUMAN (state-only, see PnordeFeel.h).
    // v0.9.9 DRAG SEQUENCE: a copy of this PNORDE plays every lane ahead, from the
    // start, for bars + beats (host time signature) and the MIDI comes back as a
    // clean clip: no program changes, no CHANNEL lane, notes closed at the end.
    // Message thread only (it builds a whole processor). The live one is untouched.
    struct SequenceRender
    {
        std::vector<PnordeSequenceRender::Event> events;
        double bpm = 120.0, lengthBeats = 0.0;
        int numerator = 4, denominator = 4;
    };
    // part: a BassPart, or -1 = what this PNORDE plays anyway.
    SequenceRender renderSequence(int bars, int beats, double renderRate = 48000.0, int renderBlock = 128, int part = -1);
    int getRenderBars() const noexcept { return renderBars.load(std::memory_order_relaxed); }
    int getRenderBeats() const noexcept { return renderBeats.load(std::memory_order_relaxed); }
    void setRenderLength(int bars, int beats) noexcept
    {
        bars = juce::jlimit(0, PnordeSequenceRender::maxBars, bars);
        beats = juce::jlimit(0, PnordeSequenceRender::maxBeats, beats);
        if (bars == 0 && beats == 0) bars = 1;
        renderBars.store(bars, std::memory_order_relaxed);
        renderBeats.store(beats, std::memory_order_relaxed);
    }
    int getHostNumerator() const noexcept { return hostNumerator.load(std::memory_order_relaxed); }
    int getHostDenominator() const noexcept { return hostDenominator.load(std::memory_order_relaxed); }
    void setHostTimeSignatureForTest(int n, int d) noexcept { hostNumerator.store(n); hostDenominator.store(d); }
    // v0.9.8 METER for STRUM accents (PnordeMeter index; 0 = 4/4, the old behaviour).
    int getStrumMeter() const noexcept { return strumMeter.load(std::memory_order_relaxed); }
    void setStrumMeter(int m) noexcept { strumMeter.store(PnordeMeter::clampIndex(m), std::memory_order_relaxed); }
    PnordeFeel::Values getHumanFeel() const noexcept
    {
        PnordeFeel::Values v {};
        for (int f = 0; f < PnordeFeel::fieldCount; ++f) v[static_cast<size_t>(f)] = humanFeel[static_cast<size_t>(f)].load(std::memory_order_relaxed);
        return v;
    }
    void setHumanFeel(const PnordeFeel::Values& values) noexcept
    {
        const auto v = PnordeFeel::clampValues(values);
        for (int f = 0; f < PnordeFeel::fieldCount; ++f) humanFeel[static_cast<size_t>(f)].store(v[static_cast<size_t>(f)], std::memory_order_relaxed);
    }
    // v0.9.7: the COMPOSITION panel's last settings (opaque text it writes and reads back).
    juce::String getCompositionMemory() const { const juce::SpinLock::ScopedLockType lock(memoryLock); return compositionMemory; }
    void setCompositionMemory(const juce::String& text) { const juce::SpinLock::ScopedLockType lock(memoryLock); compositionMemory = text.substring(0, 16384); }
    // v0.11.0: the RHYTHM panel's settings, kept the same way.
    juce::String getRhythmMemory() const { const juce::SpinLock::ScopedLockType lock(memoryLock); return rhythmMemory; }
    void setRhythmMemory(const juce::String& text) { const juce::SpinLock::ScopedLockType lock(memoryLock); rhythmMemory = text.substring(0, 16384); }
    // v0.11.0: how each string instrument is tuned, and its capo (PnordeStringTunings setup).
    int getStringSetup(int instrument) const noexcept
    { return instrument >= 0 && instrument < 6 ? stringSetup[static_cast<size_t>(instrument)].load(std::memory_order_relaxed) : 0; }
    void setStringSetup(int instrument, int setup) noexcept
    { if (instrument >= 0 && instrument < 6) stringSetup[static_cast<size_t>(instrument)].store(PnordeStringTunings::clean(instrument, setup), std::memory_order_relaxed); }
    void setVoiceBalance(int v) noexcept { voiceBalance.store(PnordeLimits::percent.keep(v), std::memory_order_relaxed); }
    // Guitar slides between the same shape 1-2 frets apart (pitch bend).
    bool getStrumSlides() const noexcept { return strumSlides.load(std::memory_order_relaxed); }
    void setStrumSlides(bool on) noexcept { strumSlides.store(on, std::memory_order_relaxed); }
    // Hear the keys you play while recording a chord into a CHORD step.
    bool getChordInputMonitor() const noexcept { return chordInputMonitor.load(std::memory_order_relaxed); }
    void setChordInputMonitor(bool on) noexcept { chordInputMonitor.store(on, std::memory_order_relaxed); }
    int getKeysHeldCount() const noexcept { return keysHeldPublished.load(std::memory_order_relaxed); }
    void setStrumSwing(int percent) noexcept
    { strumSwing.store(percent <= 0 ? 0 : juce::jlimit(50, PnordeLimits::strumSwing.highest, percent), std::memory_order_relaxed); }
    int getStrumStep(int step) const noexcept;    // packed, see PnordeStrum::pack
    void setStrumStep(int step, int packed) noexcept;
    int getStrumCurrentStep() const noexcept { return strumCurrent.load(std::memory_order_relaxed); }
    float getStrumProgress() const noexcept { return strumProgress.load(std::memory_order_relaxed); }
    // Length of one STRUM step in beats (includes division, timing, global clock).
    double getStrumStepBeats() const noexcept;
    // The shape of the chord in CHORD step `step` (for pattern availability).
    PnordeStrum::ChordShape getChordShape(int step) const noexcept;
    // True when any step uses a pattern other than BLOCK.
    bool strumInUse() const noexcept { return strumActiveSteps.load(std::memory_order_relaxed) > 0; }
    // Repeat all stored chord voicings and transforms into the second half.
    // Does NOT alter Quick Programs, clocks, or MIDI scheduling.
    bool duplicateChordLanePattern() noexcept;
    // Editor-only: copy complete step data, including origin key, without changing clocks.
    bool copyChordStep(int source, int destination) noexcept;
    int getChordNoteCount(int step) const noexcept;
    int getChordNote(int step, int voice) const noexcept;
    void setChordNotes(int step, const std::array<int, maxChordNotes>& notes,
                       int count) noexcept;
    // When creating a NEW chord, its origin key is the current global key.
    // Kept separately so the existing Follow KEY + SCALE logic stays non-destructive.
    void markChordRecordedInCurrentKey(int step) noexcept;
    // Per-program PITCH/CHORD priority: when false, CHORD is ignored and PITCH
    // plays on all SEQ triggers. When true, recorded CHORDs override PITCH.
    // Every PITCH cell defaults ON, including all legacy projects. OFF means
    // 'defer to CHORD, otherwise reuse the last sounding monophonic pitch'.
    // The original numeric pitch is never erased.
    bool getPitchCellEnabled(int step) const noexcept;
    void setPitchCellEnabled(int step, bool enabled) noexcept;
    bool getChordPriority() const noexcept { return chordPriority.load(std::memory_order_relaxed); }
    void setChordPriority(bool chord) noexcept { chordPriority.store(chord, std::memory_order_relaxed); }
    int getChordSemitones(int step) const noexcept;
    int getChordOctaves(int step) const noexcept;
    // Optional GUI-only builder recipe. Zero means MIDI-recorded/legacy.
    int getChordBuilderRecipe(int step) const noexcept;
    void setChordBuilderRecipe(int step, int packed) noexcept;
    // v0.12.0 ROPES: how far away each note of this chord starts before it slides into
    // place (PnordeChordMemory::packSlides). New notes (setChordNotes) forget them.
    std::uint64_t getChordSlides(int step) const noexcept;
    void setChordSlides(int step, std::uint64_t packed) noexcept;
    bool getChordFollowOctave(int step) const noexcept;
    // v0.9.4 MOVE WITH OCTAVE: this chord follows the GLOBAL OCTAVE dial.
    bool getChordMoveOctave(int step) const noexcept;
    void setChordMoveOctave(int step, bool enabled) noexcept;
    int movedWithOctave(int step, int midi) const noexcept;
    int chordVoicePitch(int step, int voice, bool useOctave, int octaveOffset, bool followScale, double& cents) const noexcept;
    bool getChordFollowScale(int step) const noexcept;       // does it go along with KEY and SCALE now? (the switch of the lane counts)
    // v0.25.1 MATCH KEY (PnordeChordFollow.h): one switch for the whole CHORD lane: all chords go along with KEY and SCALE.
    // What each chord has set for itself is kept and counts again when the switch is off. A chord can be an exception.
    bool getChordMatch() const noexcept { return chordMatch.load(std::memory_order_relaxed); }
    void setChordMatch(bool on) noexcept;
    bool isChordException(int step) const noexcept { return juce::isPositiveAndBelow(step, maxSteps) && chordExceptions[static_cast<size_t>(step)].load(std::memory_order_relaxed); }
    bool getChordOwnFollow(int step) const noexcept { return juce::isPositiveAndBelow(step, maxSteps) && (chordOptions[static_cast<size_t>(step)].load(std::memory_order_relaxed) & 2) != 0; }
    void setChordOwnFollow(int step, bool enabled) noexcept;  // new chords of a generator: their own setting, and no exception
    void chordWrittenIn(int step, int scale) noexcept;        // its notes were made for this scale
    void beforeScaleTurns() noexcept;                         // SCALE is about to be changed by hand
    double chordExact(int step, int note, bool useOctave = false, int octaveOffset = 0) const noexcept;      // what a stored note of this step sounds like, -1 = nothing
    int getChordRecordedKey(int step) const noexcept;
    void setChordSemitones(int step, int semis) noexcept;
    void setChordOctaves(int step, int octaves) noexcept;
    void setChordFollowOctave(int step, bool enabled) noexcept;
    void setChordFollowScale(int step, bool enabled) noexcept;
    bool beginChordRecording(int step) noexcept;
    bool finishChordRecording() noexcept;
    void cancelChordRecording() noexcept;
    int recordingChordStep() const noexcept
    { return chordRecordingStep.load(std::memory_order_acquire); }
    int capturedChordNoteCount() const noexcept;
    // GUI-only read of distinct live MIDI pitches; no allocations or locks.
    // Returns up to 12 notes (same data the STOP & SAVE button would store).
    int copyCapturedChordNotes(std::array<int, maxChordNotes>& output) const noexcept;

    // External routing: empty identifier = host MIDI, otherwise a Windows MIDI output.
    juce::Array<juce::MidiDeviceInfo> getAvailableMidiOutputs() const;
    juce::String getMidiOutputIdentifier() const;
    juce::String setMidiOutputIdentifier(const juce::String& identifier);
    bool isExternalMidiOutputActive() const noexcept;
    // Diagnostic counter (read from the UI); no host-visible parameter added.
    unsigned getExternalMidiDroppedEvents() const noexcept;

    void requestPlay();
    bool getPlayEnabled() const noexcept
    { return parameters.getRawParameterValue("pn_play_enabled")->load() >= 0.5f; }
    void setPlayEnabled(bool enabled) noexcept;
    void requestSequenceReset() noexcept;
    void requestLaneReset(int row) noexcept;
    int getLaneResetCounter(int row) const noexcept;
    double getLanePhaseOrigin(int row) const noexcept;
    int getHppdFps() const noexcept
    { return juce::jlimit(1,60,static_cast<int>(parameters.getRawParameterValue(
        "pn_hppd_fps")->load(std::memory_order_relaxed))); }
    void setHppdFps(int fps) noexcept;
    // v0.7.9: HPPD v2 settings + lane patch matrix (PnordeHppd::Config text).
    // Message-thread UI state saved with the project; never read by processBlock.
    juce::String getHppdConfig() const;
    void setHppdConfig(const juce::String& text);
    int getVibesBleed() const noexcept
    { return static_cast<int>(parameters.getRawParameterValue("pn_vibes_bleed")->load(std::memory_order_relaxed)); }
    void setVibesBleed(int amount) noexcept;
    int getResetCounter() const noexcept
    { return static_cast<int>(parameters.getRawParameterValue("pn_reset_counter")->load()); }
    bool getGlobalReverse() const noexcept
    { return parameters.getRawParameterValue("pn_global_reverse")->load(std::memory_order_relaxed) >= 0.5f; }
    void setGlobalReverse(bool on) noexcept;
    // 0=Forward, 1=Backward, 2=Ping Pong, 3=Random.
    // RANDOM overrides (but does not erase) the older host Direction value.
    // +1 moves the pattern right by one cell, but leaves original cells alone.
    // These offsets belong to the selected Quick Program and the undo history.
    int getLaneRotation(int row) const noexcept;
    void setLaneRotation(int row, int steps) noexcept;
    void bringBackRotation(int row, int steps) noexcept;      // out of a song or a copied lane: exactly this number
    int getLaneDirection(int row) const noexcept;
    void setLaneDirection(int row, int direction) noexcept;
    bool getLowPitchAnchor() const noexcept { return lowPitchAnchor.load(std::memory_order_relaxed); }
    bool getPsychedelicEnabled() const noexcept { return psychedelicEnabled.load(std::memory_order_relaxed); }
    void setPsychedelicEnabled(bool enabled) noexcept { psychedelicEnabled.store(enabled,std::memory_order_relaxed); }
    // HPPD home shape (v0.8.0): 0 Nodal Web, 1 Tesseract, 2 Hypercrystal, 3 Metatron, 4 Clifford Knot, 5 Mosque Halls.
    int getVibesMode() const noexcept { return vibesMode.load(std::memory_order_relaxed); }
    void setVibesMode(int mode) noexcept
    { vibesMode.store(PnordeLimits::vibesMode.keep(mode), std::memory_order_relaxed); }   // HPPD shapes 0..8
    int getPsychedelicIntensity() const noexcept { return psychedelicIntensity.load(std::memory_order_relaxed); }
    void setPsychedelicIntensity(int percent) noexcept
    { psychedelicIntensity.store(PnordeLimits::vibesAmount.keep(percent),std::memory_order_relaxed); }
    bool getVisualGlowEnabled() const noexcept { return visualGlowEnabled.load(std::memory_order_relaxed); }
    void setVisualGlowEnabled(bool enabled) noexcept { visualGlowEnabled.store(enabled, std::memory_order_relaxed); }


    bool getStepEnabled(int index) const noexcept;
    void setStepEnabled(int index, bool enabled) noexcept;

    int getSequenceLength() const noexcept;
    void setSequenceLength(int length) noexcept;

    int getClockDivisionIndex() const noexcept;
    void setClockDivisionIndex(int index) noexcept;

    int getCurrentStep() const noexcept
    {
        return currentStep.load(std::memory_order_relaxed);
    }

    static constexpr int laneCount = 21;
    static constexpr int modRow = 15, expressionRow = 16, vibratoRow = 17;
    static constexpr int panRow = 18, sustainRow = 19, channelLane = 20;
    static constexpr int dedicatedCount = 5;
    static constexpr int baseLanes = 7;
    static constexpr int maxCustomCC = 8;
    static constexpr int optionalCount = PnordeLane::rowCount;
    using LaneType = PnordeLane::Type;
    bool isOptionalLaneEnabled(int row) const noexcept;
    int getOptionalLaneType(int row) const noexcept;
    bool setOptionalLaneType(int row, int type) noexcept;
    bool hasActiveLaneType(int type, int excludingRow = -1) const noexcept;
    int activeCCMacroCount() const noexcept;
    // v0.22.0 RATCHET (PnordeRatchet.h). `on` = false: the lane is the old NOTE REPEAT of an older song.
    PnordeRatchet::Setting getRatchet() const noexcept { return PnordeRatchet::unpack(ratchetSetting.load(std::memory_order_relaxed)); }
    void setRatchet(const PnordeRatchet::Setting& s) noexcept { ratchetSetting.store(PnordeLimits::ratchet.keep(PnordeRatchet::pack(s)), std::memory_order_relaxed); }
    // v0.23.0: the wishes of one cell (the stored one), and how many hits it may have now
    PnordeRatchet::Own getRatchetCell(int step) const noexcept { return juce::isPositiveAndBelow(step, maxSteps) ? PnordeRatchet::unpackOwn(ratchetCells[static_cast<size_t>(step)].load(std::memory_order_relaxed)) : PnordeRatchet::Own {}; }
    void setRatchetCell(int step, const PnordeRatchet::Own& own) noexcept { if (juce::isPositiveAndBelow(step, maxSteps)) { ratchetCells[static_cast<size_t>(step)].store(PnordeRatchet::packOwn(own), std::memory_order_relaxed); if (getMutateRow() >= 0) playAsWritten(ratchetRow(), step); } }
    void clearRatchetCells() noexcept { for (auto& c : ratchetCells) c.store(0, std::memory_order_relaxed); }
    int ratchetMost(int step) const noexcept { return getRatchet().on ? PnordeRatchet::mostFor(getRatchet(), getRatchetCell(step)) : PnordeRatchet::usualMost; }
    int ratchetRow() const noexcept;                          // the row of the RATCHET / NOTE REPEAT lane, -1 = there is none
    PnordeRatchet::Clock ratchetClock(int row) const noexcept;// its cells and the steps of SEQ, counted from beat 0
    int addOptionalLane(int type) noexcept;
    bool roomForLane(int type) const noexcept;                // can one more lane of this kind be added?
    void removeOptionalLane(int row) noexcept;
    // ---- v0.25.0 MUTATE (PnordeMutate.h) -------------------------------------------------------
    // One lane whose cells let other lanes change, and bring them back. What you wrote is never touched: the changes lie on a
    // sheet of their own. A target is a row, or PnordeMutate::chordTarget / strumTarget.
    int getMutateRow() const noexcept { return mutateLane.load(std::memory_order_relaxed); }       // -1 = there is no such lane
    int getMutateTargets() const noexcept { return mutateTargets.load(std::memory_order_relaxed); }// one bit for each lane it changes
    void setMutateTargets(int bits) noexcept;                 // a lane that is taken out plays what is written in it again
    PnordeMutate::Kind mutateKind(int target) const noexcept; // how this lane changes; none = it cannot
    int getMutateSeed() const noexcept { return mutateSeed.load(std::memory_order_relaxed); }
    void setMutateSeed(int seed) noexcept;                    // other dice: it changes in another way
    bool isMutateLocked() const noexcept { return mutateLock != nullptr && mutateLock->load(std::memory_order_relaxed) >= 0.5f; }
    void setMutateLocked(bool locked) noexcept;               // locked = it stays as it is now, also in the song and in a dragged clip
    void restoreMutation() noexcept;                          // everything as it was written
    bool keepMutation();                                      // write what is heard now into the lanes. false = nothing had changed
    bool isMutated() const noexcept { return mutated.load(std::memory_order_relaxed); }
    int getMutation(int target, int cell) const noexcept;     // the sheet itself, PnordeMutate::asWritten = nothing there
    void playAsWritten(int target, int cell) noexcept;        // somebody has changed this cell by hand: it counts again
    unsigned getMutateVersion() const noexcept { return mutateVersion.load(std::memory_order_relaxed); }
    // What the player hears in a cell: heardValue() for numbers, heardGate() for SEQ, heardCell() for lanes that play another cell.
    bool heardGate(int step) const noexcept;
    int heardCell(int target, int cell) const noexcept;
    int getCustomCCCount() const noexcept { return customCCCount.load(); }
    void setCustomCCCount(int count) noexcept { customCCCount.store(PnordeLimits::customLanes.keep(count)); }
    // 0 = custom CC, 1 = expression (CC11), 2 = mod wheel (CC1),
    // 3 = vibrato rate (CC76), 4 = vibrato depth (CC77).
    bool isDedicatedEnabled(int row) const noexcept;
    void setDedicatedEnabled(int row, bool enabled) noexcept;
    int getVibratoDepth(int step) const noexcept;
    void setVibratoDepth(int step, int value) noexcept;
    int getDarknessPercent() const noexcept { return static_cast<int>(parameters.getRawParameterValue("pn_darkness")->load()); }
    void setDarknessPercent(int value) noexcept;
    bool getAnimationsEnabled() const noexcept { return parameters.getRawParameterValue("pn_animations")->load() >= 0.5f; }
    void setAnimationsEnabled(bool b) noexcept;
    bool getScrollFadesEnabled() const noexcept { return scrollFadesEnabled.load(); }
    void setScrollFadesEnabled(bool b) noexcept { scrollFadesEnabled.store(b); }
    bool getTooltipsEnabled() const noexcept { return tooltipsEnabled.load(); }
    void setTooltipsEnabled(bool b) noexcept { tooltipsEnabled.store(b); }
    void requestMidiPanic() noexcept { panicRequested.store(true); }
    // v0.24.1: a new line was written while the song plays. Everything ends, and the chord on its own clock begins again
    // at once. With a plain panic it stayed silent until the next chord.
    void requestFreshNotes() noexcept { chordsGoOn.store(true); panicRequested.store(true); }
    bool getExperimentalLightsEnabled() const noexcept { return experimentalLights.load(std::memory_order_relaxed); }
    void setExperimentalLightsEnabled(bool yes) noexcept { experimentalLights.store(yes, std::memory_order_relaxed); }
    double getHostBpm() const noexcept { return hostBpm.load(std::memory_order_relaxed); }
    double getLaneStepBeats(int row) const noexcept;      // v0.25.0: how long one cell is, without swing
    // 0: standard pitch bend; 1: experimental lower-zone MPE; 2: legacy
    // saved alias for standard. All microtonal scales use an effective +/-2
    // range and keep SLIDE as a tempo-relative pitch approach control.
    int getMicroOutputMode() const noexcept
    { return static_cast<int>(parameters.getRawParameterValue("pn_micro_mode")->load()); }
    void setMicroOutputMode(int mode) noexcept;
    bool getExperimentalPolyPressure() const noexcept
    { return parameters.getRawParameterValue("pn_poly_pressure")->load() >= 0.5f; }
    void setExperimentalPolyPressure(bool enabled) noexcept;
    bool isMicrotonalScaleSelected() const noexcept
    { return PnordeMicroOutput::isMicrotonalScale(getScale()); }
    // ---- v0.9.4 OUTPUT + EXPRESS (footer) ---------------------------------
    // OUTPUT: STANDARD / POLY AT / MPE / KEYMAP (PnordeTuningOutput::Mode).
    // An old project with the experimental MPE switch reads as MPE.
    int getOutputMode() const noexcept
    {
        const int mode = static_cast<int>(parameters.getRawParameterValue("pn_out_mode")->load());
        if (mode > 0) return juce::jlimit(0, PnordeTuningOutput::modeCount - 1, mode);
        return getMicroOutputMode() == PnordeMicroOutput::experimentalMPE ? PnordeTuningOutput::mpe : PnordeTuningOutput::standard;
    }
    void setOutputMode(int mode) noexcept;
    int getMpeMembers() const noexcept
    { return static_cast<int>(parameters.getRawParameterValue("pn_mpe_members")->load()); }
    void setMpeMembers(int members) noexcept;
    enum ExpressField { exDepth = 0, exSpread, exMotion, exRate, exDetune, exTimbre, exRestart, exController, exFieldCount };
    int getExpressValue(int field) const noexcept;
    void setExpressValue(int field, int value) noexcept;
    PnordeTuningOutput::Express getExpress() const noexcept
    {
        PnordeTuningOutput::Express e;
        e.depth = getExpressValue(exDepth); e.spread = getExpressValue(exSpread);
        e.motion = getExpressValue(exMotion); e.rate = getExpressValue(exRate);
        e.detune = getExpressValue(exDetune); e.timbre = getExpressValue(exTimbre);
        e.restart = getExpressValue(exRestart) > 0;
        e.cc = getExpressValue(exController);
        return e;
    }
    // v0.13.0: does a lane of its own (MOD WHEEL, EXPRESSION, a CC lane ...) already move this controller?
    // Then EXPRESS leaves it alone: two hands on one wheel would only fight.
    bool laneMoves(int controller) const noexcept;
    // Steps per octave KEYMAP uses for the current scale (12 for 12-TET scales).
    int getKeymapDivisions() const noexcept { return PnordeTunings::divisionsOf(getScale()); }
    // Writes PNORDE_<N>STEP_<KEY>.scl / .kbm into Documents/PNORDE/Tunings.
    // Returns the .scl file (or an invalid File on failure). Message thread.
    juce::File exportTuningFiles() const;
    // v0.9.4 MY PATTERNS (STRUM EDITOR): text form "slot|family|grid|swing|ms|name|score" per line.
    static juce::String serializeMyStrums();
    // v0.9.6: returns where each saved slot went (-1 = not in the text). A
    // project's pattern never overwrites a different pattern another project
    // (another PNORDE in the session) uses: it moves to a free slot instead.
    static std::array<int, PnordeStrum::userCount> restoreMyStrums(const juce::String& text);
    // v0.9.7 THIS SONG patterns: edited presets that belong to this PNORDE only.
    std::uintptr_t songOwnerId() const noexcept { return reinterpret_cast<std::uintptr_t>(this); }
    int makeSongPattern(const PnordeStrum::UserSlot& slot);   // pattern index, or -1 when all 12 are in use
    void deleteSongPattern(int index);                        // its STRUM steps go back to BLOCK
    juce::String serializeSongStrums() const;
    void restoreSongStrums(const juce::String& text);
    static juce::File myStrumLibraryFile();
    static bool saveMyStrumLibrary();
    static void loadMyStrumLibrary();
    int getEffectiveBendRangeIndex() const noexcept
    {
        // MPE uses the BEND dial for every member channel (default MPE: +/-48);
        // otherwise microtonal scales force +/-2 as before.
        return getOutputMode() == PnordeTuningOutput::mpe ? getBendRangeIndex()
            : PnordeMicroOutput::effectiveBendRangeIndex(isMicrotonalScaleSelected(), getBendRangeIndex());
    }
    // Diagnostics show messages constructed by PNORDE, NOT host delivery.
    int getLastPitchWheelValue() const noexcept { return lastPitchWheel.load(std::memory_order_relaxed); }
    int getPitchWheelSendCount() const noexcept { return pitchWheelSends.load(std::memory_order_relaxed); }
    int getLastTuningOffsetCents() const noexcept { return lastTuningOffsetCents.load(std::memory_order_relaxed); }
    bool getManualTempoEnabled() const noexcept
    { return runsAlone() || parameters.getRawParameterValue("pn_manual_mode")->load() >= 0.5f; }      // without a DAW there is no other tempo
    void setManualTempoEnabled(bool enabled) noexcept;
    double getManualTempoBpm() const noexcept
    {   // v0.17.0: the only parameter that could hold "no number" (a damaged song, a strange host)
        const double bpm = parameters.getRawParameterValue("pn_manual_bpm")->load();
        return std::isfinite(bpm) ? bpm : static_cast<double>(PnordeLimits::bpm.normal);
    }
    void setManualTempoBpm(double bpm) noexcept;
    int getMacroType(int slot) const noexcept;
    void setMacroType(int slot, int type) noexcept;
    int getMacroChannel(int slot) const noexcept; // 0 = follow notes (currently channel 1)
    void setMacroChannel(int slot, int channel) noexcept;
    int getCustomCCNumber(int slot) const noexcept;
    void setCustomCCNumber(int slot, int number) noexcept;
    // ---- PNORDE MIDI CABLE (PnordeCable.h): this MACRO lane moves a knob of the DAW and no longer the synth. For the window, not for the audio thread.
    bool isOnCable(int slot) const noexcept { return slot >= 0 && slot < optionalCount && onCable[static_cast<size_t>(slot)].load(std::memory_order_relaxed); }
    void setOnCable(int slot, bool on);
    int getCablePasses() const noexcept { return cablePasses.load(std::memory_order_relaxed); }      // PnordeCable::Passes: what else goes through it, and not to the DAW
    void setCablePasses(int what);
    int getCableChannel() const noexcept;                  // 1 to 16; 0 = this PNORDE has none yet
    bool isCableChannelPicked() const noexcept { return cablePicked.load(); }
    void setCableChannel(int channel);                     // you choose it; 0 = the next free one again
    int othersOnCableChannel(int channel) const;
    int getCableAnswer() const;                            // PnordeCable::Answer: what became of the port
    void setCablePort(const juce::String& name);          // "" = PNORDE's own port
    void keepCableReady();                                   // the switch is on: the port is there before anything uses it
    juce::String getCablePort() const;
    int cableLearnSlot() const;                            // the lane that learns through the port, or -1
    void removeCustomCC(int slot) noexcept;
    void moveLane(int from, int to) noexcept;                          // v0.25.0: everything that belongs to an optional lane
    // 0..100 = percentage of lane clock duration; -1 = older AUTO ramp.
    // 101..201 retain explicit seconds from v0.5.5-6.1 presets.
    int getAftertouchGlide(int step) const noexcept;
    void setAftertouchGlide(int step, int value) noexcept;
    // Visual row ordering never changes MIDI lane identity, data or automation.
    int getDisplayRowAt(int optionalPosition) const noexcept;
    void moveDisplayRow(int sourceRow, int targetRow) noexcept;
    // All lane IDs, including PROGRAM and CHORD, in a VISUAL permutation.
    // Audio scheduling/parameter IDs never use this list.
    static constexpr int visualLaneCount = laneCount + 2;
    int getVisualLaneAt(int position) const noexcept;
    bool moveVisualLaneBefore(int source, int target) noexcept;
    bool moveVisualLaneAfter(int source, int preceding) noexcept;
    // v0.25.2 The two strips, STRUM (0) and BASS (1), can be moved like lanes. Each hangs below a lane (its row, at first CHORD);
    // when both hang below the same one, bassFirst says who is on top. Only the picture changes, never the sound.
    static constexpr int stripCount = 2;
    int getStripPlace(int strip) const noexcept { return stripPlaces[static_cast<size_t>(juce::jlimit(0, 1, strip))].load(std::memory_order_relaxed); }
    bool getBassFirst() const noexcept { return bassStripFirst.load(std::memory_order_relaxed); }
    void setStripPlaces(int strum, int bass, bool bassFirst) noexcept;
    juce::String stripPlacesText() const { return juce::String(getStripPlace(0)) + "," + juce::String(getStripPlace(1)) + "," + (getBassFirst() ? "1" : "0"); }
    // Rail dragging is always enabled; retained setter accepts old save files.
    bool getExperimentalReorderEnabled() const noexcept { return true; }
    void setExperimentalReorderEnabled(bool) noexcept {}
    // Per-step tempo-relative glide for Mod Wheel, Expression, Vibrato and Pan.
    // Sustain, MIDI Channel and CC Macro keep their original separate behaviour.
    int getOptionalGlide(int row, int step) const noexcept;
    void setOptionalGlide(int row, int step, int value) noexcept;
    int getCCTransitionMs(int slot, int step) const noexcept;
    void setCCTransitionMs(int slot, int step, int ms) noexcept;
    juce::String getCustomCCLabel(int slot) const;
    // Purely visual, per-physical-lane name overrides. Empty means the existing
    // factory/default label, preserving projects saved before v0.6.8.
    juce::String getLaneName(int row) const;
    void setLaneName(int row, const juce::String& name);
    void setCustomCCLabel(int slot, const juce::String& label);
    static constexpr int maxSteps = 128;
    bool hasMidiChannelLane() const noexcept { return midiChannelLaneEnabled.load(std::memory_order_relaxed); }
    void setMidiChannelLaneEnabled(bool enabled) noexcept { midiChannelLaneEnabled.store(enabled, std::memory_order_relaxed); }
    int getDefaultMidiChannel() const noexcept { return static_cast<int>(parameters.getRawParameterValue("pn_channel")->load()); }
    void setDefaultMidiChannel(int ch) noexcept;
    int getLaneLength(int row) const noexcept;
    // v0.23.0 the BEGINNING marker: the steps before it stay in the lane, but the lane skips them. Rows 0..20, and the two
    // lanes that are kept apart: PROGRAM and CHORD (a linked STRUM goes with CHORD).
    static constexpr int programRow = laneCount, chordRow = laneCount + 1;
    int getLaneBegin(int row) const noexcept;
    void setLaneBegin(int row, int step) noexcept;           // the start marker goes along
    int lengthOf(int row) const noexcept { return row == programRow ? getProgramLaneLength() : row == chordRow ? getChordLaneLength() : getLaneLength(row); }
    int startOf(int row) const noexcept { return row == programRow ? getProgramLaneStart() : row == chordRow ? getChordLaneStart() : getLaneStartStep(row); }
    // CROP: only the steps between the two markers are left, and they are the whole lane. False = there was nothing to cut off.
    bool cropLane(int row);
    void setLaneLength(int row, int length) noexcept;
    int getLaneDivision(int row) const noexcept;
    void setLaneDivision(int row, int division) noexcept;
    // PROBABILITY (0..100, 100 means always). This is separate from the
    // musical cell value, so changing a percentage NEVER destroys a note.
    // Row 21 is the dedicated PROGRAM lane; rows 0..20 are regular lanes. v0.25.2: 22 is CHORD (chordRow), 23 is STRUM. Those two
    // are only written into a song when they are used.
    static constexpr int strumRow = laneCount + 2, probabilityRows = laneCount + 3;
    int getCellProbability(int row, int step) const noexcept;
    void setCellProbability(int row, int step, int percent) noexcept;
    // v0.25.0 EVERY Nth TIME (PnordeRounds.h): the same rows as the chance. 0 = every time around, as in every older song.
    int getCellRounds(int row, int step) const noexcept;
    void setCellRounds(int row, int step, int setting) noexcept;
    int getRoundNow(int row) const noexcept;                 // which time around the lane is now, 0 .. displayCycle - 1. -1 = it stands still
    PnordeRounds::Whole seqTogether() const noexcept;        // all steps of SEQ that can play: in which rounds is there a note at all?
    // The wishes of a cell: a chance below 100 %, not every time, not on the beat. How many cells of this lane have one, and all of them back to normal.
    int cellsWithWishes(int row) const noexcept;
    // v0.25.2 A chord may last several cells: the first and the last cell of the chord that this cell belongs to. It throws its dice only once.
    std::pair<int, int> chordRun(int step) const noexcept;
    std::pair<int, int> strumRun(int step) const noexcept;   // the same for a strum that goes on over several cells
    // One cell of CHORD or STRUM empty again, with its chance and its rounds. (An empty STRUM cell is HOLD.)
    void emptyChordCell(int step) noexcept;
    void emptyStrumCell(int step) noexcept;
    void clearWishes(int row) noexcept;
    // v0.25.0 EARLY / LATE (PnordeNudge.h): steps of SEQ only, % of the way to the neighbour. 0 = on the beat.
    int getStepNudge(int step) const noexcept;
    void setStepNudge(int step, int percent) noexcept;
    // v0.25.0 MUTE: rows 0..20, programRow, chordRow. A muted lane does nothing, and everything in it is kept.
    static constexpr int muteRows = laneCount + 2;
    bool isLaneMuted(int row) const noexcept;
    void setLaneMuted(int row, bool muted) noexcept;
    bool anyLaneMuted() const noexcept;
    int getLaneValue(int row, int step) const noexcept;      // what is WRITTEN in the lane
    void setLaneValue(int row, int step, int value) noexcept;
    int heardValue(int row, int step) const noexcept;        // v0.25.0: what the player reads there
    int getLaneCurrentStep(int row) const noexcept;
    int getLaneStartStep(int row) const noexcept;
    void setLaneStartStep(int row, int step) noexcept;
    int getLaneTiming(int row) const noexcept;
    void setLaneTiming(int row, int mode) noexcept;
    // Pair-based per-lane swing. 50=straight, 66/67 ~ triplet feel, 75=3:1.
    // The SEQ lane delays actual note onset; expression lanes delay their
    // value changes independently. PROGRAM switching timing stays untouched.
    int getLaneSwing(int row) const noexcept;
    void setLaneSwing(int row, int percent) noexcept;
    // Global transpose is clamped at the final MIDI note (0..127).
    int getGlobalOctave() const noexcept
    { return parameters.getRawParameterValue("pn_octave_v2_active")->load() >= 0.5f
        ? static_cast<int>(parameters.getRawParameterValue("pn_octave_v2")->load())
        : static_cast<int>(parameters.getRawParameterValue("pn_octave")->load()); }
    void setGlobalOctave(int octave) noexcept;
    int getGlobalClockIndex() const noexcept { return static_cast<int>(parameters.getRawParameterValue("pn_clock")->load()); }
    void setGlobalClockIndex(int index) noexcept;
    int getBendRangeIndex() const noexcept { return static_cast<int>(parameters.getRawParameterValue("pn_bend")->load()); }
    void setBendRangeIndex(int index) noexcept;

    int getThemeIndex() const noexcept
    {
        // v0.7.7 cyber slot takes priority when set (themes 12..15).
        if (auto* cyber = parameters.getRawParameterValue("pn_theme_cyber"))
        {
            const int c = static_cast<int>(cyber->load());
            if (c > 0) return juce::jlimit(12, 15, 11 + c);
        }
        const int extra = static_cast<int>(parameters.getRawParameterValue("pn_theme_extension")->load());
        return extra > 0 ? juce::jlimit(8, 11, 7 + extra)
                         : static_cast<int>(parameters.getRawParameterValue("pn_theme")->load());
    }
    int getHypnosis() const noexcept { return juce::jlimit(0, 100, static_cast<int>(parameters.getRawParameterValue("pn_hypnosis")->load())); }
    void setHypnosis(int n) noexcept;
    void setThemeIndex(int index) noexcept;
    int getKey() const noexcept { return static_cast<int>(parameters.getRawParameterValue("pn_key")->load()); }
    int getScale() const noexcept
    {
        // The catalogue parameters win when set. Numbers that older versions used
        // for the removed equal-division scales read as FREE (0.1).
        const int catalogued2 = static_cast<int>(parameters.getRawParameterValue("pn_scale_cat2")->load());
        if (catalogued2 > 0) return PnordeTunings::effective(PnordeTunings::catalogue2First - 1 + catalogued2);
        const int catalogued = static_cast<int>(parameters.getRawParameterValue("pn_scale_cat")->load());
        if (catalogued > 0) return PnordeTunings::effective(PnordeTunings::catalogueFirst - 1 + catalogued);
        if (parameters.getRawParameterValue("pn_scale_edo")->load() >= 0.5f) return PnordeTunings::freeScale;
        const int extended = static_cast<int>(parameters.getRawParameterValue("pn_scale_ex")->load());
        return extended > 0 ? PnordeScales::legacyCount - 1 + extended
                            : static_cast<int>(parameters.getRawParameterValue("pn_scale")->load());
    }
    void setKey(int value) noexcept;
    void setScale(int value) noexcept;
    int quantizePitchTenths(int tenths, int octave) const noexcept;
    // DISPLAY: relative interval after SCALE snapping; ignores KEY.
    double getDisplayedPitchOffsetSemitones(int storedTenths) const noexcept;
    // PLAYBACK: displayed relative interval + KEY transposition.
    double getEffectivePitchOffsetSemitones(int storedTenths) const noexcept;
    void deletePage(int row, int page) noexcept;
    // v0.25.0: everything that belongs to ONE cell (value, chance, rounds, early/late, glide, depth, its own roll). Whoever moves cells uses these two, so nothing is left behind.
    void copyCell(int row, int from, int to) noexcept;
    void clearCell(int row, int step) noexcept;
    void appendPage(int row) noexcept;

    double getHostPpq() const noexcept { return hostPpq.load(std::memory_order_relaxed); }
    double getHostClockUpdateMs() const noexcept { return hostClockUpdateMs.load(std::memory_order_relaxed); }

    // v0.12.0 HEAR: play a few notes now (chord previews of the windows), also while the
    // host is stopped. Nothing is stored in the project. Called from the editor's thread;
    // the audio thread picks the request up at its next block. count 0 = silence.
    void hearNotes(const int* notes, int count, int velocity = 84, double seconds = 1.1) noexcept;
    // v0.13.0 PREVIEW: a whole progression with its strum, also while the DAW stands still
    // (PnordeHearLoop.h). While it plays, PNORDE's own notes are silent.
    // v0.23.0 LEARN (PnordeLearn.h): only the CC number of this MACRO slot goes out, once up and down, also while the DAW stands still.
    // Then it ends by itself. Called again: it starts again. stopLearn() ends it earlier.
    // A lane on PNORDE MIDI CABLE learns through its port: only there everything else is silent, the music goes on.
    void sendLearn(int slot);
    void stopLearn();
    // Which slot is learning? -1 = none. The window asks for it, also when it was closed in between.
    int learnSlot() const { if (const int hot = cableLearnSlot(); hot >= 0) return hot; const int next = learnWanted.load(std::memory_order_acquire); return next >= 0 ? next : next == PnordeLearn::stopIt ? -1 : learningNow.load(std::memory_order_relaxed); }
    bool isLearning() const { return learnSlot() >= 0; }
    PnordeHearLoop::Player& preview() noexcept { return hearLoop; }
    double previewBpm() const noexcept;                       // the tempo it plays at
    bool isHostPlaying() const noexcept
    {
        return hostPlaying.load(std::memory_order_relaxed);
    }

    int getEditorWidth() const noexcept
    {
        return editorWidth.load(std::memory_order_relaxed);
    }

    int getEditorHeight() const noexcept
    {
        return editorHeight.load(std::memory_order_relaxed);
    }

    // View width is a per-PNorde-instance setting in the host project/preset.
    // Zero means the new instance has not yet applied computer preferences.
    int getVisibleColumns() const noexcept { return visibleColumns.load(std::memory_order_relaxed); }
    void setVisibleColumns(int columns) noexcept
    { visibleColumns.store(PnordeLimits::columns.keep(columns), std::memory_order_relaxed); }
    bool hasRestoredProjectState() const noexcept
    { return restoredProjectState.load(std::memory_order_relaxed); }
    // Is this the first window of a brand new PNORDE? Only then it gets the preferences of this computer, never a second time.
    bool opensForTheFirstTime() noexcept { return !windowSeen.exchange(true) && !hasRestoredProjectState(); }

    void setEditorSize(int width, int height) noexcept
    {
        editorWidth.store(
            PnordeLimits::windowWidth.keep(width),
            std::memory_order_relaxed);

        editorHeight.store(
            PnordeLimits::windowHeight.keep(height),
            std::memory_order_relaxed);
    }

    juce::AudioProcessorValueTreeState parameters;

private:
    void timerCallback() override;
    // Both external file loads and trusted Quick Program switches run through
    // the SAME complete state validation. Only decoding differs.
    bool loadValidatedTree(juce::ValueTree prepared, bool onlyLook = false);   // onlyLook = check everything, change nothing
    std::unique_ptr<juce::XmlElement> captureCurrentProgram(juce::MemoryBlock& destData);
    juce::CriticalSection programMutex;
    // v0.13.1: a song that could not be read, and what the window has to say about such things.
    PnordeSongRescue unreadSong;
    std::atomic<int> loadedByHost { 0 };                   // v0.19.0: songsLoaded()
    juce::File rescuedFile;                               // under programMutex. Where the last one went; none = it could not be written
    std::atomic<unsigned> news { 0 };                     // one bit for every News
    unsigned programsTold = 0;                            // under programMutex: one bit for every program the window heard of
    void tell(News what, int program = 0) noexcept { news.fetch_or(1u << (static_cast<int>(what) + program), std::memory_order_release); }
    void putAside(const juce::MemoryBlock& unread, News why);
    void songArrived();
    bool programIsReadable(const juce::MemoryBlock& program);
    static juce::String musicOf(const juce::MemoryBlock& program);
    std::array<juce::MemoryBlock, programCount> savedPrograms;
    // v0.11.0: each scene and its saved text (message thread, under programMutex).
    std::array<std::pair<juce::MemoryBlock, juce::String>, programCount> savedProgramText;
    juce::MemoryBlock factoryProgram; // captured once at construction for Reset
    // Per-program trigger patterns; visibility and AUTO/MANUAL status are global.
    // New instances start with the lane hidden and automatic changes disarmed.
    // Do not add a host parameter: preserve every existing automation ID.
    std::atomic<bool> programLaneEnabled {false};
    std::atomic<bool> chordLaneShown {false};
    std::atomic<bool> programLaneAutoArmed {false};
    std::array<std::atomic<int>, maxSteps> programLaneCells {};
    std::atomic<int> programLaneLength {16}, programLaneDivision {2};
    std::atomic<int> programLaneTiming {0}, programLaneStart {0};
    std::atomic<int> programLaneCurrent {-1};
    std::atomic<float> programLaneProgress {0.0f};
    PnordeDeveloperStats::Counters developerStats;
    PnordeMidiBlackBox::Recorder midiBlackBox;
    // Message thread posts; audio thread consumes and writes a single trace marker.
    std::atomic<unsigned> midiTraceProgramMarker {0};
    // Approximate, diagnostic-only timestamp of the most recently queued
    // PROGRAM request. Never used to decide which musical program to select.
    std::atomic<std::uint64_t> programRequestTimestampUs {0};
    std::uint64_t switchQueueDelayUs = 0; // message-thread-only
    int switchSource = 2; // message-thread-only: 1=lane, 2=manual/host
    std::atomic<std::uint64_t> pendingSequencedProgram {0};
    std::atomic<std::uint32_t> manualProgramEpoch {1};
    int observedHostProgram = 0; // message-thread-only last requested host value
    // Audio-thread-only counter, advances with the retained beat clock.
    double programLaneOrigin = 0.0;
    double programLaneBeat = 0.0;
    std::atomic<bool> programLaneRestartRequested {false};
    double lastProgramLaneBoundary = -1.0;
    // The visual settings are global; bank loads must never change them.
    // Optional timing outputs are used ONLY by the developer report.
    // Ordinary callers retain their original two-argument interface.
    bool restoreProgramSnapshot(const juce::MemoryBlock& snapshot, int destination,
                                std::uint64_t* preparationUs = nullptr,
                                std::uint64_t* validatedLoadUs = nullptr, bool onlyLook = false);

    std::atomic<int> activeProgram {0};
    int snapshotTargetProgram = -1;
    bool applyingProgramSnapshot = false; // message/host state thread, protected by mutex
    static juce::AudioProcessorValueTreeState::ParameterLayout
        createParameterLayout();

    double currentSampleRate = 44100.0;
    std::atomic<double> developerSampleRate {44100.0};
    std::atomic<int> developerBlockSize {0};

    // All cells default to 100%. Atomic integers permit the GUI to change a
    // percentage while the audio callback reads it without taking a lock.
    std::array<std::array<std::atomic<int>, maxSteps>, probabilityRows> cellProbabilities {};
    std::array<std::array<std::atomic<int>, maxSteps>, probabilityRows> cellRounds {};       // v0.25.0
    std::array<std::atomic<int>, probabilityRows> roundsNow {};
    std::array<std::atomic<int>, maxSteps> stepNudges {};
    std::atomic<int> nudgedSteps { 0 };            // how many are not 0. None: SEQ plays by exactly the same rules as before
    // AUDIO THREAD ONLY: memoise one chance decision per independent lane
    // clock tick. HeldStep points to the last successfully accepted cell.
    std::array<std::int64_t, laneCount> probabilityLastTick {};
    std::array<int, laneCount> probabilityHeldStep {};
    std::array<std::atomic<bool>, 256> pattern;
    // No locks or dynamic allocation in the real-time audio callback.
    std::atomic<int> chordLaneLength {16}, chordLaneDivision {2};
    std::atomic<int> chordLaneTiming {0}, chordLaneStart {0};
    std::atomic<int> chordLaneCurrent {-1};
    std::atomic<int> chordDirection {0}, strumDirection {0}, chordReverse {withReverse}, strumBackwards {strumsAsWritten};   // v0.14.0
    std::atomic<float> chordLaneProgress {0.0f};
    // Independent retained clock. No allocation or locking in processBlock.
    double chordLaneOrigin = 0.0;
    std::array<std::array<std::atomic<int>, maxChordNotes>, maxSteps> chordNotes {};
    std::array<std::atomic<int>, maxSteps> chordCounts {};
    // Editable per-cell transformations. No MIDI-thread allocations/locks.
    std::atomic<bool> chordPriority {true};
    // STRUM (v0.9.0) - saved with each Quick Program.
    std::atomic<bool> strumShown {false}, strumLinked {true};
    std::atomic<int> strumLength {16}, strumDivision {2}, strumTiming {0}, strumStart {0};
    std::atomic<int> strumFeel {100};
    std::atomic<int> strumLock {0}, strumSwing {0};
    std::atomic<int> chordPlayMode {0}, chordChannelSetting {0}, chordVelocitySetting {96}, chordVolumeSetting {100};
    // OWN CLOCK chords, audio thread only.
    PnordeStrum::Performer bandPerformer;
    int bandChannel = 1;
    std::int64_t bandLastTick = std::numeric_limits<std::int64_t>::min();
    std::int64_t bandStrumTick = -1;
    std::atomic<bool> keysThru {false}, chordInputMonitor {true};
    std::atomic<bool> resetOnStop {true};          // v0.15.0
    // v0.25.1 (PnordeTransport.h). The first two: the switches (saved), and "it plays by itself now" (never saved).
    std::atomic<int> playback {0}, stateLoads {0};
    std::atomic<bool> playsItself {false}, waitsForHeldKey {false}, dawPlays {false}, movingKeyForgotten {false};
    juce::Optional<juce::AudioPlayHead::PositionInfo> transportNow() const noexcept;
    PnordeTransport::Keys heldKeys;                // audio thread only, like the rest here
    double ownBeat = 0.0;                          // its own clock
    PnordeBeatFinder beatFinder; double foundBeat = 0.0; bool beatIsFound = false;      // v1.0 beta: only when the DAW does not tell the beat (LV2)
    int lastSource = PnordeTransport::nobody, loadsSeen = 0;
    bool playWasOn = true, dawPlayedBefore = false;
    // v0.17.0 BASS. The first group is what gets saved, the second belongs to the audio thread.
    std::atomic<bool> bassOn { false };
    std::array<std::atomic<int>, maxSteps> bassCells {};
    std::atomic<int> bassLength { 16 }, bassDivision { 1 }, bassTiming { 0 }, bassSwing { 50 }, bassChannel { 0 }, bassLowest { 28 }, bassPart { 0 };
    juce::String bassMemory;                       // guarded by memoryLock
    std::atomic<double> bassBeat { -1.0 };
    PnordeBass::Lane bassLane;
    PnordeBass::Player bassPlayer;
    int bassNote = -1, bassNoteChannel = 1;        // what the synth has heard of it (nothing while it is muted)
    std::atomic<bool> keysFollowStrum {false}, strumSlides {false};
    std::atomic<int> strumHumanise {0};
    std::atomic<int> strumNoteLength {PnordeStrum::lengthNatural};   // v0.13.1; loading an older song sets 0
    std::atomic<int> strumGroove {0}, strumGrooveDepth {70}, voiceBalance {0};   // v0.9.5: old songs = grid, flat
    std::array<std::atomic<int>, PnordeFeel::fieldCount> humanFeel { -1, -1, -1, -1, -1, -1 };   // v0.9.7: AUTO
    std::atomic<int> strumMeter { 0 };   // v0.9.8
    std::atomic<int> renderBars { 4 }, renderBeats { 0 };          // v0.9.9 DRAG SEQUENCE length
    std::atomic<int> hostNumerator { 4 }, hostDenominator { 4 };   // v0.9.9: the host's time signature
    std::atomic<bool> songStrumsLeftOut { false };   // v0.14.1: some THIS SONG strums of the opened song have no place here
    bool renderTwin = false;   // v0.9.9: this is a DRAG SEQUENCE copy (no timer, no shared pattern banks)
    void becomeRenderTwin();
    std::array<std::atomic<int>, 6> stringSetup {};
    juce::String compositionMemory, rhythmMemory;
    mutable juce::SpinLock memoryLock;
    std::atomic<int> keysHeldPublished {0};
    std::atomic<int> keysMoving {0}, movingKey {PnordeKeysMove::never};     // v0.25.0: PnordeKeysMove::Settings::packed()
    std::atomic<bool> movingWaits {false};
    PnordeKeysMove::State moving;              // audio thread only, like everything down here
    std::array<std::uint16_t, 128> passedOn {};// your keys that went straight to the synth: one bit for every MIDI channel
    std::array<int, 2> chordRoundsBefore {};   // the same for CHORD and a FREE STRUM (v0.25.2)
    std::array<int, laneCount> roundsBefore {};// EVERY Nth TIME: so many rounds were over when a new key made the lane begin again
    double mutationWaitsFor = -1.0e300;        // a new key has turned the clock back a little: until here MUTATE has done its work
    // KEYS THRU, audio thread only.
    struct KeyEvent { int sample; bool on; int note; int velocity; };
    std::array<KeyEvent, 512> keyEvents {};
    int keyEventCount = 0;
    std::array<int, 128> keysHeld {};          // velocity of each held key, 0 = up
    std::array<bool, 128> keysPlainSounding {};// keys PNORDE passed straight through
    PnordeStrum::Performer keysPerformer;
    int keysChannel = 1;
    double keysPendingBegin = -1.0;            // gather a chord's keys (~20 ms) before strumming
    std::int64_t keysStrumTick = -1;
    double keysBurstEnd = -1.0;                // end of a NOTE REPEAT burst on held keys
    double keysBurstOrigin = 0.0, keysBurstGrid = 0.25;
    float keysBurstGate = 0.5f;
    int keysBurstPattern = 0;
    struct SeqTrigger { double at, span; int repeat; float gate; float level = 1.0f; };     // repeat -1: one hit of a RATCHET (v0.22.0)
    float keysBurstLevel = 1.0f;
    std::array<SeqTrigger, 64> seqTriggers {};
    int seqTriggerCount = 0;
    bool previousKeysThru = false;
    juce::MidiBuffer thruScratch, ownMidi;          // ownMidi (v0.24.1): what PNORDE itself wants to send in this block
    // v0.25.0: a block of the DAW can be played in pieces (see processBlock). pieceStart: how many samples of it are over already.
    void playPiece(int numSamples, juce::MidiBuffer& midiMessages);
    int samplesToNextChange(int left, const juce::MidiBuffer& midi, int done) const noexcept;
    int pieceStart = 0;
    double wholeStartMs = 0.0;
    juce::MidiBuffer wholeMidi, pieceMidi;
    std::array<std::atomic<int>, maxSteps> strumSteps {};
    std::atomic<int> strumActiveSteps {0};
    std::atomic<int> strumCurrent {-1};
    std::atomic<float> strumProgress {0.0f};
    void recountStrumSteps() noexcept;
    // Audio thread only.
    PnordeStrum::Performer strumPerformer;
    int strumPerformerChannel = 1;
    std::int64_t strumStepTick = -1;
    double strumMoved = 0.0;                       // v0.25.0 EARLY / LATE: the chord that sounds came so many beats late (or early), and its STRUM steps go along
    // NOTE REPEAT for single notes (audio thread only).
    int repeatHitsLeft = 0;
    double repeatNextPpq = 0.0, repeatSpacing = 0.0, repeatLength = 0.0;
    int repeatVelocity = 100;
    // v0.22.0 RATCHET (audio thread only): the melody and the chords of SEQ, and the chords with their own clock.
    PnordeRatchet::Roller roller, bandRoller;
    double lastSeqBoundary = -1.0e300;                        // v0.22.0: where SEQ's last step was on the beat (a nudged step was played beside it)
    double clipEndPpq = 1.0e300;                              // v0.25.0: only the copy that makes a clip knows its end: a step that belongs to the next round is not played early at the end of it
    std::int64_t rollTick = 0;                                // the step of SEQ that waits for the next hit
    double rollBoundary = 0.0, rollRings = 0.0;               // when it began; when its note would end without a roll
    float rollGate = 0.5f;
    struct RollChord
    {
        std::array<int, PnordeChordMemory::maxNotes> notes {};
        std::array<double, PnordeChordMemory::maxNotes> cents {};
        int count = 0, channel = 1, velocity = 100, pattern = 0;
        bool on = false, flows = false;                       // flows: its strum has more than one stroke
    };
    bool bandHitPlays = false;                                // the chords are playing a hit, not their strum
    double rollPitch = 60.0; int rollShift = 0;               // v0.23.0: the note without its climbing, and how far it is from it now
    bool rollSingle = false;                                  // the roll repeats one note (otherwise rollChord, or only held keys)
    std::array<int, laneCount> rollAsked {};                  // the cells that step of SEQ asked for, while it waits
    RollChord rollChord, bandChord;
    std::array<std::atomic<int>, maxSteps> chordSemitones {};
    std::array<std::atomic<int>, maxSteps> chordOctaves {};
    std::array<std::atomic<int>, maxSteps> chordOptions {}; // bit 0=octave, bit 1=key/scale
    std::array<std::atomic<int>, maxSteps> chordRecordedKeys {};
    // v0.25.1: the scale each chord comes from (PnordeChordFollow.h), once for its own setting and once for the switch of the lane
    std::array<std::atomic<int>, maxSteps> chordFrom {}, chordMatchFrom {};
    std::array<std::atomic<bool>, maxSteps> chordExceptions {};
    std::atomic<bool> chordMatch {false};
    int guessChordScale(int scale) const noexcept;
    void copyChordFollow(int source, int destination) noexcept;
    bool sameChordIn(int a, int b) const noexcept;           // v0.25.2: the same notes, moved the same way?
    bool chordGoesOn(int from, int to) const noexcept;       // ... and the same wishes: then both cells are one long chord
    bool strumGoesOn(int from, int to) const noexcept;
    std::array<std::atomic<int>, maxSteps> chordBuilderRecipes {};
    std::array<std::atomic<std::uint64_t>, maxSteps> chordSlides {};   // v0.12.0
    // Live input recorder: -1 = stopped; the audio thread ONLY writes captured
    // note velocities and never modifies committed chord memories.
    std::atomic<int> chordRecordingStep {-1};
    std::array<std::atomic<int>, 128> capturedChordVelocities {};
    std::atomic<int> capturedChordCount {0};
    int activeChordCount = 0; // audio-thread only
    int activeChordChannel = 1;
    std::array<int, maxChordNotes> activeChordNotes {};
    double chordOffPpq = 0.0;


    std::atomic<int> sequenceLength { 16 };
    std::atomic<int> clockDivisionIndex { 2 };
    std::atomic<int> currentStep { -1 };

    std::atomic<bool> hostPlaying { false };
    // HEAR: the request (written by the editor) and what is sounding (audio thread only).
    std::array<std::atomic<int>, 12> hearNote {};
    std::atomic<int> hearCount { 0 }, hearVelocity { 84 }, hearMs { 1100 };
    std::atomic<std::uint32_t> hearRequest { 0 };
    std::uint32_t heardRequest = 0;
    std::array<int, 12> hearing {};
    int hearingCount = 0;
    std::int64_t hearingLeft = 0;
    // v0.13.0 PREVIEW. The rest is only used on the audio thread.
    PnordeHearLoop::Player hearLoop;
    bool previousOwnMuted = false;                            // KEYS THRU or a preview kept PNORDE's own notes silent
    double hearClock = 0.0, nextHearExpress = 0.0;            // EXPRESS keeps moving while the DAW stands still
    bool hearPressureSent = false;
    int alsoRestLeft = 0;                                     // samples until the controller of EXPRESS goes back to rest
    std::atomic<double> hostPpq { 0.0 }, hostBpm { 120.0 };
    std::atomic<double> hostClockUpdateMs { 0.0 };

    std::atomic<int> visibleColumns { 0 };
    std::atomic<bool> restoredProjectState { false }, windowSeen { false };
    std::atomic<int> editorWidth { 1720 };
    std::atomic<int> editorHeight { 1080 };

    std::atomic<int> key { 0 }, scale { 0 }, themeIndex { 0 };
    // GUI writes only small atomic offsets; the audio callback just READS them.
    // Value 0 = unchanged pattern; values 1..length-1 = rotate right.
    std::array<std::atomic<int>, laneCount> laneRotations {};
    std::atomic<int> programLaneRotation { 0 };
    std::array<std::atomic<int>, laneCount> laneLengths;
    std::array<std::atomic<int>, laneCount> laneDivisions;
    std::array<std::atomic<int>, laneCount> laneTimings;
    std::array<std::atomic<float>*,laneCount> hostedDivisions {};
    std::array<std::atomic<float>*,laneCount> hostedTimings {};
    std::array<std::atomic<float>*,laneCount> hostedDirections {};
    // Each lane gets a NEW automation flag for RANDOM. We keep the original
    // 0..2 direction parameter unchanged so older Ableton automation survives.
    std::array<std::atomic<float>*,laneCount> hostedRandomDirections {};
    std::array<std::atomic<float>*,laneCount> hostedSwings {};
    std::array<std::atomic<float>*, static_cast<size_t>(muteRows)> hostedMutes {};      // v0.25.0
    std::atomic<int> globalClock { 2 }, bendRangeIndex { 2 };
    std::atomic<int> defaultMidiChannel { 1 };
    std::atomic<bool> midiChannelLaneEnabled { false };
    std::array<std::atomic<bool>, dedicatedCount> dedicatedEnabled {};
    std::array<std::atomic<int>, maxSteps> vibratoDepthValues {};
    std::atomic<int> darknessPercent { 0 };
    std::atomic<bool> animationsEnabled { true }, scrollFadesEnabled { true }, tooltipsEnabled { true };
    std::atomic<bool> panicRequested { false }, chordsGoOn { false };
    std::atomic<bool> experimentalLights { true };
    std::atomic<bool> psychedelicEnabled { false };
    std::atomic<int> psychedelicIntensity { 20 };
    std::atomic<int> vibesMode { 4 };
    juce::String hppdConfig;
    mutable juce::SpinLock hppdConfigLock;
    std::atomic<bool> visualGlowEnabled { true };
    std::atomic<bool> lowPitchAnchor { true };

    std::atomic<int> lastPitchWheel { 8192 }, pitchWheelSends { 0 }, lastTuningOffsetCents { 0 };
    std::array<std::atomic<int>, optionalCount> displayOrder {};
    std::array<std::atomic<int>, visualLaneCount> allVisualOrder {};
    std::array<std::atomic<int>, stripCount> stripPlaces { laneCount + 1, laneCount + 1 };
    std::atomic<bool> bassStripFirst { false };
    void letStripsStay(int movingLane) noexcept;
    std::array<std::atomic<int>, maxSteps> aftertouchGlide {};
    std::array<std::array<std::atomic<int>, maxSteps>, optionalCount> optionalGlides {};
    std::atomic<int> customCCCount { 0 };
    std::array<std::atomic<int>, optionalCount> laneTypes {};
    // v0.25.0 MUTATE. `mutations`: the second sheet, what is played instead of what is written. Never saved into the lanes.
    std::atomic<int> mutateLane { -1 }, mutateTargets { PnordeMutate::usualTargets }, mutateSeed { 1 };
    std::atomic<float>* mutateLock = nullptr;
    std::array<std::array<std::atomic<PnordeMutate::Cell>, maxSteps>, PnordeMutate::targetCount> mutations {};
    std::atomic<bool> mutated { false }, mutateAgain { false };          // is anything on the sheet?  /  work out the present state afresh
    std::atomic<bool> mutating { false };                                // the audio thread is writing on the sheet right now: endMutation() waits for it
    std::atomic<unsigned> mutateVersion { 0 };
    std::int64_t mutateTick = std::numeric_limits<std::int64_t>::min();  // audio thread: the cell that has begun
    PnordeMutate::Heights mutateHeights; int mutateScale = -1;           // audio thread: the notes of the scale, worked out once
    int addMutateLane() noexcept;
    int freeMutateRow() const noexcept;
    void removeMutateLane() noexcept;
    void endMutation() noexcept;                                         // no lane, nothing on the sheet (window thread)
    void playAsWritten(int target) noexcept;                             // the whole lane
    void forgetTarget(int target) noexcept;                              // a lane goes away. The others keep the version that is heard
    void advanceMutation(double start, double perSample) noexcept;       // audio thread, from here on
    void mutationFromTheTop(bool stopped) noexcept;
    bool mutationIsOver = false;                                         // the DAW has stopped; what is on the sheet is only there to be looked at, or locked
    int mutateCellAt(std::int64_t tick) const noexcept;
    void mutateStep(std::int64_t tick, int amount) noexcept;
    void mutateOne(int target, int amount, std::int64_t tick) noexcept;
    void saveMutate(juce::ValueTree& state) const;
    void loadMutate(const juce::ValueTree& state);
    int chordHeardNow = -1, chordHeardBefore = -1;                       // audio thread: which CHORD cell sounds, and which one before it
    std::int64_t chordHeardTick = std::numeric_limits<std::int64_t>::min();
    std::atomic<int> ratchetSetting { 0 };
    std::array<std::atomic<std::int64_t>, maxSteps> ratchetCells {};     // v0.23.0: PnordeRatchet::packOwn, 0 = everything like the lane
    std::array<std::atomic<int>, maxCustomCC> macroTypes {};
    std::array<std::atomic<int>, maxCustomCC> macroChannels {};
    std::array<std::atomic<int>, optionalCount> customCCNumbers {};
    // PNORDE MIDI CABLE. cableLine is what the audio thread uses; once it is there it stays until this PNORDE goes.
    std::array<std::atomic<bool>, optionalCount> onCable {};
    std::shared_ptr<PnordeCable::Hub> cableHub;
    std::atomic<PnordeCable::Line*> cableLine { nullptr };
    std::atomic<int> cableChannel { 0 }, cableLearns { -1 };     // the channel in the song; the slot that learns
    std::atomic<bool> cablePicked { false }, cableFromHost { false };
    std::atomic<int> cablePasses { 0 };
    int cablePassesNow = 0;                                  // audio thread: where things go right now
    int cableSwapNow = 0;                                    // audio thread: the channel that changes places with the usual one (playPiece), 0 = none
    bool cableChanges = false;                               // audio thread: the old way is being made quiet
    juce::String cablePortName;                                   // cableLock
    mutable juce::CriticalSection cableLock;
    void joinCable();
    PnordeLearn::Wiggle learn;                               // audio thread only
    std::atomic<int> learnWanted { -1 };
    std::atomic<int> learningNow { -1 };                     // the slot
    PnordeLearn::Gate learnGate, thruGate;                   // audio thread only: what PNORDE plays, and what it only passes on
    mutable juce::SpinLock customCCLabelsLock;
    std::array<juce::String, optionalCount> customCCLabels;
    std::array<juce::String, laneCount> customLaneNames {};
    std::array<std::array<std::atomic<int>, maxSteps>, optionalCount> ccTransitionMs {};
    std::array<std::atomic<bool>, maxSteps> pitchCellsEnabled {};
    std::array<std::array<std::atomic<int>, maxSteps>, laneCount> laneValues;
    std::array<std::atomic<int>, laneCount> laneCurrentSteps;
    std::array<std::atomic<int>, laneCount> laneStartSteps {};
    std::array<std::atomic<int>, laneCount + 2> laneBegins {};           // v0.23.0

    // Audio-thread-only state; never touched by the editor.
    bool previousPlayEnabled = true;
    int previousResetCounter = 0;
    // Audio-thread-owned clock; frozen during either kind of pause/stop.
    // Each lane has its own phase origin. All published atomics are UI read-only.
    double retainedBeatPpq = 0.0;
    PnordeGlobalReverse::Phase globalReversePhase; // audio-thread only, no allocations
    PnordeGlobalReverse::Phase chordReversePhase;  // v0.14.0: the same for CHORD (row 0) and a FREE STRUM (row 1)
    std::array<double, laneCount> lanePhaseOrigins {};
    std::array<std::atomic<double>, laneCount> publishedLanePhaseOrigins {};
    std::array<int, laneCount> previousLaneResetCounters {};
    std::array<std::atomic<float>*, laneCount> laneResetParameters {};
    // Older transportPhaseOffset replaced by the retained local PPQ clock.
    bool mpeZoneConfigured = false;
    int previousMicroMode = -1;
    // v0.9.4: polyphonic output router (chords, strums, keys) + EXPRESS clock.
    PnordeTuningOutput::Router router;
    PnordeSharedKeys sharedKeys;                    // v0.24.1: two players on one key do not cut each other off
    bool lineSounds = false;                        // the note of SEQ + PITCH really went out (it does not while a preview plays)
    double nextExpressPpq = 0.0;
    bool noteIsActive = false;
    int activeNote = 60;
    int activeChannel = 1;
    int activeBend = 8192;
    int lastSlide = -1;
    double noteOffPpq = 0.0;
    double previousBlockEndPpq = 0.0;
    bool previousBlockWasPlaying = false;
    // Audio-thread-owned beat accumulator for opt-in tempo override.
    bool previousManualMode = false;
    double manualBlockEndPpq = 0.0;
    double previousHostBlockEndPpq = 0.0;
    double glideStartPpq = 0.0, glideEndPpq = 0.0;
    double glideFromSemis = 60.0, glideToSemis = 60.0;
    double lastPitchSemis = 60.0;
    // Audio-thread-only fallback; persists across CHORD triggers but resets on
    // transport stop/seek/SEQ reset. No MIDI note is invented at the first OFF.
    bool hasEffectivePitchMemory = false;
    double lastPressure = 0.0;
    double pressureFrom = 0.0, pressureTo = 0.0;
    double pressureStartPpq = 0.0, pressureEndPpq = 0.0;
    double nextModulationPpq = 0.0;
    int lastPressureSent = -1;
    int lastAftertouchStep = -1;
    std::array<int, optionalCount> lastCCSent {};
    std::array<int, optionalCount> lastCCStep {};
    std::array<double, optionalCount> ccFrom {}, ccTo {}, ccStartPpq {}, ccEndPpq {};
    std::array<int, optionalCount> lastCCNumber {};
    // The last BEAT at which each custom Macro sent a CC event. Without this,
    // up to 14 animated Macro lanes can collectively emit thousands of MIDI
    // events per second. This is owned by the audio thread (not shared).
    std::array<double, optionalCount> lastCCEmitPpq {};
    std::array<int, optionalCount> lastOptionalType {};
    std::array<bool, optionalCount> laneMovedIt {};                    // v0.25.0 MUTE: this lane has moved its controller, so it must put it back
    bool seqWasMuted = false, lineWasMuted = false, chordsWereMuted = false;
    std::array<int, optionalCount * 2> dedicatedSent {};
    std::array<int, optionalCount * 2> dedicatedSentChannel {};
    std::array<int, optionalCount * 2> dedicatedTargetStep {}, dedicatedController {};
    std::array<double, optionalCount * 2> dedicatedFrom {}, dedicatedTo {}, dedicatedStartPpq {}, dedicatedEndPpq {};
    bool hadPreviousPitch = false;
    bool legatoVoice = false;

    class ExternalMidiWorker;
    std::unique_ptr<ExternalMidiWorker> externalMidiWorker;
    juce::String selectedMidiOutputId; // message thread only

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(
        PolyrhythmMIDIProcessor
    )
};