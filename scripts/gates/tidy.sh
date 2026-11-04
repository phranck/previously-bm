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

if [ ! -x "$CLANG_TIDY" ]; then
    echo "No clang-tidy at $CLANG_TIDY (brew install llvm, or set CLANG_TIDY)." >&2
    exit 2
fi

bar_files || exit 2

# A Pi's code is checked for its AArch64 target, the desktop's for the host.
target=()
[ "$BOARD" != desktop ] && target=(--target=aarch64-none-elf)

# Only the bar's headers are reported, wherever they are included from.
cxx_filter=$(header_filter ${bar_headers[@]+"${bar_headers[@]}"})
c_filter=$(header_filter ${bar_c_headers[@]+"${bar_c_headers[@]}"})

failed=0
for source in ${bar_sources[@]+"${bar_sources[@]}"}; do
    object=build/$BOARD/obj/${source%.cpp}.o
    # The line that compiles it: make -n also prints the rule's echo.
    command=$(kernel_make -n -W "$source" "$object" 2>/dev/null | grep -F -- " -c " | grep -F -- "$source" | head -1)
    if [ -z "$command" ]; then
        echo "No compile command for $source (are the $BOARD's libraries built?)" >&2
        failed=1
        continue
    fi
    # The compiler's flags, without the compiler, "-c", "-o <object>" and the
    # source. They are left as make wrote them for the shell (the version
    # defines carry escaped quotes), and the shell below reads them so.
    flags=$(printf '%s\n' "$command" |
        sed -E "s#^[^ ]+ ##; s# -c( |\$)# #; s# -o [^ ]+# #; s# $source( |\$)# #")
    if ! bash -c "\"\$1\" --quiet --warnings-as-errors='*' --checks=\"\$2\" \
            --header-filter=\"\$3\" \"\$4\" -- \$5 $flags -Wdocumentation" \
            _ "$CLANG_TIDY" "$CXX_CHECKS" "$cxx_filter" "$source" "${target[*]+${target[*]}}"; then
        failed=1
    fi
done

# The C headers, each through a file that only includes it, with the
# tree's root for their quoted includes, as every build has it.
probe=$(mktemp /tmp/prvsly-tidy.XXXXXX)
command mv "$probe" "$probe.c"
probe=$probe.c
for header in ${bar_c_headers[@]+"${bar_c_headers[@]}"}; do
    printf '#include "%s"\n' "$ROOT/$header" > "$probe"
    if ! "$CLANG_TIDY" --quiet --warnings-as-errors='*' --checks="$C_CHECKS" \
        --header-filter="$c_filter" "$probe" -- -std=c11 -iquote "$ROOT" -Wall -Wextra -Wdocumentation; then
        failed=1
    fi
done
command rm -f "$probe"

if [ "$failed" -eq 0 ]; then
    echo "clang-tidy ($BOARD): no findings in the bar's ${#bar_sources[@]} C++ sources, ${#bar_headers[@]} C++ headers and ${#bar_c_headers[@]} C headers."
fi
exit "$failed"
