#!/bin/bash
#
# Sourced by the bar's gates (tidy.sh, docs.sh) with a board: the files
# that meet the bar for code quality, as the board's build names them
# ("print-bar-files": scripts/build/kernel.mk's PRVSLY_BAR_FILES for a Pi's
# test build, scripts/build/desktop.mk's for the desktop simulator), sorted
# into C++ sources, C++ headers and C headers. A module's .hpp headers are
# C++ and its .h headers C, shared with the port's C.
#
# After sourcing, ROOT is the tree's root and the working directory, BOARD
# the board (pi4, pi5 or desktop), and the toolchain is on the PATH.
# kernel_make runs the board's build, scripts/build/kernel.mk for a Pi's test
# build or scripts/build/desktop.mk, and bar_files fills the arrays
# bar_sources, bar_headers and bar_c_headers. A Pi's libraries have to be
# built: "make pi4" or "make pi5", or "make check".
#

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
cd "$ROOT" || exit 2

BOARD=${1:-}
case "$BOARD" in
    pi4|pi5|desktop) ;;
    *) echo "Usage: $0 pi4|pi5|desktop" >&2; exit 2 ;;
esac

PATH="$(make -s print-toolchain-bin):$PATH"
export PATH

# Analysis needs the compiler flags without a cache executable or writes
# to dependency files. These overrides affect only command introspection.
kernel_make() {
    if [ "$BOARD" = desktop ]; then
        make -s -f scripts/build/desktop.mk PRVSLY_CCACHE= "$@"
    else
        make -s -f scripts/build/kernel.mk BOARD="$BOARD" PRVSLY_TEST_API=1 \
            PRVSLY_CCACHE= PRVSLY_DEPENDENCY_FLAGS= PRVSLY_KEEP_DEPENDENCIES= "$@"
    fi
}

# The files given as a regular expression for clang-tidy's --header-filter.
header_filter() {
    printf '(^|/)(%s)$' "$(printf '%s\n' "$@" | sed 's/[.]/[.]/g' | paste -sd '|' -)"
}

bar_files() {
    local files file
    # A generator that has to run first echoes "  GEN   <file>" before the list,
    # and its file is no part of the bar.
    files=$(kernel_make print-bar-files 2>/dev/null | grep -v '^  [A-Z][A-Z]* ')
    if [ -z "$files" ]; then
        echo "print-bar-files names no files (are the $BOARD's libraries built? make $BOARD)" >&2
        return 2
    fi
    bar_sources=()
    bar_headers=()
    bar_c_headers=()
    for file in $files; do
        case "$file" in
            *.cpp) bar_sources+=("$file") ;;
            *.hpp) bar_headers+=("$file") ;;
            *.h) bar_c_headers+=("$file") ;;
        esac
    done
}
