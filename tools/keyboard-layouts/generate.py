#!/usr/bin/env python3
"""The keyboard layouts the Control Board types through.

    python3 tools/keyboard-layouts/generate.py XKB HID_INPUT KEYSYMDEF COMPOSE

XKB is the tarball of xkeyboard-config XKB_VERSION, the X11 keyboard data,
whose SHA-256 is XKB_SHA256 (xorg.freedesktop.org/archive/individual/data/
xkeyboard-config/). HID_INPUT is drivers/hid/hid-input.c of Linux at
HID_INPUT_TAG, whose SHA-256 is HID_INPUT_SHA256: its table hid_keyboard turns
a USB HID usage into the key code an evdev keyboard sends, which XKB's
keycodes/evdev names. KEYSYMDEF is include/X11/keysymdef.h of xorgproto
KEYSYMDEF_VERSION (SHA-256 KEYSYMDEF_SHA256), which gives each keysym's Unicode
character. COMPOSE is nls/en_US.UTF-8/Compose of libX11 COMPOSE_VERSION
(SHA-256 COMPOSE_SHA256), which says what a dead key and the key after it
type.

Each layout is compiled with xkbcomp (XKBCOMP, from XQuartz) as a pc105
keyboard with the symbols pc+LAYOUT+inet(evdev), the way Raspberry Pi Imager
sets XKBMODEL "pc105" and XKBLAYOUT, so every include is resolved by the
X server's own compiler. Of each key the four levels are kept: alone, with
Shift, with AltGr (ISO_Level3_Shift) and with AltGr and Shift. A key with one
keysym, as the space bar, types it on every level, as XKB's ONE_LEVEL type
does. A key with two levels types its first two with AltGr as well, as XKB's TWO_LEVEL and
ALPHABETIC types ignore AltGr; a layout whose right Alt is no AltGr types the
first two levels with it. A dead key types nothing at once: the next key's
character is composed with it where Compose names a two-key sequence, and the
dead key's own character is the one Compose gives for it pressed twice, or
else followed by the space bar. A dead key Compose gives neither for types
nothing. Caps Lock is not followed.

Writes, from the repository's root, core/input/keyboard_layout_table.hpp.

Only Python's standard library is needed, and xkbcomp (docs/adr/0008).
"""

import hashlib
import os
import re
import subprocess
import sys
import tarfile
import tempfile

# The xkeyboard-config release the layouts come from, its tarball's SHA-256,
# and the folder the tarball unpacks into.
XKB_VERSION = "2.48"
XKB_SHA256 = "b77041324f0109f77161ee43743fe04baa485866af8460d31e476ad3f7648fd5"
XKB_FOLDER = "xkeyboard-config-" + XKB_VERSION
# Linux's tag hid-input.c is taken from, and the file's SHA-256.
HID_INPUT_TAG = "v6.12"
HID_INPUT_SHA256 = "31f38838949d853a932735f2c6d76b4344b445f5d8550fd067c3a3cf88291ef9"
# The xorgproto release keysymdef.h is taken from, and the file's SHA-256.
KEYSYMDEF_VERSION = "2026.1"
KEYSYMDEF_SHA256 = "292e94a8493c78d32d32f9c56c2db803a214189313093e57aebd7506ebf0cc47"
# The libX11 release Compose is taken from, and the file's SHA-256.
COMPOSE_VERSION = "1.8.14"
COMPOSE_SHA256 = "556b31b41770077bef86e67dfc96855d543020cc1a83c6ecbccc5044a8e30a96"
# The X keyboard compiler of XQuartz.
XKBCOMP = "/opt/X11/bin/xkbcomp"
# The layouts, in the order the Control Board offers them: XKB's name, which
# Raspberry Pi Imager writes into user-data (src/keymap-layouts.txt of
# rpi-imager), and the menu's name. The first is the default.
LAYOUTS = (
    ("us", "U.S."),
    ("gb", "U.K."),
    ("de", "German"),
    ("ch", "Swiss German"),
    ("fr", "French"),
    ("it", "Italian"),
    ("es", "Spanish"),
    ("se", "Swedish"),
)
# The keymap xkbcomp compiles for one layout, with LAYOUT in its symbols.
KEYMAP = """xkb_keymap {
  xkb_keycodes { include "evdev+aliases(qwerty)" };
  xkb_types { include "complete" };
  xkb_compat { include "complete" };
  xkb_symbols { include "pc+%s+inet(evdev)" };
};
"""
# The usages the table covers: from the A key's, 0x04, to the key between the
# left Shift and Z on an ISO keyboard, 0x64 (USB HID Usage Tables, page 0x07).
FIRST_USAGE = 0x04
LAST_USAGE = 0x64
# XKB's key codes are evdev's plus this (keycodes/evdev).
XKB_KEYCODE_OFFSET = 8
# The levels kept of each key.
LEVELS = 4
# The levels a two-level key has.
TWO_LEVELS = 2
# The keysyms of a key XKB gives the type ONE_LEVEL.
ONE_LEVEL = 1
# What names the first group in a compiled key with a type, before its list.
GROUP_INDEX = "[Group1]"
# The keysym of AltGr.
ALTGR = "ISO_Level3_Shift"
# The key of the right Alt.
RIGHT_ALT = "RALT"
# The prefix of a dead keysym.
DEAD = "dead_"
# A keysym that names no symbol.
NO_SYMBOL = "NoSymbol"
# The first code point that is typed rather than a control, and Delete.
FIRST_TYPED = 0x20
DELETE = 0x7F
# What the table is written to, from the repository's root.
OUTPUT = "core/input/keyboard_layout_table.hpp"


