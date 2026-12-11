#!/usr/bin/env bash
#
# Opens Raspberry Pi Imager with Previously's systems on offer, so it writes
# Previously onto a card. Raspberry Pi Imager is installed first where it is
# missing.
#
#   curl -fsSL https://previous.li/install-bm.sh | bash
#
# The line's script on previous.li is a pointer. It fetches this file from
# https://github.com/phranck/previously-bm/releases/latest/download/install.sh
# and runs it. Every release carries this file beside the list of its systems,
# previously-bm.rpi-imager-manifest (scripts/build/release.py), so the line
# always runs the newest release's script, and the script fetches the newest
# release's list.
#
# On macOS the Imager comes from Homebrew's cask where Homebrew is there, and
# otherwise from the disk image raspberrypi.com offers. On Linux an Imager on
# the PATH is used, and apt installs one where it has a package for it, as
# Raspberry Pi's own documentation says for Raspberry Pi OS. Any other system
# is told where the Imager is.
#
# Written to run straight off the network, so it carries everything it needs
# and reads no file beside itself. All the work sits in functions and nothing
# runs until `main` is called on the last line, so a download cut short
# executes nothing at all, and bash has read the whole script before anything
# runs. Every command that might ask a question gets /dev/null as its stdin, so
# none waits for an answer nobody sees behind the spinner. sudo reads its
# password from the terminal itself.
#
# It runs under the bash of macOS, which is version 3.2, so it uses nothing
# later versions brought.

set -euo pipefail

# The newest release's files. The address names no version, so it is whatever
# release is the latest.
readonly RELEASE_DOWNLOADS="https://github.com/phranck/previously-bm/releases/latest/download"
# The list of Previously's systems that the Imager opens (scripts/build/imager_manifest.py).
readonly MANIFEST_NAME="previously-bm.rpi-imager-manifest"

# Raspberry Pi Imager on macOS: the app's name, the folder an install puts it
# in, Homebrew's cask, and the disk image raspberrypi.com/software links to.
# A user may also keep the app in the Applications folder of their home.
readonly IMAGER_APP="Raspberry Pi Imager.app"
readonly APPLICATIONS="/Applications"
readonly IMAGER_CASK="raspberry-pi-imager"
readonly IMAGER_DMG_URL="https://downloads.raspberrypi.com/imager/imager_latest.dmg"

# Raspberry Pi Imager on Linux: its command, which its package installs under
# the same name.
readonly IMAGER_COMMAND="rpi-imager"

# Where the Imager is for every system, for the systems this cannot serve.
readonly IMAGER_PAGE="https://www.raspberrypi.com/software/"

# How long a started Imager on Linux has to still be running before it counts
# as started: `1` second, enough for one that finds no display to give up.
readonly START_SECONDS=1

# Where this run keeps what it downloads, the system's folder for temporary
# files without the slash macOS ends it with.
SCRATCH="${TMPDIR:-/tmp}"
readonly SCRATCH="${SCRATCH%/}"

# ---------------------------------------------------------------------------
# What the screen shows
#
# Only this script's own lines reach the terminal. What Homebrew, curl,
# hdiutil and apt print goes to a log file, which a failure names. Color and
# the spinner are for a terminal; piped into a file the same run writes plain
# lines, one per step. NO_COLOR is honored, as https://no-color.org asks.
# ---------------------------------------------------------------------------

# Made by main, so a download cut short leaves no file behind.
LOG=""

if [[ -t 1 ]]; then TERMINAL=true; else TERMINAL=false; fi
if [[ "$TERMINAL" == true && -z "${NO_COLOR:-}" ]]; then
  BOLD=$'\033[1m'; DIM=$'\033[2m'; RED=$'\033[31m'; GREEN=$'\033[32m'
  CYAN=$'\033[36m'; RESET=$'\033[0m'
else
  BOLD=""; DIM=""; RED=""; GREEN=""; CYAN=""; RESET=""
