# ===========================================================================
# PNORDE build instructions for CMake (beginner explanation)
# ===========================================================================
# CMake is a tool which TELLS the C++ compiler what to build and where to
# find each source file. It is not the compiler itself: on Windows, Visual
# Studio supplies the actual C++ compiler and linker.
#
# We ask for C++17, locate the JUCE music-plugin framework, and tell JUCE to
# build PNORDE as VST3, as LV2 and as a program of its own (standalone).
#
# Don't rearrange the existing plugin IDs or host parameter IDs casually:
# existing Ableton sets use them when reopening old projects.
# ===========================================================================


cmake_minimum_required(VERSION 3.22)

# A Mac: one file for both kinds, Apple Silicon (arm64) and Intel (x86_64), from macOS 11 on. This has to stand before project().
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Which kinds of Mac")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "The oldest macOS")
endif()

project(PnordeDreamSequencer VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ===========================================================================
# SAFETY SETTINGS (v0.17.0)
# ===========================================================================
# PNORDE_HARDENED (on): every list of the C++ library checks its own borders while PNORDE runs. If a
#   mistake ever reached beyond the end of a list, the program would stop there instead of writing
#   into other memory. "guard:cf" lets Windows refuse jumps to places that are not functions.
# PNORDE_ASAN (off): a slow build for testing only. It watches every single memory access and names
#   the line that touches memory it should not. Never give such a build to anybody.
# The Visual C++ runtime is built in, so nobody has to download it before PNORDE works.
option(PNORDE_HARDENED "Check the borders of every list while PNORDE runs" ON)
option(PNORDE_ASAN "Slow test build that finds memory errors (never ship it)" OFF)
if(MSVC)
    if(PNORDE_ASAN)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/DEBUG /INCREMENTAL:NO /STACK:33554432)      # this check makes every function need far more room
        add_compile_definitions(_DISABLE_VECTOR_ANNOTATION _DISABLE_STRING_ANNOTATION)
    else()
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        add_compile_options(/guard:cf)
        add_link_options(/guard:cf /CETCOMPAT /DEPENDENTLOADFLAG:0x800)      # Windows' own libraries come from Windows' own folder only
    endif()
    if(PNORDE_HARDENED)
        add_compile_definitions(_MSVC_STL_HARDENING=1)
    endif()
endif()

# The same song has to give the same notes on every computer. Apple Silicon could round a little differently when it
# multiplies and adds in one go, so it must not do that. MIDI needs no speed from there. (Linux: the same on a Raspberry Pi.)
if(NOT MSVC)
    add_compile_options(-ffp-contract=off)
endif()
# Linux: never put the C++ library into the plug-in (-static-libstdc++). Two such plug-ins in one DAW mix up their copies and crash.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND PNORDE_HARDENED)
    add_compile_definitions(_GLIBCXX_ASSERTIONS)                  # what _MSVC_STL_HARDENING is on Windows
endif()

# JUCE is the external framework used to compile PNORDE.
# We search ONLY locations relative to this repository, then an optional path
# explicitly supplied by the developer. No computer-specific drive paths!
#
# A GitHub clone with submodules places JUCE in third_party/JUCE.
# A downloaded ZIP can use scripts/Get-JUCE.ps1 to create that same folder.
# You can also select an existing JUCE checkout with:
#   cmake -S . -B build -DPNORDE_JUCE_DIR="C:/your/own/path/JUCE"
# The legacy JUCE_DIR variable remains accepted for existing build commands.
set(PNORDE_JUCE_DIR "" CACHE PATH "Optional path to a local JUCE source checkout")

if(PNORDE_JUCE_DIR)
    set(_pnorde_juce "${PNORDE_JUCE_DIR}")
