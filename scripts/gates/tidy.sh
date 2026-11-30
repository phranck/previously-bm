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
# it, which one make -n prints for all of them before any check starts, for
# a Pi an AArch64 target's, together with the bar's
# headers it includes; so a Pi's libraries have to be built ("make check"
# builds them). The modules' .h headers, host/'s among them, are C, shared
# with the port's C, and are checked as C as well.
#
# Each file is checked on its own, as many at once as the Mac has cores
# (PRVSLY_TIDY_JOBS sets another count, 1 checks one after the other), and
# each check's findings come out together once it ends.
# Needs clang-tidy from Homebrew's llvm.
#
# Where ctcache's clang-tidy-cache is installed (brew install ctcache), each
# C++ source goes through it: a source whose check found nothing before is
# not checked again while its preprocessed text with its comments, the
# flags, the checks and the clang-tidy are the same, so a changed header
# checks every source that includes it again. PRVSLY_TIDY_CACHE names
# another clang-tidy-cache, and empty checks every source. The results stay
# in the cache folder, one a clang-tidy version, which CTCACHE_DIR moves.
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

# ctcache, unless PRVSLY_TIDY_CACHE is set, and empty, to check without it.
# It keys a result on what the compiler's preprocessor makes of the source,
# so it is given the clang of the clang-tidy as the compiler; it keeps the
# comments, which -Wdocumentation and NOLINT read, and it stores a result
# only where clang-tidy found nothing.
TIDY_CACHE=${PRVSLY_TIDY_CACHE-$(command -v clang-tidy-cache)}
CLANG_CXX="${CLANG_TIDY%/*}/clang++"
CTCACHE_KEEP_COMMENTS=1
CTCACHE_DIR=${CTCACHE_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/previously/ctcache}/$("$CLANG_TIDY" --version |
    sed -n 's/.*LLVM version \([^ ]*\).*/\1/p')

# A Pi's code is checked for its AArch64 target, the desktop's for the host.
# The build's GCC brings headers of its own, among them an arm_neon.h made
# of GCC's builtins, which clang does not have; clang's own headers, from
# the llvm that has the clang-tidy, are searched first.
TARGET=""
CLANG_HEADERS="$("${CLANG_TIDY%/*}/clang" -print-resource-dir)/include"
[ "$BOARD" != desktop ] && TARGET="--target=aarch64-none-elf -isystem $CLANG_HEADERS"

# Only the bar's headers are reported, wherever they are included from.
CXX_FILTER=$(header_filter ${bar_headers[@]+"${bar_headers[@]}"})
C_FILTER=$(header_filter ${bar_c_headers[@]+"${bar_c_headers[@]}"})

# The object a C++ source of the board's build compiles to.
object_of() {
    printf 'build/%s/obj/%s.o' "$BOARD" "${1%.cpp}"
}

# Writes each of the bar's sources and the line that compiles it into the
# folder $1, as the files <index>.source and <index>.command, the index
# being the source's in bar_sources. One make is asked for all of them, so
# the makefiles are read once and the dependency files and the kit's
# headers are made by one make alone; -W takes each
# source as changed, so make -n prints its line even when its object is up
# to date. Prints make's output and fails when a source has no line.
compile_commands() {
    local folder=$1 source made command index=0 status=0
    local goals=()
    for source in "${bar_sources[@]}"; do
        goals+=(-W "$source" "$(object_of "$source")")
    done
    # make -n also prints each rule's echo, which has no " -c ".
    made=$(kernel_make -n "${goals[@]}" 2>&1)
    for source in "${bar_sources[@]}"; do
        command=$(printf '%s\n' "$made" | grep -F -- " -c " | grep -F -- " -o $(object_of "$source") " | head -1)
        if [ -z "$command" ]; then
            printf 'No compile command for %s (are the %s'"'"'s libraries built?)\n' "$source" "$BOARD" >&2
            status=1
        fi
        printf '%s\n' "$source" > "$folder/$index.source"
        printf '%s\n' "$command" > "$folder/$index.command"
        index=$((index + 1))
    done
    [ "$status" -eq 0 ] || printf '%s\n' "$made" >&2
    return "$status"
}

# Checks the C++ source of index $1 with the line its build compiles it
# with, both of which compile_commands wrote into COMMANDS; prints what
# clang-tidy found once it is done, and fails with a finding.
check_source() {
    local source command flags output
    source=$(cat "$COMMANDS/$1.source")
    command=$(cat "$COMMANDS/$1.command")
    # The compiler's flags, without the compiler, "-c", "-o <object>" and the
    # source. They are left as make wrote them for the shell (the version
    # defines carry escaped quotes), and the shell below reads them so.
    flags=$(printf '%s\n' "$command" |
        sed -E "s#^[^ ]+ ##; s# -c( |\$)# #; s# -o [^ ]+# #; s# $source( |\$)# #")
    # Through the cache, clang-tidy's flags begin with a compiler and end
    # with "-c <source>", as a build's line does, which ctcache turns into
    # the preprocessor's; clang-tidy leaves both out of the flags it reads.
    local launcher="" compiler="" compile=""
    if [ -n "$TIDY_CACHE" ]; then
        launcher=$TIDY_CACHE compiler=$CLANG_CXX compile="-c $source"
    fi
    if ! output=$(bash -c "\$6 \"\$1\" --quiet --warnings-as-errors='*' --checks=\"\$2\" \
            --header-filter=\"\$3\" \"\$4\" -- \$7 \$5 $flags -Wdocumentation \$8" \
            _ "$CLANG_TIDY" "$CXX_CHECKS" "$CXX_FILTER" "$source" "$TARGET" "$launcher" "$compiler" "$compile" 2>&1); then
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

# The sources and their compile lines, for the checks that run at once.
COMMANDS=$(mktemp -d /tmp/prvsly-tidy-commands.XXXXXX)
trap 'command rm -rf "$COMMANDS"' EXIT

export -f check_source check_c_header
export BOARD ROOT CLANG_TIDY CXX_CHECKS C_CHECKS CXX_FILTER C_FILTER TARGET COMMANDS TIDY_CACHE CLANG_CXX \
    CTCACHE_KEEP_COMMENTS CTCACHE_DIR

failed=0
if [ ${#bar_sources[@]} -gt 0 ]; then
    if ! compile_commands "$COMMANDS"; then
        failed=1
    elif ! seq 0 $((${#bar_sources[@]} - 1)) | xargs -n 1 -P "$JOBS" bash -c 'check_source "$1"' _; then
        failed=1
    fi
fi
if [ ${#bar_c_headers[@]} -gt 0 ] &&
    ! printf '%s\0' "${bar_c_headers[@]}" | xargs -0 -n 1 -P "$JOBS" bash -c 'check_c_header "$1"' _; then
    failed=1
fi

if [ "$failed" -eq 0 ]; then
    echo "clang-tidy ($BOARD): no findings in the bar's ${#bar_sources[@]} C++ sources, ${#bar_headers[@]} C++ headers and ${#bar_c_headers[@]} C headers."
fi
exit "$failed"
