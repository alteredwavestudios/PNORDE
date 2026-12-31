#!/bin/bash
# ============================================================================
# build-mac.sh - builds PNORDE on a Mac, runs the tests, and packs it for other people
# ============================================================================
# WHAT IT DOES
#   1. builds the AU (Logic, GarageBand), the VST3, the LV2 and the program, each for Apple Silicon AND Intel in one file
#   2. runs every test, and Apple's own check of the AU (auval)
#   3. signs them for "this computer only" and packs them: build-mac/dist/PNORDE-Mac.zip
# HOW TO USE IT
#   You need Xcode, CMake and Ninja (brew install cmake ninja). In a terminal, in the folder of PNORDE:
#     bash scripts/build-mac.sh                 everything
#     bash scripts/build-mac.sh --only PnordeV2200RatchetTests     one test (or a few), with every word it says, to find a mistake
#     bash scripts/build-mac.sh --only PnordeV2200RatchetTests --copy     and pack PNORDE all the same: a copy to try out, when the other tests have passed before
#     bash scripts/build-mac.sh --install       and copy the plug-ins into your own plug-in folders (needed for auval)
#     bash scripts/build-mac.sh --speed         only measures how fast PNORDE is drawn, the old and the new way (tests/speed_drawing.cpp)
#   JUCE_PATH=/path/to/JUCE uses a JUCE you have already.
# BE CAREFUL
#   PNORDE is written on Windows. Until somebody has used it in a DAW on a Mac, call the Mac version "untested".
#   The signature is not one from Apple's developer programme, so people have to allow PNORDE once (READ ME in the ZIP).
# ============================================================================
set -euo pipefail
cd "$(dirname "$0")/.."
build=build-mac
name="PNORDE - Dream Sequencer"
made="$build/PnordeDreamSequencer_artefacts/Release"
install=no; only=; speed=no; copy=no
while [[ $# -gt 0 ]]; do case "$1" in --install) install=yes;; --speed) speed=yes;; --copy) copy=yes;; --only) only="$2"; shift;; esac; shift; done
[[ "$(uname)" == "Darwin" ]] || { echo "This script is for a Mac. On Windows: scripts/Build-And-Test.ps1"; exit 1; }
[[ -n "${JUCE_PATH:-}" || -d third_party/JUCE/modules ]] || git submodule update --init --depth 1 third_party/JUCE

echo "[1/4] Build"
# The same switches as in Build-And-Test.ps1: every PNORDE_BUILD_..._TESTS in CMakeLists.txt.
switches=(); while read -r one; do switches+=("-D$one=ON"); done < <(grep -oE '^option\(PNORDE_BUILD_[A-Z0-9_]+_TESTS' CMakeLists.txt | sed 's/option(//')
[[ $speed == no ]] || switches+=(-DPNORDE_BUILD_SPEED_TEST=ON)
fast=$(command -v ccache || true)            # ccache, if you have it: what was built before is not built again
# -w: no warnings here, so an error is easy to see (Visual Studio shows the warnings). -k 0: go on after an error, to see all of them.
cmake -S . -B "$build" -G Ninja ${fast:+"-DCMAKE_CXX_COMPILER_LAUNCHER=$fast" "-DCMAKE_OBJCXX_COMPILER_LAUNCHER=$fast"} -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-w -DCMAKE_OBJCXX_FLAGS=-w "${switches[@]}" ${JUCE_PATH:+"-DPNORDE_JUCE_DIR=$JUCE_PATH"}
failed=()
# How many files at the same time: every one needs up to 3 GB of memory. With too little of it a Mac gets very slow.
jobs=$(( $(sysctl -n hw.memsize) / 3000000000 )); [[ $jobs -ge 1 ]] || jobs=1; [[ $jobs -le $(sysctl -n hw.ncpu) ]] || jobs=$(sysctl -n hw.ncpu)
if [[ $speed == yes ]]; then
    cmake --build "$build" --parallel $jobs --target PnordeSpeed PnordeSpeedOldMac
    for way in PnordeSpeedOldMac PnordeSpeed; do "$(find "$build" -type f -perm +111 -name "$way" | head -1)" --window yes --kinds yes --shots "$build/speed/$way"; done
    exit 0
fi
tests=(); while read -r test where; do [[ "$test" == Pnorde* && "$where" != windows ]] && tests+=("$test"); done < tests/all-tests.txt
[[ -z "$only" ]] || tests=($only)
cmake --build "$build" --parallel $jobs --target PnordeDreamSequencer_AU PnordeDreamSequencer_VST3 PnordeDreamSequencer_LV2 PnordeDreamSequencer_Standalone "${tests[@]}" -- -k 0 || failed+=("the build")      # the other tests still run

echo "[2/4] Test"
lines=20; [[ -z "$only" ]] || lines=300      # how much of a failed test is shown
ulimit -s hard || true                       # some tests need much room for their own lists
mkdir -p "$build/test-logs"                  # a test that hangs is stopped after 20 minutes (alarm)
for test in "${tests[@]}"; do
    exe=$(find "$build" -type f -perm +111 -name "$test" | head -1)
    if [[ -n "$exe" ]] && perl -e 'alarm 1200; exec @ARGV' "$exe" > "$build/test-logs/$test.txt" 2>&1; then echo "PASS: $test"
    else code=$?; echo "FAIL: $test ($code)"; grep -m 20 'FAIL' "$build/test-logs/$test.txt" || true; echo "  ... the end of it:"; tail -$lines "$build/test-logs/$test.txt" 2>/dev/null || true; failed+=("$test")
        [[ $code -lt 128 || $code == 142 ]] || perl -e 'alarm 300; exec @ARGV' lldb -b -o run -k "bt all" -k quit "$exe" 2>&1 | tail -90 || true      # it crashed: where? (142 = it was too slow)
    fi
done
rm -rf "$build/program-test"; mkdir -p "$build/program-test"
"$made/Standalone/$name.app/Contents/MacOS/$name" "--self-test=$PWD/$build/program-test" || failed+=("the program itself")
cat "$build/program-test/result.txt" || true
for part in "AU/$name.component" "VST3/$name.vst3" "Standalone/$name.app"; do
    lipo -info "$made/$part/Contents/MacOS/$name" | grep -q "x86_64" && lipo -info "$made/$part/Contents/MacOS/$name" | grep -q "arm64" || failed+=("$part is not for both kinds of Mac")
done
lv2="$made/LV2/$name.lv2/lib$name.so"
lipo -info "$lv2" | grep -q "x86_64" && lipo -info "$lv2" | grep -q "arm64" || failed+=("the LV2 is not for both kinds of Mac")

echo "[3/4] Sign"
# An LV2 is only a folder for a Mac: the file inside is signed.
for part in "AU/$name.component" "VST3/$name.vst3" "LV2/$name.lv2/lib$name.so" "Standalone/$name.app"; do
    codesign --force --deep --sign - "$made/$part" && codesign --verify --strict "$made/$part" || failed+=("the signature of $part")
done
if [[ $install == yes ]]; then
    mkdir -p ~/Library/Audio/Plug-Ins/{Components,VST3,LV2}
    ditto "$made/AU/$name.component" ~/Library/Audio/Plug-Ins/Components/"$name.component"
    ditto "$made/VST3/$name.vst3" ~/Library/Audio/Plug-Ins/VST3/"$name.vst3"
    killall -9 AudioComponentRegistrar 2>/dev/null || true
    auval -v aumu PnDr AlWS || failed+=("auval, Apple's check of the AU")
fi
[[ ${#failed[@]} -eq 0 ]] || { printf 'FAILED: %s\n' "${failed[@]}"; exit 1; }
[[ -z "$only" ]] || echo "PASSED: $only"
[[ -z "$only" || $copy == yes ]] || exit 0

echo "[4/4] Pack"
pack="$build/dist/PNORDE for Mac"; rm -rf "$build/dist"; mkdir -p "$pack/Licences"
for part in "AU/$name.component" "VST3/$name.vst3" "LV2/$name.lv2" "Standalone/$name.app"; do ditto "$made/$part" "$pack/$(basename "$part")"; done
juce="${JUCE_PATH:-third_party/JUCE}"
cp NOTICE.md LICENSE THIRD_PARTY_NOTICES.md third_party_licenses/Audiowide-OFL.txt "$pack/Licences/"
for font in ChakraPetch JetBrainsMono; do cp "third_party/fonts/$font/OFL.txt" "$pack/Licences/$font-OFL.txt"; done
find "$juce/modules" "$juce/LICENSE.md" -type f \( -name COPYING -o -name 'LICENSE*' \) | grep -vE '/(AAX|asio|oboe|typescript)/' | while read -r file; do
    where=${file#"$juce"/}; cp "$file" "$pack/Licences/JUCE - ${where//\//_}.txt"; done
cp docs/MAC.md "$pack/READ ME.md"
(cd "$build/dist" && ditto -c -k --keepParent "PNORDE for Mac" PNORDE-Mac.zip)
[[ -n "$only" ]] || echo "ALL TESTS PASSED."
echo "Ready: $build/dist/PNORDE-Mac.zip"