def sha256(path):
    """The SHA-256 of the file at PATH, in hexadecimal."""
    with open(path, "rb") as source:
        return hashlib.sha256(source.read()).hexdigest()


def require(path, expected, name):
    """Exits where the file at PATH, NAME, does not have the SHA-256 EXPECTED."""
    found = sha256(path)
    if found != expected:
        sys.exit("%s: SHA-256 %s, expected %s" % (name, found, expected))


def evdev_codes(hid_input):
    """The evdev key code of each USB HID usage of the keyboard page, by usage, from hid-input.c's hid_keyboard; an
    entry `unk` is no key and left out."""
    with open(hid_input, encoding="utf-8") as source:
        text = source.read()
    start = text.index("hid_keyboard[256]")
    body = text[text.index("{", start) + 1:text.index("};", start)]
    body = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
    tokens = [token.strip() for token in body.replace("\n", " ").split(",") if token.strip()]
    codes = {}
    for usage, token in enumerate(tokens):
        if token.isdigit() and int(token) != 0:
            codes[usage] = int(token)
    return codes


def xkb_names(xkb):
    """The XKB name of each key code, by code, from keycodes/evdev."""
    names = {}
    with open(os.path.join(xkb, "keycodes", "evdev"), encoding="utf-8") as source:
        for line in source:
            match = re.match(r"\s*<(\w+)>\s*=\s*(\d+)\s*;", line)
            if match:
                names.setdefault(int(match.group(2)), match.group(1))
    return names


def keysym_characters(keysymdef):
    """The Unicode code point of each keysym, by name, from the U+ comments of keysymdef.h. An alias without such a
    comment, as `masculine` for `ordmasculine`, takes the character of the keysym with its value. A keysym whose
    comment gives its character only in parentheses, as the keypad's, has none."""
    values = {}
    by_value = {}
    with open(keysymdef, encoding="utf-8") as source:
        for line in source:
            match = re.match(r"#define XK_(\w+)\s+(0x[0-9a-fA-F]+)\s*(?:/\* U\+([0-9A-F]{4,6}) )?", line)
            if match:
                values[match.group(1)] = int(match.group(2), 16)
                if match.group(3):
                    by_value.setdefault(int(match.group(2), 16), int(match.group(3), 16))
    return {name: by_value[value] for name, value in values.items() if value in by_value}


def character_of(keysym, characters):
    """The code point KEYSYM types, by keysymdef.h or as a Uxxxx name; None for one that types no character."""
    match = re.fullmatch(r"U([0-9A-Fa-f]{4,6})", keysym)
    code_point = int(match.group(1), 16) if match else characters.get(keysym)
    if code_point is None or code_point < FIRST_TYPED or code_point == DELETE:
        return None
    return code_point


def compile_layout(xkb, layout):
    """The keys of LAYOUT as xkbcomp resolves them: each key's XKB name with its list of keysyms."""
    with tempfile.TemporaryDirectory() as folder:
        keymap = os.path.join(folder, "in.xkb")
        compiled = os.path.join(folder, "out.xkb")
        with open(keymap, "w", encoding="utf-8") as target:
            target.write(KEYMAP % layout)
        subprocess.run([XKBCOMP, "-w0", "-I", "-I" + xkb, "-xkb", keymap, compiled], check=True)
        with open(compiled, encoding="utf-8") as source:
            text = source.read()
    keys = {}
    for match in re.finditer(r"key <(\w+)>\s*\{(.*?)\};", text, flags=re.S):
        # A key with a type names its group (`symbols[Group1]= [ ... ]`), a key without one has the list alone.
        symbols = re.search(r"\[([^\]]*)\]", match.group(2).replace(GROUP_INDEX, ""))
        if symbols:
            keys[match.group(1)] = [symbol.strip() for symbol in symbols.group(1).split(",")]
    return keys


