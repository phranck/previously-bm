# MAME i860 decoder

`i860dec.hxx` is MAME's `src/devices/cpu/i860/i860dec.hxx` at commit `5cfcb7fec6ce311c08f18edc18cee5e6db1b9774`, byte for byte. `scripts/build/mame_i860.json` pins that commit and the file's SHA-256, `scripts/build/fetch_mame_i860.py` restores the file, and `scripts/build/fetch_mame_i860_test.py` fails where it differs. Nobody edits it here: every change Previously needs is a patch in `patches/mame-i860/`, which the build applies to a copy, and [patches/README.md](../../patches/README.md) describes each.

The file is licensed under BSD-3-Clause by Jason Eckhardt. It is not taken from Previous's `src/dimension/i860*`, whose copy carries a noncommercial license.

Previously keeps the MAME decoder as the instruction baseline and implements the NeXTdimension bus, CS8 fetch, big-endian accesses, dual instruction execution, interrupt levels and synchronous scheduling in `emulator/dimension/`.
