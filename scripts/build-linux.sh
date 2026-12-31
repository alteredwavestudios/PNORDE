#!/bin/bash
# ============================================================================
# build-linux.sh - builds PNORDE on Linux, runs the tests, and packs it for other people
# ============================================================================
# WHAT IT DOES
#   1. builds the VST3, the LV2 and the program
#   2. runs every test, on a screen that nobody sees (xvfb)
#   3. packs them: build-linux/dist/PNORDE-VST3-Linux.tar.gz, -LV2-, -Standalone-, and one with everything
# HOW TO USE IT
#   In a terminal, in the folder of PNORDE:
#     bash scripts/build-linux.sh --packages    first, once: installs what is needed (Ubuntu, Debian, Mint; asks for your password)
#     bash scripts/build-linux.sh               everything
#     bash scripts/build-linux.sh --only PnordeV2200RatchetTests     one test, to find a mistake
#     bash scripts/build-linux.sh --speed       only measures how fast PNORDE is drawn (tests/speed_drawing.cpp), at two sizes of the screen's points
#     bash scripts/build-linux.sh --install     and copy the plug-ins into your own folders (~/.vst3, ~/.lv2, ~/.local/bin)
#   JUCE_PATH=/path/to/JUCE uses a JUCE you have already.
# BE CAREFUL
#   A program made on a new Linux does not start on an older one. What is given to other people is made on Ubuntu 22.04
#   (.github/workflows/linux.yml). Until somebody has used it in a DAW on Linux, call the Linux version "untested".
# ============================================================================
set -euo pipefail
cd "$(dirname "$0")/.."
build=build-linux
name="PNORDE - Dream Sequencer"
made="$build/PnordeDreamSequencer_artefacts/Release"
[[ "$(uname)" == "Linux" ]] || { echo "This script is for Linux. Windows: scripts/Build-And-Test.ps1, Mac: scripts/build-mac.sh"; exit 1; }
if [[ "${1:-}" == "--packages" ]]; then
    sudo apt-get update
    sudo apt-get install -y gdb clang cmake ninja-build pkg-config git xvfb fonts-dejavu-core libasound2-dev libjack-jackd2-dev ladspa-sdk libfreetype-dev \
        libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libxi-dev \
        libegl-dev libglu1-mesa-dev mesa-common-dev
    exit 0