fi
readonly TERMINAL BOLD DIM RED GREEN CYAN RESET

readonly SPINNER=(⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏)
SPUN=0

# Clears the line the spinner is on, where there is one.
clear_line() {
  [[ "$TERMINAL" == true ]] && printf '\r\033[K'
  return 0
}

# One turn of the spinner beside what is happening now. Plain output has no
# line to redraw, so it writes nothing and the finished line says it all.
spin() {
  [[ "$TERMINAL" == true ]] || return 0
  printf '\r\033[K  %s%s%s %s' "$CYAN" "${SPINNER[SPUN % ${#SPINNER[@]}]}" "$RESET" "$1"
  SPUN=$((SPUN + 1))
}

done_line()    { clear_line; printf '  %s✓%s %s\n' "$GREEN" "$RESET" "$1"; }
already_line() { clear_line; printf '  %s✓ %s  already in place%s\n' "$DIM" "$1" "$RESET"; }
failed_line()  { clear_line; printf '  %s✗%s %s\n' "$RED" "$RESET" "$1"; }
detail()       { printf '    %s%s%s\n' "$DIM" "$1" "$RESET"; }

abort() {
  failed_line "$1"
  [[ -s "$LOG" ]] && detail "What the tools said is in ${LOG}"
  exit 1
}

banner() {
  printf '\n  %sPreviously%s\n' "$BOLD" "$RESET"
  printf '  %sNeXTSTEP on a Raspberry Pi, straight from the card.%s\n\n' "$DIM" "$RESET"
}

# Runs a command with its output in the log, nothing on its stdin, and the
# spinner beside it.
#
# $1 is what to show while it runs, and the rest is the command. Answers with
# the command's own status.
quietly() {
  local label="$1"
  shift
  "$@" < /dev/null >> "$LOG" 2>&1 &
  local pid=$!
  while kill -0 "$pid" 2> /dev/null; do
    spin "$label"
    sleep 0.1
  done
  wait "$pid"
}

# ---------------------------------------------------------------------------
# Leaving
#
# A disk image this run mounted is ejected again, and its download removed,
# however the run ends. The folder with the list stays, because the Imager
# reads the list after this script has handed it over.
# ---------------------------------------------------------------------------

# The folder the disk image is downloaded into and mounted under, while there
# is one.
DMG_FOLDER=""
# Where the disk image is mounted, while it is.
MOUNTED=""

clean_up() {
  if [[ -n "$MOUNTED" ]]; then
    hdiutil detach "$MOUNTED" -quiet < /dev/null >> "$LOG" 2>&1 || true
    MOUNTED=""
  fi
  if [[ -n "$DMG_FOLDER" ]]; then
    rm -rf "$DMG_FOLDER"
    DMG_FOLDER=""
  fi
}

on_exit() {
  local code=$?
  clear_line
  clean_up
  [[ $code -eq 130 ]] && printf '\n  %sInterrupted%s\n' "$BOLD" "$RESET"
  exit "$code"
}

on_interrupt() {
  # Leave through the exit handler with the conventional code for SIGINT.
  exit 130
}

trap on_exit EXIT
trap on_interrupt INT TERM

# ---------------------------------------------------------------------------
# Which system this is
# ---------------------------------------------------------------------------

# `macos` or `linux`, or the kernel's own name for any other.
system() {
  case "$(uname -s)" in
    Darwin) echo macos ;;
    Linux) echo linux ;;
    *) uname -s ;;
  esac
}

check_user() {
  [[ $EUID -ne 0 ]] || abort "Run this as your normal user, not as root. It uses sudo where it needs to."
}

# ---------------------------------------------------------------------------
# Raspberry Pi Imager on macOS
# ---------------------------------------------------------------------------

