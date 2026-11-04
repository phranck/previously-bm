#!/usr/bin/env python3
"""The admin's faces, TeX Gyre Heros and Inconsolata, as a C++ header, so
the menu sets its text in the very bytes the admin ships.

    python3 scripts/build/kit_faces.py OUT

reads TeX Gyre Heros's Regular and Bold and Inconsolata's Regular out of
admin/web/fonts/ of this tree (interface_kit.py) and writes them into OUT as
prvsly::kit's byte arrays, kHerosRegular, kHerosBold and
kInconsolataRegular, the files unchanged. OUT is written only when it
would change.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import sys

import interface_kit
import kit_tokens

# The faces the menu sets text in, by their constant: their path in this tree.
FACES = {
    "kHerosRegular": "admin/web/fonts/texgyreheros-regular.otf",
    "kHerosBold": "admin/web/fonts/texgyreheros-bold.otf",
    "kInconsolataRegular": "admin/web/fonts/Inconsolata-Regular.ttf",
}
# The bytes written on one line of the header.
BYTES_PER_LINE = 16
# The header's include guard.
HEADER_GUARD = "PRVSLY_KIT_FACES_HPP_"


def header(faces, source):
    """The header holding FACES, a dict from a constant's name to its bytes,
    saying they came from SOURCE."""
    lines = kit_tokens.opening(HEADER_GUARD, "The admin's faces as it ships them: TeX Gyre Heros, Regular and Bold, and Inconsolata.",
                               kit_tokens.generated("scripts/build/kit_faces.py", source), ["array", "cstdint"])
    for constant, body in faces.items():
        lines.append("/// `%s`, %d bytes, as the admin ships it." % (os.path.basename(FACES[constant]), len(body)))
        lines.append("inline constexpr std::array<std::uint8_t, %d> %s{" % (len(body), constant))
        for start in range(0, len(body), BYTES_PER_LINE):
            lines.append("    " + ", ".join("0x%02X" % byte for byte in body[start:start + BYTES_PER_LINE]) + ",")
        lines.append("};")
    lines += kit_tokens.closing(HEADER_GUARD)
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        faces = {}
        for constant, path in FACES.items():
            with open(interface_kit.kit_file(path), "rb") as face:
                faces[constant] = face.read()
    except interface_kit.KitError as error:
        print("kit_faces: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(arguments[0], header(faces, "admin/web/fonts of this tree"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
