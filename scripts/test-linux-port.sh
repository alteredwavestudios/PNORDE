#!/bin/bash
# ============================================================================
# test-linux-port.sh - does the MIDI port of the PNORDE MIDI CABLE work on a real Linux?
# ============================================================================
# WHAT IT DOES
#   The port needs the sequencer of ALSA. Every Linux for the desktop has it, but GitHub's computers do not: their system is
#   made without any sound. So this starts a small virtual computer with the normal kernel of Ubuntu, and runs group j of
#   tests/test_beta3_cable.cpp there: another program finds the port, connects with it and counts what PNORDE plays.
#   Then the same through snd-virmidi, the go-between for DAWs that only open raw MIDI devices (REAPER, Bitwig).
# WHO USES IT
#   .github/workflows/linux.yml. On your own Linux you do not need it: there, build-linux.sh runs the same test directly.
# HOW TO USE IT
#   bash scripts/build-linux.sh               first
#   bash scripts/test-linux-port.sh           for Ubuntu. It asks for your password, and installs qemu
# HOW IT WORKS
#   The kernel is only unpacked into a folder, never installed. The virtual computer sees the files of this one, but it cannot
#   change them. What it writes is gone when it is switched off.
# ============================================================================
set -euo pipefail
cd "$(dirname "$0")/.."
exe=$(find "$PWD/build-linux" -type f -executable -name PnordeBeta3CableTests | head -1)
[[ -n "$exe" ]] || { echo "Please run scripts/build-linux.sh first."; exit 1; }
sudo apt-get install -y --no-install-recommends qemu-system-x86 busybox-static kmod cpio zstd
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "The normal kernel of this Ubuntu"
version=$(apt-cache depends linux-image-generic | grep -oE 'linux-image-[0-9][^ ]*-generic' | sed 's/linux-image-//;q')
echo "  $version"
mkdir -p "$work/kernel" "$work/first/modules" "$work/first/bin"
(cd "$work" && apt-get download "linux-image-$version" "linux-modules-$version" "linux-modules-extra-$version" && for package in *.deb; do dpkg -x "$package" kernel; done)
depmod -b "$work/kernel" "$version"

echo "The first files of the virtual computer: the parts of the kernel for the shared folder and for MIDI"
number=100
for module in 9pnet_virtio 9p snd-seq snd-virmidi; do
    while read -r what file _; do
        [[ "$what" == insmod ]] || continue      # "builtin": it is in the kernel already
        name=$(basename "$file" .zst)
        compgen -G "$work/first/modules/*-$name" > /dev/null && continue      # two of them need the same one
        to="$work/first/modules/$((number++))-$name"
        if [[ "$file" == *.zst ]]; then zstd -dqc "$file" > "$to"; else cp "$file" "$to"; fi
    done < <(modprobe -d "$work/kernel" -S "$version" --show-depends "$module")
done
ls "$work/first/modules"
cp "$(command -v busybox)" "$work/first/bin/busybox"
cat > "$work/first/init" <<END
#!/bin/busybox sh
b=/bin/busybox
\$b mkdir -p /proc /sys /dev /new
\$b mount -t proc proc /proc; \$b mount -t sysfs sysfs /sys; \$b mount -t devtmpfs devtmpfs /dev
for module in /modules/*; do case \$module in *snd-virmidi.ko) more="index=-2 midi_devs=1";; *) more="";; esac; \$b insmod \$module \$more; done      # as in docs/LINUX.md
\$b mount -t 9p -o trans=virtio,version=9p2000.L,cache=loose,msize=262144,ro everything /new || echo "NO SHARED FOLDER"
for folder in proc sys dev; do \$b mount -o bind /\$folder /new/\$folder; done
for folder in tmp run; do \$b mount -t tmpfs tmpfs /new/\$folder; done
\$b chmod 1777 /new/tmp
\$b chroot /new /bin/bash -c 'export HOME=/tmp XDG_RUNTIME_DIR=/tmp PATH=/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin; cd /tmp; uname -r; ls -l /dev/snd; ulimit -s 65536; xvfb-run -a "$exe" --only j; echo "ANSWER \$?"'
\$b poweroff -f
END
chmod +x "$work/first/init"
(cd "$work/first" && find . | cpio -o -H newc --quiet | gzip) > "$work/first.gz"

echo "Start it"
mkdir -p build-linux/test-logs
said=build-linux/test-logs/port.txt
sudo timeout 600 qemu-system-x86_64 -accel kvm -accel tcg -cpu max -smp 2 -m 4096 -nographic -no-reboot \
    -kernel "$work/kernel/boot/vmlinuz-$version" -initrd "$work/first.gz" -append "console=ttyS0 quiet panic=-1" \
    -virtfs local,path=/,mount_tag=everything,security_model=none,readonly=on,multidevs=remap < /dev/null | tee "$said" || true
if grep -q "ANSWER 0" "$said" && grep -q "the real port:" "$said" && grep -q "as REAPER hears it" "$said" && ! grep -q SKIPPED "$said"; then echo "PASSED: the MIDI port on a real Linux"; else echo "FAIL: the MIDI port on a real Linux"; exit 1; fi