# The installed app's path, or nothing where there is none.
mac_imager() {
  local folder
  for folder in "$APPLICATIONS" "${HOME}/Applications"; do
    if [[ -d "${folder}/${IMAGER_APP}" ]]; then
      echo "${folder}/${IMAGER_APP}"
      return
    fi
  done
}

# The version of the app at $1, without the `v` its Info.plist puts before it,
# or nothing where it names none.
mac_imager_version() {
  local version
  version="$(defaults read "${1}/Contents/Info" CFBundleShortVersionString 2> /dev/null || true)"
  echo "${version#v}"
}

# The line that names the Imager, with its version where it has one.
imager_name() {
  if [[ -n "$1" ]]; then echo "Raspberry Pi Imager $1"; else echo "Raspberry Pi Imager"; fi
}

install_mac_imager_with_homebrew() {
  quietly "Installing Raspberry Pi Imager with Homebrew" brew install --cask "$IMAGER_CASK" \
    || abort "Homebrew could not install Raspberry Pi Imager."
}

install_mac_imager_from_dmg() {
  DMG_FOLDER="$(mktemp -d "${SCRATCH}/previously-bm-imager.XXXXXX")"
  local image="${DMG_FOLDER}/imager.dmg" mount="${DMG_FOLDER}/mount"
  quietly "Downloading Raspberry Pi Imager" curl -fsSL -o "$image" "$IMAGER_DMG_URL" \
    || abort "Could not download ${IMAGER_DMG_URL}."
  quietly "Installing Raspberry Pi Imager" \
    hdiutil attach -nobrowse -readonly -noautoopen -mountpoint "$mount" "$image" \
    || abort "Could not open the disk image of Raspberry Pi Imager."
  MOUNTED="$mount"
  [[ -d "${mount}/${IMAGER_APP}" ]] || abort "The disk image holds no ${IMAGER_APP}."
  quietly "Installing Raspberry Pi Imager" ditto "${mount}/${IMAGER_APP}" "${APPLICATIONS}/${IMAGER_APP}" \
    || abort "Could not copy Raspberry Pi Imager into ${APPLICATIONS}."
  clean_up
}

# Installs the Imager where there is none, and sets IMAGER to the app.
IMAGER=""
mac_install_imager() {
  IMAGER="$(mac_imager)"
  if [[ -n "$IMAGER" ]]; then
    already_line "$(imager_name "$(mac_imager_version "$IMAGER")")"
    return
  fi

  local how
  if command -v brew > /dev/null 2>&1; then
    install_mac_imager_with_homebrew
    how="installed with Homebrew"
  else
    install_mac_imager_from_dmg
    how="installed from raspberrypi.com"
  fi

  IMAGER="$(mac_imager)"
  [[ -n "$IMAGER" ]] || abort "Raspberry Pi Imager is still not in ${APPLICATIONS}."
  done_line "$(imager_name "$(mac_imager_version "$IMAGER")"), ${how}"
}

# Opens the list at $1 in the Imager, as a double-click on it does. A running
# Imager takes the list as well.
mac_open_imager() {
  open -a "$IMAGER" "$1" < /dev/null >> "$LOG" 2>&1 \
    || abort "Could not open Raspberry Pi Imager."
}

# ---------------------------------------------------------------------------
# Raspberry Pi Imager on Linux
# ---------------------------------------------------------------------------

# The version of the Imager's package, or nothing where no package says.
linux_imager_version() {
  local version
  version="$(dpkg-query -W -f='${Version}' "$IMAGER_COMMAND" 2> /dev/null || true)"
  echo "${version%%-*}"
}

# Whether apt has a package for the Imager to install.
apt_offers_imager() {
  command -v apt-cache > /dev/null 2>&1 || return 1
  local candidate
  candidate="$(apt-cache policy "$IMAGER_COMMAND" 2> /dev/null | sed -n 's/^ *Candidate: *//p')"
  [[ -n "$candidate" && "$candidate" != "(none)" ]]
}