def levels_of(symbols, has_altgr):
    """The four levels of a key whose keysyms are SYMBOLS, as the module's description says, in a layout whose right
    Alt is AltGr where HAS_ALTGR."""
    if len(symbols) == ONE_LEVEL:
        return symbols * LEVELS
    if len(symbols) <= TWO_LEVELS or not has_altgr:
        first = symbols[:TWO_LEVELS] + [NO_SYMBOL] * (TWO_LEVELS - len(symbols[:TWO_LEVELS]))
        return first + first
    return symbols[:LEVELS] + [NO_SYMBOL] * (LEVELS - len(symbols[:LEVELS]))


def read_compose(compose, characters):
    """The two-key sequences of Compose that start with a dead key: (dead keysym, second keysym) to the one code
    point they type."""
    sequences = {}
    with open(compose, encoding="utf-8") as source:
        for line in source:
            match = re.match(r"<(dead_\w+)>\s+<(\w+)>\s*:\s*\"((?:[^\"\\]|\\.)*)\"", line)
            if not match:
                continue
            typed = match.group(3).encode("utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")
            if len(typed) == 1:
                sequences.setdefault((match.group(1), match.group(2)), ord(typed))
    return sequences


def spacing_of(dead, sequences):
    """The character DEAD types alone: Compose's for it pressed twice, or else followed by the space bar; None where
    Compose has neither, and the key then types nothing."""
    return sequences.get((dead, dead), sequences.get((dead, "space")))


def literal(code_point):
    """A C++ literal of CODE_POINT."""
    return "U'\\U%08X'" % code_point


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    tarball, hid_input, keysymdef, compose = sys.argv[1:]
    require(tarball, XKB_SHA256, "xkeyboard-config")
    require(hid_input, HID_INPUT_SHA256, "hid-input.c")
    require(keysymdef, KEYSYMDEF_SHA256, "keysymdef.h")
    require(compose, COMPOSE_SHA256, "Compose")
    with tempfile.TemporaryDirectory() as unpacked:
        with tarfile.open(tarball) as archive:
            archive.extractall(unpacked, filter="data")
        write_table(os.path.join(unpacked, XKB_FOLDER), hid_input, keysymdef, compose)