elseif(JUCE_DIR)
    set(_pnorde_juce "${JUCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/modules/juce_core")
    set(_pnorde_juce "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_core")
    set(_pnorde_juce "${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
else()
    message(FATAL_ERROR
        "JUCE not found. Run scripts/Get-JUCE.ps1, clone with --recurse-submodules, "
        "or pass -DPNORDE_JUCE_DIR=path/to/JUCE.")
endif()

if(NOT EXISTS "${_pnorde_juce}/modules/juce_core")
    message(FATAL_ERROR "JUCE modules missing: ${_pnorde_juce}")
endif()
message(STATUS "PNORDE: using JUCE from ${_pnorde_juce}")
# Give JUCE a private binary output folder under the chosen build tree.
add_subdirectory("${_pnorde_juce}" "${CMAKE_CURRENT_BINARY_DIR}/JUCE")

# Create the plugin.
set(_pnorde_formats VST3 LV2 Standalone)
if(APPLE)
    list(APPEND _pnorde_formats AU)
endif()
juce_add_plugin(PnordeDreamSequencer
    COMPANY_NAME "Altered Wave Studios"
    BUNDLE_ID "com.alteredwavestudios.pnorde"
    PLUGIN_MANUFACTURER_CODE AlWS
    PLUGIN_CODE PnDr

    # VST3: most DAWs. LV2: REAPER, Ardour, Carla and others. Standalone: a program, no DAW needed. AU: Logic, only on a Mac.
    # (AAX needs a contract with Avid, CLAP is not part of JUCE 9.)
    FORMATS ${_pnorde_formats}
    # Songs find the LV2 plug-in by this name. NEVER change it. It is only a name, nothing is loaded from there.
    LV2URI "https://github.com/alteredwavestudios/PNORDE"
    DESCRIPTION "Polyrhythmic MIDI sequencer"
    COMPANY_COPYRIGHT "Copyright (C) 2026 Altered Wave Studios. GNU AGPL version 3."
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/pnorde_icon.png"

    PRODUCT_NAME "PNORDE - Dream Sequencer"

    IS_SYNTH TRUE
    IS_MIDI_EFFECT FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE

    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE

    VST3_CATEGORIES Instrument
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
)

# Generate JuceHeader.h for our source files.
juce_generate_juce_header(PnordeDreamSequencer)

# Plugin source files.
target_sources(PnordeDreamSequencer
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PnordeProjectVersion.h
        Source/PnordeStandalone.h
        Source/PnordeProgramPolling.h
        Source/PnordeDeveloperStats.h
        Source/PnordeMidiBlackBox.h
        Source/PnordeUIViewport.h
        Source/PnordeLaneHover.h
        Source/PnordeChordMemory.h
        Source/PnordeChordNaming.h
        Source/PnordeChordClock.h
        Source/PnordeFooterGeometry.h
        Source/PnordeCompositionApply.h
        Source/PnordeStateLimits.h
        Source/PnordeLimits.h
        Source/PnordeSongGate.h
        Source/PnordeUnsaved.h
        Source/PnordeHandedness.h
        Source/PnordeAccess.h
        Source/PnordeGraphics.h
        Source/PnordeLayers.h
        Source/PnordeOnePass.h
        Source/PnordeTile.h
        Source/PnordePoints.h
        Source/PnordeQuickPainter.h
        Source/PnordeLetters.h
        Source/PnordeHelpers.h
        Source/PnordeToaster.h
        Source/PnordeCrt.h
        Source/PnordeInterfaceSize.h
        Source/PnordeStarterSongs.h
        Source/PnordeStarterSongs.inl
        Source/PnordeComposerPractice.inl
        Source/PnordeComposerPracticeSong.inl
        Source/PnordePractice.h
        Source/PnordeFingering.h
        Source/PnordeLaneLine.h
        Source/PnordeAskBox.h
        Source/PnordeChordColour.h
        Source/PnordeLaneMarkers.inl
        Source/PnordeLearn.h
        Source/PnordeCable.h
        Source/PnordeCableUnix.h
        Source/PnordeGenreFit.h
        Source/PnordeMess.h
        Source/PnordeWildRolls.h
        Source/PnordeSharedKeys.h
        Source/PnordeRatchetCell.inl
        Source/PnordeSpelling.h
        Source/PnordeNumerals.h
        Source/PnordeRhythmLine.h
        Source/PnordeComposerLine.inl
        Source/PnordeRhythmNotes.inl
        Source/PnordeRhythmShapes.inl
        Source/PnordeLaneShape.h
        Source/PnordeBass.h
        Source/PnordeBassLines.h
        Source/PnordeBassPanel.inl
        Source/PnordeBassStrip.inl
        Source/PluginEditor.cpp
        Source/PnordeNoInternet.cpp
        Source/PnordeFonts.cpp
        Source/PnordeFonts.h
        Source/PnordeLayoutGeometry.h
        Source/PnordeDarknessMeter.h
        Source/PnordeHppdModel.h
        Source/PnordeHppdPanel.h
        Source/PnordeFontChakraPetch.h
        Source/PnordeFontJetBrainsMono.h
        Source/PluginEditor.h
        Source/PnordeRetainedTransport.h
        Source/PnordeSwing.h
        Source/PnordeVibes.h
        Source/PnordeLights.h
        Source/PnordePresetFormat.h
        Source/PnordeSongRescue.h
        Source/PnordeSafeCC.h
        Source/PnordeSafeAutomation.h
        Source/PnordeLane.h
        Source/PnordeVisualPolicy.h
        Source/PnordeVisualOrder.h
        Source/PnordeAftertouchGlide.h
        Source/PnordeTempoGlide.h
        Source/PnordeDials.h
        Source/PnordeScales.h
        Source/PnordeRelativePitch.h
        Source/PnordeScaleDegreeEdit.h
        Source/PnordeTunings.h
    Source/PnordeHands.h
    Source/PnordePiano.h
    Source/PnordeChordDiagram.h
    Source/PnordeDiagramView.h
        Source/PnordeLegacyTuning.h
        Source/PnordeManualTempo.h
        Source/PnordeMicroOutput.h
        Source/PnordePatternLibrary.h
        Source/PnordePlayback.h
        Source/PnordeProbability.h
        Source/PnordeRotation.h
        Source/PnordeProgramLane.h
        Source/PnordeProgramRequests.h
        Source/PnordeGlobalReverse.h
        Source/PnordeFactoryPresets.h
        Source/PnordeCompositionEngine.h
        Source/PnordeEuclidean.h
        Source/PnordeRhythm.h
        Source/PnordeRhythmPanel.inl
        Source/PnordeComposerPanel.inl
        Source/PnordeComposerChords.inl
        Source/PnordeComposerChange.inl
        Source/PnordeComposerPlay.inl
        Source/PnordeComposerStrum.inl
        Source/PnordeRhythmPicker.inl
        Source/PnordeComposerShapes.inl
        Source/PnordeComposerZoom.inl
        Source/PnordeComposerMyKey.inl
        Source/PnordeComposerYours.inl
        Source/PnordeComposerMelody.inl
        Source/PnordeComposerMySong.inl
        Source/PnordeComposerMyStrum.inl
        Source/PnordeMelody.h
        Source/PnordeSongBook.h
        Source/PnordeShapeBook.h
        Source/PnordeComposerGuide.inl
        Source/PnordeGuide.inl
        Source/PnordeNotice.inl
        Source/PnordeExpressPanel.inl
        Source/PnordeAccessPanel.inl
        Source/PnordeChordZoom.inl
        Source/PnordeComposerVoices.inl
        Source/PnordeComposerLearn.inl
)

if(APPLE)
    target_sources(PnordeDreamSequencer PRIVATE Source/PnordeTile.cpp)      # the only file with Apple's own headers
endif()

# Prevent corrupted Unicode titles/tooltips on Windows when VS defaults to an
# older code page. This changes only parsing of source string literals.
if(MSVC)
    target_compile_options(PnordeDreamSequencer PRIVATE /utf-8)
endif()

# The dead ends for network functions must be there before the linker looks for them (no /GL).
if(MSVC)
    set_source_files_properties(Source/PnordeNoInternet.cpp PROPERTIES COMPILE_OPTIONS "/GL-")
endif()

# PNORDE MIDI CABLE on Windows has a MIDI port of its own in a small DLL (midicable/CMakeLists.txt). Without this setting PNORDE has no such port,
# and PNORDE MIDI CABLE needs a MIDI cable. Mac and Linux need nothing.
set(PNORDE_MIDI2 "" CACHE PATH "Windows: the unpacked package Windows.Devices.Midi2, for the PNORDE MIDI CABLE port")
if(WIN32 AND PNORDE_MIDI2)
    set(PNORDE_CABLE_OUT "${CMAKE_BINARY_DIR}/midi-cable")
    add_subdirectory(midicable)
    # The two files go beside every kind of PNORDE.
    set(_hot_files "${PNORDE_CABLE_OUT}/PnordeMidiCable.dll" "${PNORDE_CABLE_OUT}/Windows.Devices.Midi2.dll" "${PNORDE_CABLE_OUT}/Windows.Devices.Midi2.pri")
    add_custom_target(PnordeMidiCableFiles
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_hot_files} "$<TARGET_FILE_DIR:PnordeDreamSequencer_VST3>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_hot_files} "$<TARGET_FILE_DIR:PnordeDreamSequencer_LV2>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_hot_files} "$<TARGET_FILE_DIR:PnordeDreamSequencer_Standalone>"
        VERBATIM)
    add_dependencies(PnordeMidiCableFiles PnordeMidiCable PnordeDreamSequencer_VST3 PnordeDreamSequencer_LV2 PnordeDreamSequencer_Standalone)
endif()

