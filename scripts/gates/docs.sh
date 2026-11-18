#!/bin/bash
#
# The documentation gate: Doxygen (Doxyfile) over the code that meets the
# bar (bar_files.sh) for a board. Exits non-zero if a file, type, function,
# member, parameter or enumerator is not documented, or a comment is
# malformed.
#
#   scripts/gates/docs.sh pi4|pi5|desktop
#
# A Pi's libraries have to be built, as for tidy.sh. Needs Doxygen
# (brew install doxygen).
#

set -u

source "$(dirname "$0")/bar_files.sh"

DOXYGEN=${DOXYGEN:-doxygen}
if ! command -v "$DOXYGEN" >/dev/null; then
    echo "No Doxygen (brew install doxygen, or set DOXYGEN)." >&2
    exit 2
fi

bar_files || exit 2
files=(${bar_sources[@]+"${bar_sources[@]}"} ${bar_headers[@]+"${bar_headers[@]}"} ${bar_c_headers[@]+"${bar_c_headers[@]}"})

# Doxygen says nothing about a file without its own comment block, so that
# is checked here.
status=0
for file in "${files[@]}"; do
    if ! grep -q '@file' "$file"; then
        echo "$file: error: the file has no @file comment block." >&2
        status=1
    fi
done

# Each board's driver declares the same names (kms::Hvs, kms::Display,
# FromBus()), so Doxygen reads the board's own driver and none of the
# other's, with the board's RASPPI picking its parts of the shared files,
# as the build does.
other=$([ "$BOARD" = pi4 ] && echo pi5 || echo pi4)
input=()
for file in "${files[@]}"; do
    case "$file" in
        boards/raspberry-pi/display/$other/*) ;;
        *) input+=("$file") ;;
    esac
done

# A Pi's Circle options, as its configure wrote them (circle_options.py).
options=""
if [ "$BOARD" != desktop ]; then
    options=$(printf 'PREDEFINED += RASPPI=%s\n' "${BOARD#pi}"; python3 scripts/gates/circle_options.py "$BOARD") || exit 2
fi

output=$(mktemp -d /tmp/prvsly-docs.XXXXXX)
{
    cat scripts/gates/Doxyfile
    [ -n "$options" ] && printf '%s\n' "$options"
    printf 'INPUT = %s\n' "${input[*]}"
    printf 'OUTPUT_DIRECTORY = %s\n' "$output"
} | "$DOXYGEN" - || status=1
# Doxygen warns about no undocumented enumerator, anonymous enum or member of
# an anonymous type, so its XML is checked for them here.
python3 scripts/gates/undocumented_values.py "$output/xml" || status=1
command rm -rf "$output"

if [ "$status" -eq 0 ]; then
    echo "Doxygen ($BOARD): the bar's ${#input[@]} files are documented completely."
fi
exit "$status"