fi
install=no; only=; speed=no
while [[ $# -gt 0 ]]; do case "$1" in --install) install=yes;; --speed) speed=yes;; --only) only="$2"; shift;; esac; shift; done
[[ -n "${JUCE_PATH:-}" || -d third_party/JUCE/modules ]] || git submodule update --init --depth 1 third_party/JUCE

echo "[1/3] Build"
# The same switches as in Build-And-Test.ps1: every PNORDE_BUILD_..._TESTS in CMakeLists.txt.
switches=(); while read -r one; do switches+=("-D$one=ON"); done < <(grep -oE '^option\(PNORDE_BUILD_[A-Z0-9_]+_TESTS' CMakeLists.txt | sed 's/option(//')
[[ $speed == no ]] || switches+=(-DPNORDE_BUILD_SPEED_TEST=ON)
fast=$(command -v ccache || true)            # ccache, if you have it: what was built before is not built again
# -w: no warnings here, so an error is easy to see (Visual Studio shows the warnings). -k 0: go on after an error, to see all of them.
cmake -S . -B "$build" -G Ninja ${fast:+"-DCMAKE_CXX_COMPILER_LAUNCHER=$fast" "-DCMAKE_OBJCXX_COMPILER_LAUNCHER=$fast"} -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS=-w -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ "${switches[@]}" ${JUCE_PATH:+"-DPNORDE_JUCE_DIR=$JUCE_PATH"}
if [[ $speed == yes ]]; then
    cmake --build "$build" --target PnordeSpeed
    for sharp in 1 2; do xvfb-run -a -s "-screen 0 2560x1600x24" "$(find "$build" -type f -executable -name PnordeSpeed | head -1)" --window yes --kinds yes --sharp $sharp; done
    exit 0
fi
failed=()
tests=(); while read -r test where; do [[ "$test" == Pnorde* && "$where" != windows ]] && tests+=("$test"); done < tests/all-tests.txt
[[ -z "$only" ]] || tests=($only)
cmake --build "$build" --target PnordeDreamSequencer_VST3 PnordeDreamSequencer_LV2 PnordeDreamSequencer_Standalone "${tests[@]}" -- -k 0 || failed+=("the build")      # the other tests still run

echo "[2/3] Test"
ulimit -s 65536 2>/dev/null || true          # some tests need much room for their own lists
mkdir -p "$build/test-logs"                  # a test that hangs is stopped after 20 minutes (alarm)
for test in "${tests[@]}"; do
    exe=$(find "$build" -type f -executable -name "$test" | head -1)
    if [[ -n "$exe" ]] && perl -e 'alarm 1200; exec @ARGV' xvfb-run -a -s "-screen 0 2560x1600x24" "$exe" > "$build/test-logs/$test.txt" 2>&1; then echo "PASS: $test"
    else code=$?; echo "FAIL: $test ($code)"; grep -m 20 'FAIL' "$build/test-logs/$test.txt" || true; echo "  ... the end of it:"; tail -20 "$build/test-logs/$test.txt" 2>/dev/null || true; failed+=("$test")
        [[ $code -lt 128 || $code == 142 ]] || perl -e 'alarm 300; exec @ARGV' xvfb-run -a gdb -batch -ex run -ex "bt 40" -ex "info threads" "$exe" 2>&1 | tail -70 || true      # it crashed: where? (142 = it was too slow)
    fi
done
if [[ -n "$only" ]]; then [[ ${#failed[@]} -eq 0 ]] && echo "PASSED: $only" && exit 0; exit 1; fi
rm -rf "$build/program-test"; mkdir -p "$build/program-test"
xvfb-run -a -s "-screen 0 2560x1600x24" "$made/Standalone/$name" "--self-test=$PWD/$build/program-test" || failed+=("the program itself")
cat "$build/program-test/result.txt" || true
# PNORDE never goes online: the library for web addresses must not be in it, and `socket` leads nowhere (PnordeNoInternet.cpp).
# And it says which system libraries it needs at least. Newer than Ubuntu 22.04 / Mint 21 (GLIBC 2.35, GLIBCXX 3.4.30) = it does not start there.
newest() { objdump -T "$1" | grep -oE "$2_[0-9.]+" | sort -uV | tail -1; }
for file in "$made/VST3/$name.vst3/Contents/"*-linux/"$name.so" "$made/LV2/$name.lv2/"*.so "$made/Standalone/$name"; do
    if ldd "$file" | grep -qi 'not found\|libcurl\|webkit'; then echo "FAIL: libraries of $file"; ldd "$file"; failed+=("libraries of $file"); fi
    if nm -D --undefined-only "$file" | grep -qw socket; then echo "FAIL: PNORDE could go online: $file"; failed+=("internet in $file"); fi
    c=$(newest "$file" GLIBC); cpp=$(newest "$file" GLIBCXX); echo "$(basename "$file") needs $c and $cpp"
    if [[ "$(printf '%s\n' "$c" GLIBC_2.35 | sort -V | tail -1)" != GLIBC_2.35 || "$(printf '%s\n' "$cpp" GLIBCXX_3.4.30 | sort -V | tail -1)" != GLIBCXX_3.4.30 ]]; then
        echo "WARNING: this file does not start on Ubuntu 22.04 and Mint 21"; [[ "${CI:-}" != true ]] || failed+=("too new: $file"); fi
done
[[ ${#failed[@]} -eq 0 ]] || { printf 'FAILED: %s\n' "${failed[@]}"; exit 1; }

echo "[3/3] Pack"
rm -rf "$build/dist"
juce="${JUCE_PATH:-third_party/JUCE}"
# pack <name of the file> <part> <part> ...
pack() {
    local to="$build/dist/$1/PNORDE for Linux" file="$1"; shift; mkdir -p "$to/Licences"
    for part in "$@"; do cp -r "$made/$part" "$to/"; done
    cp NOTICE.md LICENSE THIRD_PARTY_NOTICES.md third_party_licenses/Audiowide-OFL.txt "$to/Licences/"
    for font in ChakraPetch JetBrainsMono; do cp "third_party/fonts/$font/OFL.txt" "$to/Licences/$font-OFL.txt"; done
    find "$juce/modules" "$juce/LICENSE.md" -type f \( -name COPYING -o -name 'LICENSE*' \) | grep -vE '/(AAX|AU|asio|oboe|typescript)/' | while read -r licence; do
        where=${licence#"$juce"/}; cp "$licence" "$to/Licences/JUCE - ${where//\//_}.txt"; done
    cp docs/LINUX.md "$to/READ ME.md"; cp scripts/install-linux.sh "$to/install.sh"; chmod +x "$to/install.sh"
    tar -C "$build/dist/$file" -czf "$build/dist/$file.tar.gz" "PNORDE for Linux"
}
pack PNORDE-VST3-Linux "VST3/$name.vst3"
pack PNORDE-LV2-Linux "LV2/$name.lv2"
pack PNORDE-Standalone-Linux "Standalone/$name"
pack PNORDE-Linux "VST3/$name.vst3" "LV2/$name.lv2" "Standalone/$name"
[[ $install == no ]] || bash "$build/dist/PNORDE-Linux/PNORDE for Linux/install.sh"
echo "ALL TESTS PASSED. Ready: $build/dist"