# The program without a DAW has a window and settings of its own (PnordeStandaloneApp.cpp). Only this target contains it.
if(TARGET PnordeDreamSequencer_Standalone)
    target_sources(PnordeDreamSequencer_Standalone PRIVATE Source/PnordeStandaloneApp.cpp)
    target_compile_definitions(PnordeDreamSequencer_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
    if(MSVC)
        target_compile_options(PnordeDreamSequencer_Standalone PRIVATE /utf-8)
    endif()
endif()

# JUCE compile settings.
target_compile_definitions(PnordeDreamSequencer
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_WIN_WEBVIEW2=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        # Mac: JUCE shows the window through Metal and draws only what has changed (without it, everything between two small
        # lights is drawn again).
        $<$<PLATFORM_ID:Darwin>:JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1>
        $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>      # the program can use JACK beside ALSA
)

# JUCE modules.
target_link_libraries(PnordeDreamSequencer
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra

    PUBLIC
        juce::juce_recommended_config_flags
        $<$<NOT:$<OR:$<BOOL:${PNORDE_ASAN}>,$<PLATFORM_ID:Linux>>>:juce::juce_recommended_lto_flags>      # (LTO needs a special linker on Linux)
        juce::juce_recommended_warning_flags
)

# ===========================================================================
# OPTIONAL STAGE 1 INTEGRATION TEST (OFF in ordinary PNORDE builds)
# ===========================================================================
# A console app is a little program that prints PASS or FAIL rather than
# appearing in Ableton. It links PNORDE's SAME processor implementation, so
# it can test actual Quick Program save/load without making a second plugin.
#
# The VST3 build is unchanged unless -DPNORDE_BUILD_PROGRAM_STATE_TESTS=ON
# is explicitly passed to CMake. Tests must not become release-time features.
# Mac: the plug-ins above are for both kinds of Mac. The tests below only run here, so they are built for this Mac only (half the time).
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()
option(PNORDE_BUILD_PROGRAM_STATE_TESTS
       "Build optional JUCE Quick Program save/load integration test" OFF)

if(PNORDE_BUILD_PROGRAM_STATE_TESTS)
    juce_add_console_app(PnordeProgramStateTests
        PRODUCT_NAME "PNORDE Program State Tests")
    juce_generate_juce_header(PnordeProgramStateTests)
    target_sources(PnordeProgramStateTests PRIVATE
        tests/test_juce_program_state.cpp)
    target_link_libraries(PnordeProgramStateTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    if(MSVC)
        target_link_options(PnordeProgramStateTests PRIVATE /STACK:8388608)      # v0.23.0: it keeps six whole PNORDEs on the stack
    endif()
    # v0.9.0: STRUM / NOTE REPEAT through the real audio callback.
    juce_add_console_app(PnordeStrumMidiTests
        PRODUCT_NAME "PnordeStrumMidiTests")
    juce_generate_juce_header(PnordeStrumMidiTests)
    target_sources(PnordeStrumMidiTests PRIVATE
        tests/test_juce_strum_midi.cpp)
    target_link_libraries(PnordeStrumMidiTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    # This test keeps many full processors alive in main's frame (each is
    # large): give it an 8 MB stack instead of Windows' default 1 MB.
    if(MSVC)
        target_link_options(PnordeStrumMidiTests PRIVATE /STACK:8388608)
    endif()
    # v0.11.0: the RHYTHM window and GENERATE menu through the real editor.
    juce_add_console_app(PnordeV1100WindowTests PRODUCT_NAME "PnordeV1100WindowTests")
    juce_generate_juce_header(PnordeV1100WindowTests)
    target_sources(PnordeV1100WindowTests PRIVATE tests/test_v1100_window.cpp)
    target_link_libraries(PnordeV1100WindowTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1100WindowTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1100WindowTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.12.0: EUCLIDEAN tab and the COMPOSITION progression editor in the real editor.
    juce_add_console_app(PnordeV1200WindowTests PRODUCT_NAME "PnordeV1200WindowTests")
    juce_generate_juce_header(PnordeV1200WindowTests)
    target_sources(PnordeV1200WindowTests PRIVATE tests/test_v1200_window.cpp)
    target_link_libraries(PnordeV1200WindowTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1200WindowTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1200WindowTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.13.0: PLAY with its strum, choosing patterns, big pictures, VOICES, EXPRESS and GUIDE.
    juce_add_console_app(PnordeV1300WindowTests PRODUCT_NAME "PnordeV1300WindowTests")
    juce_generate_juce_header(PnordeV1300WindowTests)
    target_sources(PnordeV1300WindowTests PRIVATE tests/test_v1300_window.cpp)
    target_link_libraries(PnordeV1300WindowTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1300WindowTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1300WindowTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.13.1: songs that cannot be read are kept, and the window says so.
    juce_add_console_app(PnordeV1310RescueTests PRODUCT_NAME "PnordeV1310RescueTests")
    juce_generate_juce_header(PnordeV1310RescueTests)
    target_sources(PnordeV1310RescueTests PRIVATE tests/test_v1310_rescue.cpp)
    target_link_libraries(PnordeV1310RescueTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1310RescueTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1310RescueTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.13.1: NOTE LENGTH of strums, old songs, and PLAY = the song.
    juce_add_console_app(PnordeV1310StrumTests PRODUCT_NAME "PnordeV1310StrumTests")
    juce_generate_juce_header(PnordeV1310StrumTests)
    target_sources(PnordeV1310StrumTests PRIVATE tests/test_v1310_strums.cpp)
    target_link_libraries(PnordeV1310StrumTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1310StrumTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1310StrumTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.14.0: strums per chord, NEW PERFORMANCE, arrows on chords, direction of CHORD and STRUM.
    juce_add_console_app(PnordeV1400ChordTests PRODUCT_NAME "PnordeV1400ChordTests")
    juce_generate_juce_header(PnordeV1400ChordTests)
    target_sources(PnordeV1400ChordTests PRIVATE tests/test_v1400_chords.cpp)
    target_link_libraries(PnordeV1400ChordTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1400ChordTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1400ChordTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.15.0: STOP in the footer, the MELODY page, YOUR CHORDS, YOUR SONG and MORE TOOLS.
    juce_add_console_app(PnordeV1500WindowTests PRODUCT_NAME "PnordeV1500WindowTests")
    juce_generate_juce_header(PnordeV1500WindowTests)
    target_sources(PnordeV1500WindowTests PRIVATE tests/test_v1500_window.cpp)
    target_link_libraries(PnordeV1500WindowTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1500WindowTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1500WindowTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.16.0: BLOCK chords first, the STRUM switch, older songs, YOUR STRUM.
    juce_add_console_app(PnordeV1600BlockTests PRODUCT_NAME "PnordeV1600BlockTests")
    juce_generate_juce_header(PnordeV1600BlockTests)
    target_sources(PnordeV1600BlockTests PRIVATE tests/test_v1600_block.cpp)
    target_link_libraries(PnordeV1600BlockTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1600BlockTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1600BlockTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.19.0: unsaved changes, interface size, left-handed, PRACTICE, starter songs.
    juce_add_console_app(PnordeV1900FinishingTests PRODUCT_NAME "PnordeV1900FinishingTests")
    juce_generate_juce_header(PnordeV1900FinishingTests)
    target_sources(PnordeV1900FinishingTests PRIVATE tests/test_v1900_finishing.cpp)
    target_link_libraries(PnordeV1900FinishingTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1900FinishingTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1900FinishingTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.23.0: chord colours, markers, cells of the RATCHET lane, FIT TO GENRE.
    juce_add_console_app(PnordeV2300ColourTests PRODUCT_NAME "PnordeV2300ColourTests")
    juce_generate_juce_header(PnordeV2300ColourTests)
    target_sources(PnordeV2300ColourTests PRIVATE tests/test_v2300_colour.cpp)
    target_link_libraries(PnordeV2300ColourTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2300ColourTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2300ColourTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.23.1: chord names on VOICES, NOTE LENGTH and movable notes in RHYTHM.
    juce_add_console_app(PnordeV2310SmallTests PRODUCT_NAME "PnordeV2310SmallTests")
    juce_generate_juce_header(PnordeV2310SmallTests)
    target_sources(PnordeV2310SmallTests PRIVATE tests/test_v2310_small.cpp)
    target_link_libraries(PnordeV2310SmallTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2310SmallTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2310SmallTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.24.0: theme button, LEARN in GENERATE, hidden HPPD, smooth movement, faster drawing.
    juce_add_console_app(PnordeV2400SmoothTests PRODUCT_NAME "PnordeV2400SmoothTests")
    juce_generate_juce_header(PnordeV2400SmoothTests)
    target_sources(PnordeV2400SmoothTests PRIVATE tests/test_v2400_smooth.cpp)
    target_link_libraries(PnordeV2400SmoothTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2400SmoothTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2400SmoothTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.24.1: the cog inside the cell, bright ratchet hits, wild rolls after DIGITAL HARDCORE.
    juce_add_console_app(PnordeV2410WildTests PRODUCT_NAME "PnordeV2410WildTests")
    juce_generate_juce_header(PnordeV2410WildTests)
    target_sources(PnordeV2410WildTests PRIVATE tests/test_v2410_wild.cpp)
    target_link_libraries(PnordeV2410WildTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2410WildTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2410WildTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.25.3: LEARN, PRACTICE: the picture against the tape; the power button of PITCH.
    juce_add_console_app(PnordeV2530PracticeTests PRODUCT_NAME "PnordeV2530PracticeTests")
    juce_generate_juce_header(PnordeV2530PracticeTests)
    target_sources(PnordeV2530PracticeTests PRIVATE tests/test_v2530_practice.cpp)
    target_link_libraries(PnordeV2530PracticeTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2530PracticeTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2530PracticeTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v1.0.0: GRAPHICS QUALITY from HIGH to TOASTER, AUTO on pretend computers, the CRT SCREEN.
    juce_add_console_app(PnordeBeta2GraphicsTests PRODUCT_NAME "PnordeBeta2GraphicsTests")
    juce_generate_juce_header(PnordeBeta2GraphicsTests)
    target_sources(PnordeBeta2GraphicsTests PRIVATE tests/test_beta2_graphics.cpp)
    target_link_libraries(PnordeBeta2GraphicsTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeBeta2GraphicsTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeBeta2GraphicsTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # PNORDE MIDI CABLE: a MACRO lane moves a knob of the DAW. With a pretend MIDI port.
    juce_add_console_app(PnordeBeta3CableTests PRODUCT_NAME "PnordeBeta3CableTests")
    juce_generate_juce_header(PnordeBeta3CableTests)
    target_sources(PnordeBeta3CableTests PRIVATE tests/test_beta3_cable.cpp)
    target_link_libraries(PnordeBeta3CableTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeBeta3CableTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeBeta3CableTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v1.0.0 beta: PNORDE without a DAW, the About window with credit and licence.
    juce_add_console_app(PnordeBeta1ProgramTests PRODUCT_NAME "PnordeBeta1ProgramTests")
    juce_generate_juce_header(PnordeBeta1ProgramTests)
    target_sources(PnordeBeta1ProgramTests PRIVATE tests/test_beta1_program.cpp)
    target_link_libraries(PnordeBeta1ProgramTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeBeta1ProgramTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeBeta1ProgramTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v1.0.0 beta: opens the two finished plug-ins like a DAW does. It contains JUCE as a host, but not PNORDE.
    juce_add_console_app(PnordeBeta1Lv2Tests PRODUCT_NAME "PnordeBeta1Lv2Tests")
    juce_generate_juce_header(PnordeBeta1Lv2Tests)
    target_sources(PnordeBeta1Lv2Tests PRIVATE tests/test_beta1_lv2.cpp)
    target_compile_definitions(PnordeBeta1Lv2Tests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        "PNORDE_BUILT=\"${CMAKE_CURRENT_BINARY_DIR}/PnordeDreamSequencer_artefacts/$<CONFIG>\"")
    target_link_libraries(PnordeBeta1Lv2Tests PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_recommended_config_flags)
    add_dependencies(PnordeBeta1Lv2Tests PnordeDreamSequencer_VST3 PnordeDreamSequencer_LV2)
    # v0.25.3 audit: a wild DAW, new audio settings in the middle of a song, four PNORDEs with threads, every bug found.
    juce_add_console_app(PnordeV2530StressTests PRODUCT_NAME "PnordeV2530StressTests")
    juce_generate_juce_header(PnordeV2530StressTests)
    target_sources(PnordeV2530StressTests PRIVATE tests/test_v2530_stress.cpp)
    target_link_libraries(PnordeV2530StressTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2530StressTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2530StressTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.25.2: chance for CHORD and STRUM, empty buttons, movable strips, one chord changed at a time, UNDO and REDO.
    juce_add_console_app(PnordeV2520ClearTests PRODUCT_NAME "PnordeV2520ClearTests")
    juce_generate_juce_header(PnordeV2520ClearTests)
    target_sources(PnordeV2520ClearTests PRIVATE tests/test_v2520_clear.cpp)
    target_link_libraries(PnordeV2520ClearTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2520ClearTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2520ClearTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.25.1: plays with the DAW, by itself or while a key is held; all chords follow KEY + SCALE; the new bottom row.
    juce_add_console_app(PnordeV2510FollowTests PRODUCT_NAME "PnordeV2510FollowTests")
    juce_generate_juce_header(PnordeV2510FollowTests)
    target_sources(PnordeV2510FollowTests PRIVATE tests/test_v2510_follow.cpp)
    target_link_libraries(PnordeV2510FollowTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2510FollowTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2510FollowTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.25.0: every Nth time, early / late, mutes, the MUTATE lane, the sequence follows your keys, clips play what you hear.
    juce_add_console_app(PnordeV2500EvolveTests PRODUCT_NAME "PnordeV2500EvolveTests")
    juce_generate_juce_header(PnordeV2500EvolveTests)
    target_sources(PnordeV2500EvolveTests PRIVATE tests/test_v2500_evolve.cpp)
    target_link_libraries(PnordeV2500EvolveTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2500EvolveTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2500EvolveTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    juce_add_console_app(PnordeV2200RatchetTests PRODUCT_NAME "PnordeV2200RatchetTests")
    juce_generate_juce_header(PnordeV2200RatchetTests)
    target_sources(PnordeV2200RatchetTests PRIVATE tests/test_v2200_ratchet.cpp)
    target_link_libraries(PnordeV2200RatchetTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2200RatchetTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2200RatchetTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    juce_add_console_app(PnordeV2200ScreenTests PRODUCT_NAME "PnordeV2200ScreenTests")
    juce_generate_juce_header(PnordeV2200ScreenTests)
    target_sources(PnordeV2200ScreenTests PRIVATE tests/test_v2200_screens.cpp)
    target_link_libraries(PnordeV2200ScreenTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2200ScreenTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2200ScreenTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.21.0: melody colours, bass lines in SEQ + PITCH, your line on a neck, PRACTICE.
    juce_add_console_app(PnordeV2100LineTests PRODUCT_NAME "PnordeV2100LineTests")
    juce_generate_juce_header(PnordeV2100LineTests)
    target_sources(PnordeV2100LineTests PRIVATE tests/test_v2100_line.cpp)
    target_link_libraries(PnordeV2100LineTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2100LineTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2100LineTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.20.0: the volume of the chords, the pictures of every instrument, sheet music.
    juce_add_console_app(PnordeV2000ScoreTests PRODUCT_NAME "PnordeV2000ScoreTests")
    juce_generate_juce_header(PnordeV2000ScoreTests)
    target_sources(PnordeV2000ScoreTests PRIVATE tests/test_v2000_score.cpp)
    target_link_libraries(PnordeV2000ScoreTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV2000ScoreTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV2000ScoreTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.18.0: one strum card for every chord, WHOLE SONG.
    juce_add_console_app(PnordeV1800CardsTests PRODUCT_NAME "PnordeV1800CardsTests")
    juce_generate_juce_header(PnordeV1800CardsTests)
    target_sources(PnordeV1800CardsTests PRIVATE tests/test_v1800_cards.cpp)
    target_link_libraries(PnordeV1800CardsTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1800CardsTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1800CardsTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.17.0: wrong values, damaged songs, strange MIDI, no internet.
    juce_add_console_app(PnordeV1700SafetyTests PRODUCT_NAME "PnordeV1700SafetyTests")
    juce_generate_juce_header(PnordeV1700SafetyTests)
    target_sources(PnordeV1700SafetyTests PRIVATE tests/test_v1700_safety.cpp)
    target_link_libraries(PnordeV1700SafetyTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1700SafetyTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1700SafetyTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # v0.17.0: the BASS lane, its tab and its strip; VARY.
    juce_add_console_app(PnordeV1700BassLaneTests PRODUCT_NAME "PnordeV1700BassLaneTests")
    juce_generate_juce_header(PnordeV1700BassLaneTests)
    target_sources(PnordeV1700BassLaneTests PRIVATE tests/test_v1700_basslane.cpp)
    target_link_libraries(PnordeV1700BassLaneTests PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    if(MSVC)
        target_link_options(PnordeV1700BassLaneTests PRIVATE /STACK:8388608)
        target_compile_options(PnordeV1700BassLaneTests PRIVATE /utf-8)      # the same letters as in the plug-in
    endif()
    # Developer tool (not run by the test script): PNG of the editor.
    juce_add_console_app(PnordeEditorSnapshot PRODUCT_NAME "PnordeEditorSnapshot")
    juce_generate_juce_header(PnordeEditorSnapshot)
    target_sources(PnordeEditorSnapshot PRIVATE tools/editor_snapshot.cpp)
    target_link_libraries(PnordeEditorSnapshot PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
    # v0.11.0: times audio, drawing and windows (never run by the tests).
    juce_add_console_app(PnordePerfAudit PRODUCT_NAME "PnordePerfAudit")
    juce_generate_juce_header(PnordePerfAudit)
    target_sources(PnordePerfAudit PRIVATE tools/perf_audit.cpp)
    target_link_libraries(PnordePerfAudit PRIVATE
        PnordeDreamSequencer
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_recommended_config_flags)
endif()


# ==========================================================================
# OPTIONAL STAGE 2 NUMERICAL SAFETY TEST (OFF for normal plugin builds)
# ==========================================================================
# This tiny console program uses ONLY standard C++ and our pure maths helpers.
# It checks malformed host values and verifies ordinary timing calculations
# remain identical to those in the tested v0.6.25 Stage 1 source.
option(PNORDE_BUILD_NUMERICAL_TESTS
       "Build optional Stage 2 numerical safety regression tests" OFF)
if(PNORDE_BUILD_NUMERICAL_TESTS)
    add_executable(PnordeStage2SafetyTests
        tests/test_stage2_numerical_safety.cpp)
    target_compile_features(PnordeStage2SafetyTests PRIVATE cxx_std_17)
endif()

# ==========================================================================
# OPTIONAL STAGE 3 MUSICAL CONSISTENCY TEST (OFF for ordinary builds)
# ==========================================================================
# This JUCE-free console program verifies that the composition generator's
# scale degrees exactly match the EXISTING PITCH editor/playback scale masks.
# No MIDI or UI code is run by this test; real Ableton checks still follow.
option(PNORDE_BUILD_MUSICAL_TESTS
       "Build optional Stage 3 musical consistency regression tests" OFF)
if(PNORDE_BUILD_MUSICAL_TESTS)
    add_executable(PnordeStage3MusicalTests tests/test_stage3_musical_consistency.cpp)
    target_compile_features(PnordeStage3MusicalTests PRIVATE cxx_std_17)
endif()

# ===========================================================================
# OPTIONAL STAGE 4 VIEWPORT + VERSION TEST (OFF for ordinary plugin builds)
# ===========================================================================
option(PNORDE_BUILD_UI_TESTS "Build Stage 4 viewport/version safety tests" OFF)
if(PNORDE_BUILD_UI_TESTS)
    add_executable(PnordeStage4UITests tests/test_stage4_ui_viewport.cpp)
    target_compile_features(PnordeStage4UITests PRIVATE cxx_std_17)
endif()

# ===========================================================================
# OPTIONAL STAGE 5 DEDICATED MIDI CC MAPPING TEST (JUCE-FREE)
# ===========================================================================
# Checks the controller numbers AND controller values generated for every
# normal 0..100 lane position. This runs as a tiny console executable.
# It deliberately does not instantiate a VST3 or alter plugin parameters.
option(PNORDE_BUILD_CC_MAPPING_TESTS
       "Build Stage 5 MIDI dedicated CC mapping parity tests" OFF)
if(PNORDE_BUILD_CC_MAPPING_TESTS)
    add_executable(PnordeStage5CCMappingTests tests/test_stage5_cc_mapping.cpp)
    target_compile_features(PnordeStage5CCMappingTests PRIVATE cxx_std_17)
endif()

# Optional lightweight v0.6.26 polling/version sanity test.
# Does NOT link the entire JUCE plugin, and does not affect the VST3.
option(PNORDE_BUILD_POLLING_TESTS "Build v0.6.26 poll rate and version test" OFF)
if(PNORDE_BUILD_POLLING_TESTS)
    add_executable(PnordeStage56PollingTests tests/test_stage56_polling.cpp)
    target_compile_features(PnordeStage56PollingTests PRIVATE cxx_std_17)
    target_include_directories(PnordeStage56PollingTests PRIVATE Source)
endif()

# Standalone v0.6.27 Developer Tools counters test (does not require JUCE).
option(PNORDE_BUILD_DEVELOPER_TESTS "Build Developer Tools counter tests" OFF)
if(PNORDE_BUILD_DEVELOPER_TESTS)
    add_executable(PnordeDeveloperToolsTests tests/test_v0627_developer_tools.cpp)
    target_compile_features(PnordeDeveloperToolsTests PRIVATE cxx_std_17)
    target_include_directories(PnordeDeveloperToolsTests PRIVATE Source)
endif()

# v0.6.28: optional JUCE-independent profiling counter test.
# Opt-in; the VST3 build gets no new host parameters or dependencies.
option(PNORDE_BUILD_V0628_TESTS "Build the v0.6.28 restore phase counter test" OFF)
if(PNORDE_BUILD_V0628_TESTS)
    add_executable(PnordeV0628ProfileTests tests/test_v0628_restore_breakdown.cpp)
    target_include_directories(PnordeV0628ProfileTests PRIVATE Source)
    target_compile_features(PnordeV0628ProfileTests PRIVATE cxx_std_17)
endif()

# v0.6.29: opt-in MIDI black box and aggregate timing counter tests (no JUCE).
option(PNORDE_BUILD_V0629_TESTS "Build v0.6.29 MIDI black box tests" OFF)
if(PNORDE_BUILD_V0629_TESTS)
    add_executable(PnordeV0629BlackBoxTests tests/test_v0629_blackbox.cpp)
    target_include_directories(PnordeV0629BlackBoxTests PRIVATE Source)
    target_compile_features(PnordeV0629BlackBoxTests PRIVATE cxx_std_17)
endif()

# v0.6.30 pure Euclidean mathematics tests (no JUCE required in the code).
option(PNORDE_BUILD_EUCLIDEAN_TESTS "Build Euclidean tests" ON)
if(PNORDE_BUILD_EUCLIDEAN_TESTS)
    add_executable(PnordeEuclideanTests tests/test_euclidean.cpp)
    target_compile_features(PnordeEuclideanTests PRIVATE cxx_std_17)
endif()

# v0.6.36 viewport and PITCH ONLY motif mapping regression (JUCE-free).
option(PNORDE_BUILD_V0636_TESTS "Build 4..32 viewport and pitch-only tests" ON)
if(PNORDE_BUILD_V0636_TESTS)
    add_executable(PnordeV0636PitchViewportTests tests/test_v0636_pitch_viewport.cpp)
    target_compile_features(PnordeV0636PitchViewportTests PRIVATE cxx_std_17)
endif()

# v0.6.39 JUCE-free footer geometry regression test: checks button/credit
# clearances at all supported window sizes before replacing a user's VST3.
option(PNORDE_BUILD_V0638_TESTS "Build footer geometry regression tests" ON)
if(PNORDE_BUILD_V0638_TESTS)
    add_executable(PnordeV0638FooterTests tests/test_v0638_footer.cpp)
    target_compile_features(PnordeV0638FooterTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0638FooterTests PRIVATE Source)
endif()

# v0.6.40 JUCE-free, editor-wide keyboard focus regression test.
option(PNORDE_BUILD_V0640_SHORTCUT_TESTS "Build editor-wide shortcut regression test" ON)
if(PNORDE_BUILD_V0640_SHORTCUT_TESTS)
    add_executable(PnordeV0640ShortcutTests tests/test_v0640_shortcut_scopes.cpp)
    target_compile_features(PnordeV0640ShortcutTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0640ShortcutTests PRIVATE Source)
endif()

# v0.6.41 JUCE-independent regression for lane-hover easing and timing.
option(PNORDE_BUILD_V0641_HOVER_TESTS "Build lane hover easing tests" ON)
if(PNORDE_BUILD_V0641_HOVER_TESTS)
    add_executable(PnordeV0641HoverTests tests/test_v0641_hover.cpp)
    target_compile_features(PnordeV0641HoverTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0641HoverTests PRIVATE Source)
endif()

# v0.6.42 bounded chord-memory value validation (JUCE-free).
option(PNORDE_BUILD_V0642_CHORD_TESTS "Build chord memory tests" ON)
if(PNORDE_BUILD_V0642_CHORD_TESTS)
    add_executable(PnordeV0642ChordTests tests/test_v0642_chord.cpp)
    target_compile_features(PnordeV0642ChordTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0642ChordTests PRIVATE Source)
endif()

# v0.6.43: polymetric CHORD clocks and independent lane lengths (JUCE-free).
option(PNORDE_BUILD_V0643_CHORD_CLOCK_TESTS "Build chord clock tests" ON)
if(PNORDE_BUILD_V0643_CHORD_CLOCK_TESTS)
    add_executable(PnordeV0643ChordClockTests tests/test_v0643_chord_clock.cpp)
    target_compile_features(PnordeV0643ChordClockTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0643ChordClockTests PRIVATE Source)
endif()

# v0.6.44: exact chord memories, safe non-destructive transforms (no JUCE).
option(PNORDE_BUILD_V0644_CHORD_TRANSFORM_TESTS "Build chord edit tests" ON)
if(PNORDE_BUILD_V0644_CHORD_TRANSFORM_TESTS)
    add_executable(PnordeV0644ChordTransformTests tests/test_v0644_chord_transform.cpp)
    target_compile_features(PnordeV0644ChordTransformTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0644ChordTransformTests PRIVATE Source)
endif()

# v0.6.45 CHORD pattern doubling bounds (JUCE-free).
option(PNORDE_BUILD_V0645_CHORD_DUPLICATE_TESTS "Build CHORD x2 regression" ON)
if(PNORDE_BUILD_V0645_CHORD_DUPLICATE_TESTS)
    add_executable(PnordeV0645ChordDuplicateTests tests/test_v0645_chord_duplicate.cpp)
    target_compile_features(PnordeV0645ChordDuplicateTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0645ChordDuplicateTests PRIVATE Source)
endif()

# v0.6.47 unified lane-darkness/contrast policy is platform-independent.
option(PNORDE_BUILD_V0646_VISUAL_TESTS "Build unified visual regression test" ON)
if(PNORDE_BUILD_V0646_VISUAL_TESTS)
    add_executable(PnordeV0646VisualTests tests/test_v0646_visual_policy.cpp)
    target_compile_features(PnordeV0646VisualTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0646VisualTests PRIVATE Source)
endif()

option(PNORDE_BUILD_V0647_FULL_ORDER_TESTS "Build pinned lane ordering tests" ON)
if(PNORDE_BUILD_V0647_FULL_ORDER_TESTS)
    add_executable(PnordeV0647FullOrderTests tests/test_v0647_full_order.cpp)
    target_compile_features(PnordeV0647FullOrderTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0647FullOrderTests PRIVATE Source)
endif()

# v0.6.48: native chord detection, transform/fallback rules (JUCE-free).
option(PNORDE_BUILD_V0648_CHORD_NAMING_TESTS "Build chord-name tests" ON)
if(PNORDE_BUILD_V0648_CHORD_NAMING_TESTS)
    add_executable(PnordeV0648ChordNamingTests tests/test_v0648_chord_names.cpp)
    target_compile_features(PnordeV0648ChordNamingTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0648ChordNamingTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0648ChordNamingTests PRIVATE /utf-8)
    endif()
endif()

# v0.6.49: jazz chord naming and root/bass policy (JUCE-free).
option(PNORDE_BUILD_V0649_JAZZ_TESTS "Build live chord naming tests" ON)
if(PNORDE_BUILD_V0649_JAZZ_TESTS)
    add_executable(PnordeV0649JazzTests tests/test_v0649_jazz_names.cpp)
    target_compile_features(PnordeV0649JazzTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0649JazzTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0649JazzTests PRIVATE /utf-8)
    endif()
endif()

# v0.7.0: chromatic follow must not change stored or sounding MIDI pitches.
option(PNORDE_BUILD_V0700_CHORD_FOUNDATION_TESTS "Build v0.7.0 chord foundation tests" ON)
if(PNORDE_BUILD_V0700_CHORD_FOUNDATION_TESTS)
    add_executable(PnordeV0700ChordFoundationTests tests/test_v0700_chord_foundation.cpp)
    target_compile_features(PnordeV0700ChordFoundationTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0700ChordFoundationTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0700ChordFoundationTests PRIVATE /utf-8)
    endif()
endif()

# v0.7.1: Simple Type/Root/Voicing generator, no JUCE dependency.
option(PNORDE_BUILD_V0701_CHORD_BUILDER_TESTS "Build v0.7.1 chord generator tests" ON)
if(PNORDE_BUILD_V0701_CHORD_BUILDER_TESTS)
    add_executable(PnordeV0701ChordBuilderTests tests/test_v0701_chord_builder.cpp)
    target_compile_features(PnordeV0701ChordBuilderTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0701ChordBuilderTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0701ChordBuilderTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0701ChordBuilderTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.2: Pure, JUCE-independent modular column ordering tests.
option(PNORDE_BUILD_V0702_COLUMN_TESTS "Build v0.7.2 column layout tests" ON)
if(PNORDE_BUILD_V0702_COLUMN_TESTS)
    add_executable(PnordeV0702ColumnTests tests/test_v0702_column_layout.cpp)
    target_compile_features(PnordeV0702ColumnTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0702ColumnTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0702ColumnTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0702ColumnTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.3: PITCH OFF priority/fallback and smaller zoom control (JUCE-free).
option(PNORDE_BUILD_V0703_PITCH_PRIORITY_TESTS "Build v0.7.3 pitch fallback tests" ON)
if(PNORDE_BUILD_V0703_PITCH_PRIORITY_TESTS)
    add_executable(PnordeV0703PitchPriorityTests tests/test_v0703_pitch_priority.cpp)
    target_compile_features(PnordeV0703PitchPriorityTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0703PitchPriorityTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0703PitchPriorityTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0703PitchPriorityTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.4: pure C++ advanced chord recipes, and responsive footer geometry.
option(PNORDE_BUILD_V0704_JAZZ_TESTS "Build v0.7.4 jazz extension tests" ON)
if(PNORDE_BUILD_V0704_JAZZ_TESTS)
    add_executable(PnordeV0704JazzTests tests/test_v0704_jazz_extensions.cpp)
    target_compile_features(PnordeV0704JazzTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0704JazzTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0704JazzTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0704JazzTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.5: pure C++ full-voice jazz voicing and responsive footer regression.
option(PNORDE_BUILD_V0705_VOICING_TESTS "Build v0.7.5 full-voice chord tests" ON)
if(PNORDE_BUILD_V0705_VOICING_TESTS)
    add_executable(PnordeV0705AdvancedVoicingTests tests/test_v0705_advanced_voicing.cpp)
    target_compile_features(PnordeV0705AdvancedVoicingTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0705AdvancedVoicingTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0705AdvancedVoicingTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0705AdvancedVoicingTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.6: Pure-C++ instrument voicings and backward-compatible saved recipes.
option(PNORDE_BUILD_V0706_VOICING_TESTS "Build v0.7.6 instrument and recipe tests" ON)
if(PNORDE_BUILD_V0706_VOICING_TESTS)
    add_executable(PnordeV0706VoicingRecallTests tests/test_v0706_voicing_recall.cpp)
    target_compile_features(PnordeV0706VoicingRecallTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0706VoicingRecallTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0706VoicingRecallTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0706VoicingRecallTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.8: JUCE-free layout regression: header, lane panel and footer keep the
# shared outer margin and never overlap at any supported window size.
option(PNORDE_BUILD_V0708_LAYOUT_TESTS "Build v0.7.8 layout geometry tests" ON)
if(PNORDE_BUILD_V0708_LAYOUT_TESTS)
    add_executable(PnordeV0708LayoutTests tests/test_v0708_layout.cpp)
    target_compile_features(PnordeV0708LayoutTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0708LayoutTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0708LayoutTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0708LayoutTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.9: JUCE-free HPPD v2 model (4D geometry, lane modulation, save format).
option(PNORDE_BUILD_V0709_HPPD_TESTS "Build v0.7.9 HPPD model tests" ON)
if(PNORDE_BUILD_V0709_HPPD_TESTS)
    add_executable(PnordeV0709HppdTests tests/test_v0709_hppd.cpp)
    target_compile_features(PnordeV0709HppdTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0709HppdTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0709HppdTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0709HppdTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.8.0: HPPD v3 model (LFOs, shape tour, camera, note feel, variations).
option(PNORDE_BUILD_V0800_HPPD_TESTS "Build v0.8.0 HPPD v3 model tests" ON)
if(PNORDE_BUILD_V0800_HPPD_TESTS)
    add_executable(PnordeV0800HppdTests tests/test_v0800_hppd.cpp)
    target_compile_features(PnordeV0800HppdTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0800HppdTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0800HppdTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0800HppdTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.8.1: HPPD nine shapes, camera moves, tour off by default, new geometry.
option(PNORDE_BUILD_V0801_HPPD_TESTS "Build v0.8.1 HPPD model tests" ON)
if(PNORDE_BUILD_V0801_HPPD_TESTS)
    add_executable(PnordeV0801HppdTests tests/test_v0801_hppd.cpp)
    target_compile_features(PnordeV0801HppdTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0801HppdTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0801HppdTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0801HppdTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.7.9 developer tool: render each HPPD mode to PNG without a host.
option(PNORDE_BUILD_HPPD_PREVIEW "Build the offline HPPD preview renderer" OFF)
if(PNORDE_BUILD_HPPD_PREVIEW)
    juce_add_console_app(PnordeHppdPreview PRODUCT_NAME "PNORDE HPPD Preview")
    juce_generate_juce_header(PnordeHppdPreview)
    target_sources(PnordeHppdPreview PRIVATE tools/hppd_preview.cpp)
    target_include_directories(PnordeHppdPreview PRIVATE Source)
    target_compile_definitions(PnordeHppdPreview PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(PnordeHppdPreview PRIVATE
        juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()

# v0.9.0: STRUM / ARPEGGIO / NOTE REPEAT engine.
option(PNORDE_BUILD_V0900_STRUM_TESTS "Build v0.9.0 STRUM engine tests" ON)
if(PNORDE_BUILD_V0900_STRUM_TESTS)
    add_executable(PnordeV0900StrumTests tests/test_v0900_strum.cpp)
    target_compile_features(PnordeV0900StrumTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0900StrumTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0900StrumTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0900StrumTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.1: real guitar chord shapes (CAGED, barre, jazz) with extensions.
option(PNORDE_BUILD_V0901_GUITAR_TESTS "Build v0.9.1 guitar chord-shape tests" ON)
if(PNORDE_BUILD_V0901_GUITAR_TESTS)
    add_executable(PnordeV0901GuitarShapeTests tests/test_v0901_guitar_shapes.cpp)
    target_compile_features(PnordeV0901GuitarShapeTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0901GuitarShapeTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0901GuitarShapeTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0901GuitarShapeTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.2: BAND composer (genre progressions, strum plans, melody).
option(PNORDE_BUILD_V0902_BAND_TESTS "Build v0.9.2 BAND composer tests" ON)
if(PNORDE_BUILD_V0902_BAND_TESTS)
    add_executable(PnordeV0902BandTests tests/test_v0902_band.cpp)
    target_compile_features(PnordeV0902BandTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0902BandTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0902BandTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0902BandTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.3: COMPOSITION (grammar, modes, scale catalogue, humanised strum).
option(PNORDE_BUILD_V0903_COMPOSITION_TESTS "Build v0.9.3 COMPOSITION tests" ON)
if(PNORDE_BUILD_V0903_COMPOSITION_TESTS)
    add_executable(PnordeV0903CompositionTests tests/test_v0903_composition.cpp)
    target_compile_features(PnordeV0903CompositionTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0903CompositionTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0903CompositionTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0903CompositionTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.4: OUTPUT modes + EXPRESS, retired scales, MY PATTERNS (strum editor).
option(PNORDE_BUILD_V0904_TUNING_TESTS "Build v0.9.4 TUNING tests" ON)
if(PNORDE_BUILD_V0904_TUNING_TESTS)
    add_executable(PnordeV0904TuningTests tests/test_v0904_tuning.cpp)
    target_compile_features(PnordeV0904TuningTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0904TuningTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0904TuningTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0904TuningTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0904TuningTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.5: YOUR CHORDS, reharmonise, voicing choice, GROOVE / DRIFT / VOICE BALANCE.
option(PNORDE_BUILD_V0905_CONTROL_TESTS "Build v0.9.5 CONTROL tests" ON)
if(PNORDE_BUILD_V0905_CONTROL_TESTS)
    add_executable(PnordeV0905ControlTests tests/test_v0905_control.cpp)
    target_compile_features(PnordeV0905ControlTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0905ControlTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0905ControlTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0905ControlTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0905ControlTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.6: section progressions, genre players, MY PATTERNS hardening, DRAG MIDI.
option(PNORDE_BUILD_V0906_DRAG_TESTS "Build v0.9.6 DRAG tests" ON)
if(PNORDE_BUILD_V0906_DRAG_TESTS)
    add_executable(PnordeV0906DragTests tests/test_v0906_drag.cpp)
    target_compile_features(PnordeV0906DragTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0906DragTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0906DragTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0906DragTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0906DragTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.13.0: the PLAY tape, strum per chord, shapes of one chord, plain words (no JUCE).
option(PNORDE_BUILD_V1300_GUIDE_TESTS "Build v0.13.0 GUIDE tests" ON)
if(PNORDE_BUILD_V1300_GUIDE_TESTS)
    add_executable(PnordeV1300GuideTests tests/test_v1300_guide.cpp)
    target_compile_features(PnordeV1300GuideTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1300GuideTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1300GuideTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1300GuideTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1300GuideTests PRIVATE -Wall -Wextra)
    endif()
endif()
# v0.12.0: Euclidean rings, chord theory, voice leading, progressions (no JUCE).
option(PNORDE_BUILD_V1200_PROGRESSION_TESTS "Build v0.12.0 PROGRESSION tests" ON)
if(PNORDE_BUILD_V1200_PROGRESSION_TESTS)
    add_executable(PnordeV1200ProgressionTests tests/test_v1200_progression.cpp)
    target_compile_features(PnordeV1200ProgressionTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1200ProgressionTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1200ProgressionTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1200ProgressionTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1200ProgressionTests PRIVATE -Wall -Wextra)
    endif()
    # v0.15.0: the melody maker, and the arithmetic of chords, shapes and progressions.
    add_executable(PnordeV1500MelodyTests tests/test_v1500_melody.cpp)
    target_compile_features(PnordeV1500MelodyTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1500MelodyTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1500MelodyTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1500MelodyTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1500MelodyTests PRIVATE -Wall -Wextra)
    endif()
    # v0.19.0: what the double-click installer does with files (in a temporary folder of its own).
    if(WIN32)
        add_executable(PnordeV1900InstallerTests tests/test_v1900_installer.cpp)
        target_compile_features(PnordeV1900InstallerTests PRIVATE cxx_std_17)
        target_compile_options(PnordeV1900InstallerTests PRIVATE /utf-8 /W4)
    endif()
    # v0.17.0: the notes of the bass line and the ideas of the BASS tab.
    add_executable(PnordeV1700BassTests tests/test_v1700_bass.cpp)
    target_compile_features(PnordeV1700BassTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1700BassTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1700BassTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1700BassTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1700BassTests PRIVATE -Wall -Wextra)
    endif()
    # v0.21.0: which string, which fret, which finger
    add_executable(PnordeV2100FingeringTests tests/test_v2100_fingering.cpp)
    target_compile_features(PnordeV2100FingeringTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV2100FingeringTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV2100FingeringTests PRIVATE /utf-8 /W4)
    endif()
    add_executable(PnordeV1500TheoryTests tests/test_v1500_theory.cpp)
    target_compile_features(PnordeV1500TheoryTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1500TheoryTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1500TheoryTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1500TheoryTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1500TheoryTests PRIVATE -Wall -Wextra)
    endif()
endif()
# v0.11.0: RHYTHM generator, string tunings and capo.
option(PNORDE_BUILD_V1100_RHYTHM_TESTS "Build v0.11.0 RHYTHM tests" ON)
if(PNORDE_BUILD_V1100_RHYTHM_TESTS)
    add_executable(PnordeV1100RhythmTests tests/test_v1100_rhythm.cpp)
    target_compile_features(PnordeV1100RhythmTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1100RhythmTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1100RhythmTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1100RhythmTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1100RhythmTests PRIVATE -Wall -Wextra)
    endif()
    add_executable(PnordeV1100TuningTests tests/test_v1100_tunings.cpp)
    target_compile_features(PnordeV1100TuningTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1100TuningTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1100TuningTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1100TuningTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1100TuningTests PRIVATE -Wall -Wextra)
    endif()
endif()
# v0.10.0: PIANO (two-hand voicings, chord diagrams, strum diagrams).
option(PNORDE_BUILD_V1000_PIANO_TESTS "Build v0.10.0 PIANO tests" ON)
if(PNORDE_BUILD_V1000_PIANO_TESTS)
    add_executable(PnordeV1000PianoTests tests/test_v1000_piano.cpp)
    target_compile_features(PnordeV1000PianoTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV1000PianoTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV1000PianoTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV1000PianoTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV1000PianoTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.9: RENDER (whole-sequencer DRAG MIDI, new genres).
option(PNORDE_BUILD_V0909_RENDER_TESTS "Build v0.9.9 RENDER tests" ON)
if(PNORDE_BUILD_V0909_RENDER_TESTS)
    add_executable(PnordeV0909RenderTests tests/test_v0909_render.cpp)
    target_compile_features(PnordeV0909RenderTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0909RenderTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0909RenderTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0909RenderTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0909RenderTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.8: FLOW (instrument-locked strums, density flow, meters, hand offsets).
option(PNORDE_BUILD_V0908_FLOW_TESTS "Build v0.9.8 FLOW tests" ON)
if(PNORDE_BUILD_V0908_FLOW_TESTS)
    add_executable(PnordeV0908FlowTests tests/test_v0908_flow.cpp)
    target_compile_features(PnordeV0908FlowTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0908FlowTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0908FlowTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0908FlowTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0908FlowTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.9.7: HUMAN FEEL, THIS SONG patterns, COMPOSITION memory.
option(PNORDE_BUILD_V0907_FEEL_TESTS "Build v0.9.7 FEEL tests" ON)
if(PNORDE_BUILD_V0907_FEEL_TESTS)
    add_executable(PnordeV0907FeelTests tests/test_v0907_feel.cpp)
    target_compile_features(PnordeV0907FeelTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0907FeelTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0907FeelTests PRIVATE /utf-8 /W4)
        target_link_options(PnordeV0907FeelTests PRIVATE /STACK:8388608)
    else()
        target_compile_options(PnordeV0907FeelTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v0.8.2: HPPD performance settings.
option(PNORDE_BUILD_V0802_HPPD_TESTS "Build v0.8.2 HPPD performance-setting tests" ON)
if(PNORDE_BUILD_V0802_HPPD_TESTS)
    add_executable(PnordeV0802HppdTests tests/test_v0802_hppd.cpp)
    target_compile_features(PnordeV0802HppdTests PRIVATE cxx_std_17)
    target_include_directories(PnordeV0802HppdTests PRIVATE Source)
    if(MSVC)
        target_compile_options(PnordeV0802HppdTests PRIVATE /utf-8 /W4)
    else()
        target_compile_options(PnordeV0802HppdTests PRIVATE -Wall -Wextra)
    endif()
endif()

# v1.0.0 developer tool: how fast is PNORDE drawn on this computer? No test, it only measures (tests/speed_drawing.cpp).
# A Mac builds it twice. The second one draws the way JUCE does it by itself, to compare.
option(PNORDE_BUILD_SPEED_TEST "Build the program that measures how fast PNORDE is drawn" OFF)
if(PNORDE_BUILD_SPEED_TEST)
    set(pnorde_speed PnordeSpeed)
    if(APPLE)
        list(APPEND pnorde_speed PnordeSpeedOldMac)
    endif()
    foreach(one IN LISTS pnorde_speed)
        juce_add_console_app(${one} PRODUCT_NAME "${one}")
        juce_generate_juce_header(${one})
        target_sources(${one} PRIVATE tests/speed_drawing.cpp)
        target_link_libraries(${one} PRIVATE
            PnordeDreamSequencer
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_gui_extra
            juce::juce_recommended_config_flags)
        if(MSVC)
            target_link_options(${one} PRIVATE /STACK:8388608)
            target_compile_options(${one} PRIVATE /utf-8)
        endif()
    endforeach()
    if(APPLE)
        target_compile_options(PnordeSpeedOldMac PRIVATE "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/tests/old_mac_drawing.h\"")
    endif()
endif()

# v0.8.1 developer tool: loads the built VST3 like a DAW does and checks that
# opening, playing, closing and unloading never hangs or leaks.
# scripts/Test-HostLifecycle.ps1 configures and runs it.
option(PNORDE_BUILD_HOST_LIFECYCLE "Build the VST3 host lifecycle / leak test" OFF)
if(PNORDE_BUILD_HOST_LIFECYCLE)
    juce_add_console_app(PnordeHostLifecycle PRODUCT_NAME "PNORDE Host Lifecycle")
    juce_generate_juce_header(PnordeHostLifecycle)
    target_sources(PnordeHostLifecycle PRIVATE tools/host_lifecycle.cpp)
    target_include_directories(PnordeHostLifecycle PRIVATE Source)
    target_compile_definitions(PnordeHostLifecycle PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(PnordeHostLifecycle PRIVATE
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_recommended_config_flags
        psapi)
endif()
