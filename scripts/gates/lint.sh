#!/bin/bash
#
# Runs ruff over the repository's own Python with the rules of ruff.toml at
# the root, which says what they are and what is left out. Exits with 1 on
# any finding, which ruff prints with its file and line, and with 2 where
# there is no ruff.
#
#   scripts/gates/lint.sh
#
# Needs ruff from Homebrew (brew install ruff), or RUFF set to another.
#

set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
RUFF=${RUFF:-$(command -v ruff)}

if [ -z "$RUFF" ] || [ ! -x "$RUFF" ]; then
    echo "No ruff on the PATH (brew install ruff, or set RUFF)." >&2
    exit 2
fi

# No cache: ruff would write .ruff_cache into the tree, which git does not
# ignore.
cd "$ROOT" && "$RUFF" check --no-cache --quiet . || exit 1
echo "ruff: no findings in the repository's Python."