def write_table(xkb, hid_input, keysymdef, compose):
    """Writes OUTPUT from the unpacked xkeyboard-config XKB and the other three sources, as the module's description
    says."""
    codes = evdev_codes(hid_input)
    names = xkb_names(xkb)
    characters = keysym_characters(keysymdef)
    sequences = read_compose(compose, characters)

    tables = []
    dead_keys = set()
    for layout, _ in LAYOUTS:
        keys = compile_layout(xkb, layout)
        has_altgr = keys.get(RIGHT_ALT, [None])[0] == ALTGR
        rows = []
        for usage in range(FIRST_USAGE, LAST_USAGE + 1):
            name = names.get(codes.get(usage, 0) + XKB_KEYCODE_OFFSET)
            symbols = keys.get(name, []) if name else []
            row = []
            for keysym in levels_of(symbols, has_altgr) if symbols else [NO_SYMBOL] * LEVELS:
                if keysym.startswith(DEAD):
                    dead_keys.add(keysym)
                    row.append(("dead", keysym))
                else:
                    row.append(("typed", character_of(keysym, characters)))
            rows.append(row)
        tables.append(rows)

    spacings = {dead: spacing_of(dead, sequences) for dead in sorted(dead_keys)}
    spacings = {dead: spacing for dead, spacing in spacings.items() if spacing is not None}
    if len(set(spacings.values())) != len(spacings):
        sys.exit("two dead keys type the same character alone: %s" % spacings)
    composed = {}
    for (dead, second), typed in sorted(sequences.items()):
        base = character_of(second, characters)
        if dead in spacings and base is not None:
            if composed.setdefault((spacings[dead], base), typed) != typed:
                sys.exit("%s and U+%04X compose to two characters" % (dead, base))
    compositions = sorted((dead, base, typed) for (dead, base), typed in composed.items())

    def symbol(entry):
        kind, value = entry
        if kind == "dead":
            return "{.code_point = %s, .dead = true}" % literal(spacings[value]) if value in spacings else "{}"
        return "{.code_point = %s}" % literal(value) if value is not None else "{}"

    lines = [
        "/**",
        " * @file keyboard_layout_table.hpp",
        " * @brief The keys of the keyboard layouts the Control Board types through, as",
        " *        `tools/keyboard-layouts/generate.py` writes them; not edited by hand.",
        " *",
        " * From xkeyboard-config %s, Linux %s's `drivers/hid/hid-input.c`," % (XKB_VERSION, HID_INPUT_TAG),
        " * xorgproto %s's `keysymdef.h` and libX11 %s's `en_US.UTF-8/Compose`," % (KEYSYMDEF_VERSION, COMPOSE_VERSION),
        " * as the generator's description says. `keyboard_layout.hpp` reads it.",
        " *",
        " * This file is part of Previously. See LICENSE for licensing details.",
        " */",
        "",
        "#ifndef PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_",
        "#define PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_",
        "",
        "#include <array>",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <string_view>",
        "",
        "namespace prvsly::input {",
        "",
        "/** @brief A layout: the name XKB and Raspberry Pi Imager give it, and the Control Board's. */",
        "struct LayoutName {",
        "  std::string_view xkb{};   ///< XKB's name, as `\"de\"`, which the setting `keyboard` holds; empty by default.",
        "  std::string_view shown{}; ///< The Control Board's name, as `\"German\"`; empty by default.",
        "};",
        "",
        "/// The layouts, in the order the Control Board offers them; the first, U.S., is the default.",
        "inline constexpr std::array<LayoutName, %d> kLayoutNames{{" % len(LAYOUTS),
    ]
    lines += ['    {.xkb = "%s", .shown = "%s"},' % (layout, shown) for layout, shown in LAYOUTS]
    lines += [
        "}};",
        "",
        "/** @brief What one level of a key types. */",
        "struct KeySymbol {",
        "  /// The character it types, or a dead key's own character; `0`, none, by default.",
        "  char32_t code_point = 0;",
        "  /// Whether it is a dead key, which types nothing until the next key; `false` by default.",
        "  bool dead = false;",
        "};",
        "",
        "/// The first usage the table holds: `0x%02X`, the A key." % FIRST_USAGE,
        "inline constexpr unsigned kLayoutFirstUsage = 0x%02X;" % FIRST_USAGE,
        "/// How many usages from it: `%d`, to `0x%02X`, the key between the left Shift and Z on an ISO keyboard." % (LAST_USAGE - FIRST_USAGE + 1, LAST_USAGE),
        "inline constexpr std::size_t kLayoutUsages = %d;" % (LAST_USAGE - FIRST_USAGE + 1),
        "/// The levels of a key: `%d`, alone, with Shift, with AltGr, and with AltGr and Shift." % LEVELS,
        "inline constexpr std::size_t kLayoutLevels = %d;" % LEVELS,
        "/// One layout: each usage's four levels, from `kLayoutFirstUsage`.",
        "using LayoutKeys = std::array<std::array<KeySymbol, kLayoutLevels>, kLayoutUsages>;",
        "",
        "/// Every layout's keys, in `kLayoutNames`'s order.",
        "inline constexpr std::array<LayoutKeys, %d> kLayoutKeys{{" % len(LAYOUTS),
    ]
    for (layout, _), rows in zip(LAYOUTS, tables):
        lines.append("    // %s" % layout)
        lines.append("    {{")
        for usage, row in zip(range(FIRST_USAGE, LAST_USAGE + 1), rows):
            lines.append("        {{%s}},  // 0x%02X" % (", ".join(symbol(entry) for entry in row), usage))
        lines.append("    }},")
    lines += [
        "}};",
        "",
        "/** @brief What a dead key and the character after it type together. */",
        "struct Composition {",
        "  char32_t dead = 0;    ///< The dead key's own character (`KeySymbol::code_point`); `0` by default.",
        "  char32_t base = 0;    ///< The character after it; `0` by default.",
        "  char32_t typed = 0;   ///< What the two type; `0` by default.",
        "};",
        "",
        "/// Every composition of the layouts' dead keys, ordered by `dead`, then `base`.",
        "inline constexpr std::array<Composition, %d> kCompositions{{" % len(compositions),
    ]
    lines += ["    {.dead = %s, .base = %s, .typed = %s}," % (literal(dead), literal(base), literal(typed))
              for dead, base, typed in compositions]
    lines += [
        "}};",
        "",
        "}  // namespace prvsly::input",
        "",
        "#endif  // PRVSLY_CORE_INPUT_KEYBOARD_LAYOUT_TABLE_HPP_",
        "",
    ]
    with open(OUTPUT, "w", encoding="utf-8") as target:
        target.write("\n".join(lines))


if __name__ == "__main__":
    main()