# Asks for the sudo password once, before the spinner starts, because sudo
# writes its prompt to the terminal itself and a spinner would draw over it.
# A user that needs no password sees nothing here at all.
check_sudo() {
  sudo -n true 2> /dev/null && return 0
  printf '  %sThe next step needs sudo.%s\n' "$DIM" "$RESET"
  sudo -v || abort "sudo did not let this run."
}

linux_install_imager() {
  if command -v "$IMAGER_COMMAND" > /dev/null 2>&1; then
    already_line "$(imager_name "$(linux_imager_version)")"
    return
  fi

  if ! apt_offers_imager; then
    failed_line "Raspberry Pi Imager is not installed, and this system has no package for it."
    detail "${IMAGER_PAGE} has it. Run this again once it is installed."
    exit 1
  fi

  check_sudo
  quietly "Installing Raspberry Pi Imager with apt" \
    sudo DEBIAN_FRONTEND=noninteractive LC_ALL=C.UTF-8 apt-get install -y -qq "$IMAGER_COMMAND" \
    || abort "apt could not install Raspberry Pi Imager."
  command -v "$IMAGER_COMMAND" > /dev/null 2>&1 || abort "apt installed no ${IMAGER_COMMAND}."
  done_line "$(imager_name "$(linux_imager_version)"), installed with apt"
}

# Starts the Imager with the list at $1, apart from this terminal, so closing
# it leaves the Imager open. What it prints goes nowhere, because it keeps
# printing after this script has removed its log.
linux_open_imager() {
  nohup "$IMAGER_COMMAND" --repo "$1" < /dev/null > /dev/null 2>&1 &
  local pid=$!
  sleep "$START_SECONDS"
  kill -0 "$pid" 2> /dev/null || abort "Raspberry Pi Imager did not start. It needs a desktop to show its window on."
}

# ---------------------------------------------------------------------------
# The list of Previously's systems
# ---------------------------------------------------------------------------

# Where fetch_manifest left the list.
MANIFEST=""

fetch_manifest() {
  local folder url="${RELEASE_DOWNLOADS}/${MANIFEST_NAME}"
  folder="$(mktemp -d "${SCRATCH}/previously-bm.XXXXXX")"
  MANIFEST="${folder}/${MANIFEST_NAME}"
  quietly "Downloading the list of Previously's systems" curl -fsSL -o "$MANIFEST" "$url" \
    || abort "Could not download ${url}."
  done_line "The list of Previously's systems"
}

usage() {
  cat << 'EOF'
Usage: install.sh

Opens Raspberry Pi Imager with Previously's systems on offer, so it writes
Previously onto a card. Raspberry Pi Imager is installed first where it is
missing: on macOS with Homebrew, or from raspberrypi.com where there is no
Homebrew, and on Linux with apt.
EOF
}

main() {
  case "${1:-}" in
    --help | -h)
      usage
      return
      ;;
    "") ;;
    *) abort "Unknown option: ${1}. Try --help." ;;
  esac

  local here
  here="$(system)"
  case "$here" in
    macos | linux) ;;
    *)
      failed_line "This runs on macOS and Linux, not on ${here}."
      detail "Raspberry Pi Imager for ${here} is at ${IMAGER_PAGE}"
      detail "Open ${RELEASE_DOWNLOADS}/${MANIFEST_NAME} with it."
      exit 1
      ;;
  esac

  LOG="$(mktemp "${SCRATCH}/previously-bm-install.XXXXXX")"
  check_user
  banner
  if [[ "$here" == macos ]]; then mac_install_imager; else linux_install_imager; fi
  fetch_manifest
  if [[ "$here" == macos ]]; then mac_open_imager "$MANIFEST"; else linux_open_imager "$MANIFEST"; fi
  done_line "Raspberry Pi Imager is open with Previously's systems"
  rm -f "$LOG"

  printf '\n  Choose your Raspberry Pi, then the system you want, then the card.\n\n'
}

main "$@"
