#!/bin/bash
#
# Runs the desktop simulator in real time, shown in a web page:
#
#   scripts/desktop/live_simulator.sh ROM_DIRECTORY [PORT]
#
# then open http://127.0.0.1:PORT/ (default port 8064). The page is served
# by boards/desktop/live/. The simulator's SD card is build/desktop-live-card,
# set up as the Pi's: the NeXT ROMs from ROM_DIRECTORY (and its subfolders)
# in its roms folder, disk images in disks. Choosing Reboot (or Shut Down) in
# the menu starts it again. Ctrl+C stops it. PRVSLY_SANITIZE=1 runs the build
# with AddressSanitizer and UndefinedBehaviorSanitizer
# (scripts/build/desktop.mk), which is slower than real time, so it is off by
# default here.
#
set -u

# The port the page is served on when none is given.
readonly DEFAULT_PORT=8064
# The jobs the simulator's build runs at once.
readonly BUILD_JOBS=4
# The sizes of a NeXT ROM image, in bytes: 64 KiB and 128 KiB. Any other
# .bin file in ROM_DIRECTORY is something else and stays out of the card.
readonly ROM_SMALL_BYTES=65536
readonly ROM_LARGE_BYTES=131072
# The pause between the simulator ending and starting again, in seconds.
readonly RESTART_PAUSE_SECONDS=1

tree_root=$(cd "$(dirname "$0")/../.." && pwd) || exit 1
rom_source=${1:-}
port=${2:-$DEFAULT_PORT}
card=$tree_root/build/desktop-live-card
sanitize=${PRVSLY_SANITIZE:-0}

# Runs the simulator's build in the tree with the arguments given.
desktop_make() {
    make -s -C "$tree_root" -f scripts/build/desktop.mk PRVSLY_SANITIZE="$sanitize" "$@"
}

# Copies every NeXT ROM image found under the folder $1 into the card.
copy_roms() {
    find "$1" -iname '*.bin' \( -size "${ROM_SMALL_BYTES}c" -o -size "${ROM_LARGE_BYTES}c" \) \
        -exec cp {} "$card/roms/" \;
}

# Runs the simulator once, serving the page on the port, with the card as
# its root. Its input is closed, so it never waits on the terminal.
run_simulator() {
    PRVSLY_SIM_LIVE=$port PRVSLY_CMDLINE="root=$card ${PRVSLY_CMDLINE:-}" "$simulator" < /dev/null
}

simulator=$tree_root/$(desktop_make print-program) || exit 1
desktop_make -j"$BUILD_JOBS" || exit 1

mkdir -p "$card/disks" "$card/roms"
if [ -n "$rom_source" ]; then
    copy_roms "$rom_source"
fi
cd "$card" || exit 1

# A Reboot or a Shut Down ends the simulator without an error, which starts
# it again. An error ends this script with the simulator's status.
for (( ; ; )); do
    run_simulator || exit
    echo "[live] restarting"
    sleep "$RESTART_PAUSE_SECONDS"
done
