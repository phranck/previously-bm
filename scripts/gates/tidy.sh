#!/bin/bash
#
# Runs clang-tidy over the code that meets the bar for code quality
# (bar_files.sh) for a board: SEI CERT C and C++, for C++ the C++ Core
# Guidelines, and clang's check that each documentation comment matches
# what it documents (-Wdocumentation). Exits non-zero on any finding.
#
#   scripts/gates/tidy.sh pi4|pi5|desktop
#
# Each C++ source is checked with the exact flags the board's build gives
# it (make -n), for a Pi an AArch64 target's, together with the bar's
# headers it includes; so a Pi's libraries have to be built ("make check"
# builds them). The modules' .h headers, host/'s among them, are C, shared
# with the port's C, and are checked as C as well.
#
# Each file is checked on its own, as many at once as the Mac has cores
# (PRVSLY_TIDY_JOBS sets another count, 1 checks one after the other), and
# each check's findings come out together once it ends.
# Needs clang-tidy from Homebrew's llvm.
#

set -u

source "$(dirname "$0")/bar_files.sh"

CLANG_TIDY=${CLANG_TIDY:-/opt/homebrew/opt/llvm/bin/clang-tidy}
DOC_CHECKS='clang-diagnostic-documentation*'
# No magic numbers in C either; C++'s check for them is among the Core
# Guidelines'.
C_CHECKS="-*,cert-*,bugprone-*,clang-analyzer-*,readability-magic-numbers,$DOC_CHECKS"
CXX_CHECKS="-*,cert-*,bugprone-*,clang-analyzer-*,cppcoreguidelines-*,$DOC_CHECKS"
# How many files are checked at once: the Mac's cores, unless set.
JOBS=${PRVSLY_TIDY_JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 1)}

if [ ! -x "$CLANG_TIDY" ]; then
    echo "No clang-tidy at $CLANG_TIDY (brew install llvm, or set CLANG_TIDY)." >&2
    exit 2
fi

bar_files || exit 2

# A Pi's code is checked for its AArch64 target, the desktop's for the host.
TARGET=""
[ "$BOARD" != desktop ] && TARGET=--target=aarch64-none-elf

# Only the bar's headers are reported, wherever they are included from.
CXX_FILTER=$(header_filter ${bar_headers[@]+"${bar_headers[@]}"})
C_FILTER=$(header_filter ${bar_c_headers[@]+"${bar_c_headers[@]}"})

# Checks one C++ source with the flags its build gives it; prints what
# clang-tidy found once it is done, and fails with a finding.
check_source() {
    local source=$1 object made command flags output
    object=build/$BOARD/obj/${source%.cpp}.o
    # The line that compiles it: make -n also prints the rule's echo.
    made=$(kernel_make -n -W "$source" "$object" 2>&1)
    command=$(printf '%s\n' "$made" | grep -F -- " -c " | grep -F -- "$source" | head -1)
    if [ -z "$command" ]; then
        printf 'No compile command for %s (are the %s'"'"'s libraries built?):\n%s\n' "$source" "$BOARD" "$made" >&2
        return 1
    fi
    # The compiler's flags, without the compiler, "-c", "-o <object>" and the
    # source. They are left as make wrote them for the shell (the version
    # defines carry escaped quotes), and the shell below reads them so.
    flags=$(printf '%s\n' "$command" |
        sed -E "s#^[^ ]+ ##; s# -c( |\$)# #; s# -o [^ ]+# #; s# $source( |\$)# #")
    if ! output=$(bash -c "\"\$1\" --quiet --warnings-as-errors='*' --checks=\"\$2\" \
            --header-filter=\"\$3\" \"\$4\" -- \$5 $flags -Wdocumentation" \
            _ "$CLANG_TIDY" "$CXX_CHECKS" "$CXX_FILTER" "$source" "$TARGET" 2>&1); then
        printf '%s\n' "$output"
        return 1
    fi
}

# Checks one C header through a file that only includes it, with the tree's
# root for its quoted includes, as every build has it.
check_c_header() {
    local header=$1 probe output status=0
    probe=$(mktemp /tmp/prvsly-tidy.XXXXXX)
    command mv "$probe" "$probe.c"
    probe=$probe.c
    printf '#include "%s"\n' "$ROOT/$header" > "$probe"
    if ! output=$("$CLANG_TIDY" --quiet --warnings-as-errors='*' --checks="$C_CHECKS" \
            --header-filter="$C_FILTER" "$probe" -- -std=c11 -iquote "$ROOT" -Wall -Wextra -Wdocumentation 2>&1); then
        printf '%s\n' "$output"
        status=1
    fi
    command rm -f "$probe"
    return "$status"
}

export -f kernel_make check_source check_c_header
export BOARD ROOT CLANG_TIDY CXX_CHECKS C_CHECKS CXX_FILTER C_FILTER TARGET

# make -n still remakes the makefiles the build includes, the sources' .d
# files among them, which go out of date once the kit's headers are made
# again, as after a commit. One run here brings them up to date, so the
# checks below only read them; several at once writing the same .d file
# leave one of them reading half of it ("missing separator").
if [ ${#bar_sources[@]} -gt 0 ]; then
    first=${bar_sources[0]}
    kernel_make -n -W "$first" "build/$BOARD/obj/${first%.cpp}.o" > /dev/null 2>&1
fi

failed=0
if [ ${#bar_sources[@]} -gt 0 ] &&
    ! printf '%s\0' "${bar_sources[@]}" | xargs -0 -n 1 -P "$JOBS" bash -c 'check_source "$1"' _; then
    failed=1
fi
if [ ${#bar_c_headers[@]} -gt 0 ] &&
    ! printf '%s\0' "${bar_c_headers[@]}" | xargs -0 -n 1 -P "$JOBS" bash -c 'check_c_header "$1"' _; then
    failed=1
fi

if [ "$failed" -eq 0 ]; then
    echo "clang-tidy ($BOARD): no findings in the bar's ${#bar_sources[@]} C++ sources, ${#bar_headers[@]} C++ headers and ${#bar_c_headers[@]} C headers."
fi
exit "$failed"
