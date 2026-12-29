#!/bin/bash
# ============================================================================
# install.sh - puts PNORDE into your own folders. No password needed, nothing outside of your home folder
# ============================================================================
# HOW TO USE IT
#   Close your DAW, open a terminal in this folder, and type:   bash install.sh
#   It copies what is beside it: the VST3 to ~/.vst3, the LV2 to ~/.lv2, the program to ~/.local/bin
#   To remove PNORDE, delete these files there.
# BE CAREFUL
#   A version you had before is kept in ~/.local/share/PNORDE-Backups. Songs and settings are not touched.
# (In the source code of PNORDE this file is scripts/install-linux.sh; build-linux.sh puts it into the download.)
# ============================================================================
set -euo pipefail
cd "$(dirname "$0")"
name="PNORDE - Dream Sequencer"
backup="$HOME/.local/share/PNORDE-Backups/$(date +%Y-%m-%d_%H-%M-%S)"
# put <what> <into which folder>
put() {
    [[ -e "$1" ]] || return 0
    mkdir -p "$2"
    if [[ -e "$2/$1" ]]; then mkdir -p "$backup"; mv "$2/$1" "$backup/"; fi
    cp -r "$1" "$2/"
    echo "$2/$1"
}
echo "PNORDE is now here:"
put "$name.vst3" "$HOME/.vst3"
put "$name.lv2" "$HOME/.lv2"
if [[ -f "$name" ]]; then
    put "$name" "$HOME/.local/bin"
    chmod +x "$HOME/.local/bin/$name"
    # so that it is in the menu of your programs
    mkdir -p "$HOME/.local/share/applications"
    cat > "$HOME/.local/share/applications/pnorde.desktop" <<END
[Desktop Entry]
Type=Application
Name=PNORDE - Dream Sequencer
Comment=Polyrhythmic MIDI sequencer
Exec="$HOME/.local/bin/$name"
Categories=AudioVideo;Audio;Midi;Sequencer;
END
fi
[[ ! -d "$backup" ]] || echo "The version from before: $backup"
