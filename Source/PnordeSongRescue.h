// ============================================================================
// PnordeSongRescue.h - v0.13.1: a song PNORDE cannot read is never lost
// ============================================================================
// WHAT IT DOES
//   When you open a song, your DAW hands PNORDE what it saved there. Sometimes PNORDE cannot read
//   it: the file is damaged, or a newer PNORDE wrote it. Until v0.13.0 PNORDE then showed a new
//   pattern and said nothing, and the next time you saved the song your own patterns were gone.
//   Now the unread data is kept here, exactly as it came:
//     - when the song is saved, it goes back into the song, so nothing changes in the file
//     - PNORDE is silent meanwhile, because the new pattern is not your music
//     - PNORDE's window says what happened and what you can do
//   It ends when you choose START NEW (the data goes into a file first), or when your DAW sends a
//   song that can be read.
// WHO USES IT
//   PolyrhythmMIDIProcessor: setStateInformation() keeps, getStateInformation() gives back,
//   processBlock() is silent. The window: PolyrhythmMIDIEditor::showSongWarning().
// HOW TO CHANGE IT
//   the words of the message    showSongWarning() in PluginEditor.cpp
//   another folder for copies   folder()
// BE CAREFUL
//   Never repair or change the data here. A later PNORDE may be able to read it as it is.
//   Never forget it before a copy is really on the disk: putIntoFile() reads its own file again.
// Words and the big picture: docs/SOURCE_GUIDE.md
// ============================================================================

#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include "PnordePresetFormat.h"
#include "PnordeProjectVersion.h"

class PnordeSongRescue
{
public:
    // Is there a song that could not be read? Asked by the sound, the window and the DAW.
    bool holding() const noexcept { return held.load(std::memory_order_acquire); }

    // Take care of this data from now on.
    void keep(const juce::MemoryBlock& data)
    {
        const juce::ScopedLock sl(lock);
        song = data;
        held.store(!data.isEmpty(), std::memory_order_release);
    }
    // The very same data, byte by byte. false = there is nothing.
    bool giveBack(juce::MemoryBlock& to) const
    {
        const juce::ScopedLock sl(lock);
        if (!holding()) return false;
        to = song;
        return true;
    }
    void forget()
    {
        const juce::ScopedLock sl(lock);
        held.store(false, std::memory_order_release);
        song.reset();
    }

    // The PNORDE that saved this data, for example "0.13.1". Empty = the data does not say it.
    // It only looks at the letters, so damaged data does no harm.
    static juce::String savedBy(const juce::MemoryBlock& data)
    {
        const char* name = "PnordeSavedPluginVersion=\"";
        const auto* begin = static_cast<const char*>(data.getData());
        const auto* end = begin + data.getSize();
        const auto length = std::strlen(name);
        const auto* at = std::search(begin, end, name, name + length);
        juce::String text;
        if (at != end)
            for (at += length; at != end && text.length() < 12 && ((*at >= '0' && *at <= '9') || *at == '.'); ++at)
                text += juce::String::charToString(static_cast<juce::juce_wchar>(*at));
        return text;
    }
    // Is that a later version than this one? Then the data may be fine, and only this PNORDE is too old.
    static bool isNewer(const juce::String& version) { return inOrder(version) > inOrder(PnordeProjectVersion::displayVersion); }

    // Puts data into a file of its own. It is a .pnorde file: LOAD PRESET opens it as soon as a PNORDE
    // can read it. true = the file is there and complete, `where` says which one.
    static bool putIntoFile(const juce::MemoryBlock& data, juce::File& where)
    {
        juce::MemoryBlock file;
        if (data.isEmpty()) return false;
        if (!PnordePresetFormat::encode(data, file)) file = data;      // too small or too big for a preset: just as it is
        const auto home = folder();
        if (home.createDirectory().failed()) return false;
        for (const auto& old : home.findChildFiles(juce::File::findFiles, false, "*.pnorde"))
            if (contains(old, file)) { where = old; return true; }     // the same song again: one file is enough
        const auto fresh = home.getNonexistentChildFile("Song " + juce::Time::getCurrentTime().formatted("%Y-%m-%d %H.%M.%S"), ".pnorde");
        if (!fresh.replaceWithData(file.getData(), file.getSize()) || !contains(fresh, file)) return false;
        where = fresh;
        return true;
    }
    // Where these files go: next to the folder of your presets.
    static juce::File folder()
    {
        if (folderForTests != juce::File()) return folderForTests;
        // The test with the finished plug-in (tools/host_lifecycle.cpp) names another place, so it stays out of your documents.
        const auto other = juce::SystemStats::getEnvironmentVariable("PNORDE_RESCUED_SONGS", {});
        if (juce::File::isAbsolutePath(other)) return juce::File(other);
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Altered Wave Studios").getChildFile("PNORDE").getChildFile("Rescued songs");
    }
    inline static juce::File folderForTests;                           // empty in the plug-in

private:
    // "0.13.1" as one number, so that a later version is always the bigger one.
    static int inOrder(const juce::String& version)
    {
        const auto parts = juce::StringArray::fromTokens(version, ".", "");
        int number = 0;
        for (int i = 0; i < 3; ++i) number = number * 1000 + juce::jlimit(0, 999, parts[i].getIntValue());
        return number;
    }
    static bool contains(const juce::File& file, const juce::MemoryBlock& data)
    {
        juce::MemoryBlock back;
        return file.getSize() == static_cast<juce::int64>(data.getSize()) && file.loadFileAsData(back) && back == data;
    }

    juce::CriticalSection lock;                                        // the DAW may save from another thread than the window
    juce::MemoryBlock song;
    std::atomic<bool> held { false };
};
