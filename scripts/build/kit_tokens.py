#!/usr/bin/env python3
"""The kit's values as a C++ header, so the menu is drawn in the admin's
grays and to its sizes without a value copied.

    python3 scripts/build/kit_tokens.py OUT

reads the custom properties in the :root rules of previously-admin/interface/nextstep.css
of this tree (interface_kit.py) and writes every color, every length and every vertical gradient of
hard color stops into OUT as prvsly::kit's constants, named after the
property: --white becomes kWhite, an std::uint32_t of 0xRRGGBB, --text-size
kTextSize, an int of pixels, --title-key-face kTitleKeyFace, the constant
of the color it names, --trough kTrough, a Checker, and a vertical gradient
an std::array of ColorStop. A length is whole pixels, a var() naming another length, or a
calc() adding and subtracting those. Every other value, a picture, a
product or a gradient that blends, is left out. OUT is written only when it
would change, so what includes it is built again only then.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import re
import sys
import tempfile

import interface_kit

# The kit's stylesheet, by its path in this tree.
STYLESHEET = "previously-admin/interface/nextstep.css"
# The header's include guard.
HEADER_GUARD = "PRVSLY_KIT_TOKENS_HPP_"
# A comment in the stylesheet.
COMMENT = re.compile(r"/\*.*?\*/", re.DOTALL)
# A :root rule's body.
ROOT_RULE = re.compile(r":root\s*\{([^}]*)\}")
# A custom property and its value, inside a rule's body.
PROPERTY = re.compile(r"--([a-zA-Z][a-zA-Z0-9-]*)\s*:\s*([^;]+);")
# A color as the kit writes it.
COLOR = re.compile(r"#([0-9a-fA-F]{6})")
# A length in whole pixels.
PIXELS = re.compile(r"([0-9]+)px")
# A reference to another custom property.
REFERENCE = re.compile(r"var\(--([a-zA-Z][a-zA-Z0-9-]*)\)")
# A calc() that only adds and subtracts, and its body. CSS requires the
# whitespace around + and -, which is what tells them from a sign.
SUM = re.compile(r"calc\(([^()]*(?:\([^()]*\)[^()]*)*)\)")
SUM_OPERATOR = re.compile(r"\s+([+-])\s+")
# A gradient from top to bottom, and the color stops after its direction.
DOWNWARD_GRADIENT = re.compile(r"linear-gradient\(\s*to bottom\s*,(.*)\)", re.DOTALL)
# What stands between a gradient's color stops, and between a stop's color
# and its two rows.
STOP_SEPARATOR = re.compile(r",")
STOP_PART_SEPARATOR = re.compile(r"\s+")
# The parts of a stop: its color, the row it starts at and the row it ends at.
STOP_PARTS = 3
# The position a gradient starts at, which CSS writes without a unit.
GRADIENT_TOP = "0"
# The C++ type of a gradient's constant, for its number of stops.
ARRAY_TYPE = "std::array"
COLOR_STOPS = ARRAY_TYPE + "<ColorStop, %d>"
# A checker as the kit writes one: a conic gradient of two colors a quarter
# each, repeated from the corner in square tiles of whole pixels.
CHECKER = re.compile(r"repeating-conic-gradient\(\s*(\S+)\s+0\s+25%\s*,\s*(\S+)\s+0\s+50%\s*\)\s+0\s+0\s*/\s*([0-9]+)px\s+\3px")
# The C++ type of a checker's constant.
CHECKER_TYPE = "Checker"
# The C++ type of a color's constant.
COLOR_TYPE = "std::uint32_t"


class TokenError(Exception):
    """A stylesheet that can't be read into tokens, with a message for people."""


def constant_name(property_name):
    """The constant for the custom property PROPERTY_NAME, without its
    dashes: "text-size" is "kTextSize"."""
    return "k" + "".join(part[:1].upper() + part[1:] for part in property_name.split("-"))


def split_outside_parentheses(text, separator):
    """TEXT's parts between the places SEPARATOR, a regular expression,
    matches outside any parentheses, each stripped."""
    parts, depth, start = [], 0, 0
    position = 0
    while position < len(text):
        character = text[position]
        if character == "(":
            depth += 1
        elif character == ")":
            depth -= 1
        elif depth == 0 and (match := separator.match(text, position)) and match.end() > position:
            parts.append(text[start:position].strip())
            start = position = match.end()
            continue
        position += 1
    parts.append(text[start:].strip())
    return parts


def length(value, declared, following=()):
    """VALUE's whole pixels, or None where it is no length: whole pixels, a
    var() naming a length in DECLARED, the properties by name, or a calc()
    adding and subtracting those. FOLLOWING holds the references already
    followed, so a property naming itself is no length."""
    if pixels := PIXELS.fullmatch(value):
        return int(pixels.group(1))
    if reference := REFERENCE.fullmatch(value):
        name = reference.group(1)
        if name in following or name not in declared:
            return None
        return length(declared[name], declared, following + (name,))
    if not (calculation := SUM.fullmatch(value)):
        return None
    terms = SUM_OPERATOR.split(calculation.group(1).strip())
    total = length(terms[0], declared, following)
    for operator, term in zip(terms[1::2], terms[2::2]):
        pixels = length(term, declared, following)
        if total is None or pixels is None:
            return None
        total = total + pixels if operator == "+" else total - pixels
    return total


def color(value, declared):
    """VALUE as C++, or None where it is no color: a color as the kit writes
    it is its 0xRRGGBB, and a var() naming one in DECLARED is that color's
    constant."""
    if written := COLOR.fullmatch(value):
        return "0x%sU" % written.group(1).upper()
    if (reference := REFERENCE.fullmatch(value)) and COLOR.fullmatch(declared.get(reference.group(1), "")):
        return constant_name(reference.group(1))
    return None


def color_stops(value, declared):
    """VALUE's color stops as C++, or None where VALUE is not a gradient from
    top to bottom whose stops each name a color and the rows it starts and
    ends at, the first at the top and each where the one before it ends. A
    gradient like that changes color only from one row to the next, so a
    kernel draws it row by row."""
    if not (gradient := DOWNWARD_GRADIENT.fullmatch(value)):
        return None
    stops, row = [], 0
    for stop in split_outside_parentheses(gradient.group(1), STOP_SEPARATOR):
        parts = split_outside_parentheses(stop, STOP_PART_SEPARATOR)
        if len(parts) != STOP_PARTS:
            return None
        stop_color = color(parts[0], declared)
        start = 0 if parts[1] == GRADIENT_TOP else length(parts[1], declared)
        end = length(parts[2], declared)
        if stop_color is None or start != row or end is None:
            return None
        stops.append("{%s, %d, %d}" % (stop_color, start, end))
        row = end
    return stops


def checker(value, declared):
    """VALUE's checker as C++, `{first, second, tile}`, or None where VALUE is
    no checker as CHECKER reads one or a color it names isn't one."""
    match = CHECKER.fullmatch(value)
    if not match:
        return None
    first, second = color(match.group(1), declared), color(match.group(2), declared)
    if first is None or second is None:
        return None
    return "{%s, %s, %s}" % (first, second, match.group(3))


def token(name, value, declared):
    """The constant for the property NAME, declared VALUE, as (its C++ type,
    its value), or None where VALUE is no color, length, gradient of hard
    color stops or checker."""
    if written := COLOR.fullmatch(value):
        return (COLOR_TYPE, "0x%sU" % written.group(1).upper())
    if REFERENCE.fullmatch(value) and (named := color(value, declared)):
        return (COLOR_TYPE, named)
    if (pixels := length(value, declared, (name,))) is not None:
        return ("int", str(pixels))
    if stops := color_stops(value, declared):
        return (COLOR_STOPS % len(stops), "{{%s}}" % ", ".join(stops))
    if tile := checker(value, declared):
        return (CHECKER_TYPE, tile)
    return None


def tokens(stylesheet):
    """The colors, lengths and gradients of hard color stops STYLESHEET's
    :root rules declare: a dict from the constant's name to (its C++ type,
    its value, the property, the value as the stylesheet writes it on one
    line), in the stylesheet's order except that what names a color, a
    reference to one, a gradient or a checker, comes last, after the colors
    it names. Raises TokenError where one property is declared twice with
    different values."""
    declarations = []
    for body in ROOT_RULE.findall(COMMENT.sub("", stylesheet)):
        declarations += [(name, " ".join(value.split())) for name, value in PROPERTY.findall(body)]
    declared = dict(declarations)
    scalars, named = {}, {}
    for name, value in declarations:
        if not (found := token(name, value, declared)):
            continue
        constant = constant_name(name)
        names_color = found[0] == COLOR_TYPE and REFERENCE.fullmatch(value)
        group = named if names_color or found[0].startswith(ARRAY_TYPE) or found[0] == CHECKER_TYPE else scalars
        if constant in group and group[constant][:2] != found:
            raise TokenError("--%s is %s and %s" % (name, group[constant][3], value))
        group[constant] = found + (name, value)
    return scalars | named


def opening(guard, brief, origin, includes, generated_includes=()):
    """The lines a generated header begins with: its Doxygen block, which
    says what it holds (BRIEF) and where it came from and how it changes
    (ORIGIN), the include guard GUARD, the other generated headers
    GENERATED_INCLUDES it builds on, none unless they are given, the
    standard headers INCLUDES, and the opening of prvsly::kit. Doxygen
    gives an @file without a name to the file it stands in."""
    return (["/**", " * @file", " * @brief %s" % brief, " *", " * %s" % origin, " */", "",
             "#ifndef %s" % guard, "#define %s" % guard, ""]
            + ['#include "%s"' % name for name in generated_includes]
            + ([""] if generated_includes else [])
            + ["#include <%s>" % name for name in includes]
            + ["", "namespace prvsly::kit {", ""])


def closing(guard):
    """The lines a header opening() began with GUARD ends with."""
    return ["", "}  // namespace prvsly::kit", "", "#endif  // %s" % guard, ""]


def generated(script, source):
    """Where a header out of the kit came from: SCRIPT wrote it from SOURCE,
    and changing the kit's files is how it changes."""
    return "Generated by %s from %s. Do not edit by hand: change the kit's files." % (script, source)


def header(found, source):
    """The header holding the tokens FOUND, saying it came from SOURCE."""
    lines = opening(HEADER_GUARD, "The kit's colors, lengths and gradients of hard color stops.",
                    generated("scripts/build/kit_tokens.py", source), ["array", "cstdint"])
    lines += ["/// One color stop of a gradient the kit draws from top to bottom with",
             "/// hard edges: the rows from `start` up to `end` take `color`. A gradient",
             "/// is an std::array of them, each starting where the one before it ends.",
             "struct ColorStop {",
             "  /// The color, as `0xRRGGBB`; `0`, black, by default.",
             "  std::uint32_t color = 0;",
             "  /// The first row it covers, counted from the gradient's top, `0` for the",
             "  /// first stop; `0` by default.",
             "  int start = 0;",
             "  /// The row after the last it covers, which is the next stop's `start`;",
             "  /// `0` by default, which with a `start` of `0` covers no row.",
             "  int end = 0;",
             "};",
             "",
             "/// A checker as the kit draws one, `repeating-conic-gradient(first 0 25%,",
             "/// second 0 50%) 0 0 / tile tile`: in every tile of `tile` by `tile`",
             "/// pixels from the corner of the box it fills, the quarter at the top right",
             "/// and the one at the bottom left take `first`, the other two `second`.",
             "struct Checker {",
             "  /// The top right and bottom left quarters' color, as `0xRRGGBB`; `0`,",
             "  /// black, by default.",
             "  std::uint32_t first = 0;",
             "  /// The other two quarters' color; `0`, black, by default.",
             "  std::uint32_t second = 0;",
             "  /// A tile's side in pixels, from `2` up, even, as the generator writes",
             "  /// it; `0`, no tile and nothing drawn, by default.",
             "  int tile = 0;",
             "};",
             ""]
    for constant, (kind, value, name, written) in found.items():
        lines.append("/// `--%s`: `%s`." % (name, written))
        lines.append("inline constexpr %s %s = %s;" % (kind, constant, value))
    lines += closing(HEADER_GUARD)
    return "\n".join(lines)


def write_if_changed(path, text):
    """Writes TEXT to PATH unless PATH holds it already.

    The text goes into a file of its own beside PATH, which then takes
    PATH's place in one step, because scripts/gates/tidy.sh runs many makes
    at once and each makes the headers: a header written in place could be
    read half written by another make.

    A PATH that holds TEXT already stays the same file and takes the current
    time. make runs a generator because one of its inputs is newer than
    PATH, so PATH has to be newer afterwards, or make finds it out of date
    after every build and make -q, which scripts/build/release_inputs.py asks
    before a card, never finds the kernels current.
    """
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as existing:
            if existing.read() == text:
                os.utime(path)
                return
    folder = os.path.dirname(path) or "."
    os.makedirs(folder, exist_ok=True)
    handle, written = tempfile.mkstemp(dir=folder, prefix=os.path.basename(path) + ".")
    try:
        with os.fdopen(handle, "w", encoding="utf-8") as output:
            output.write(text)
        os.replace(written, path)
    except OSError:
        os.unlink(written)
        raise


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    try:
        with open(interface_kit.kit_file(STYLESHEET), encoding="utf-8") as stylesheet:
            found = tokens(stylesheet.read())
    except (interface_kit.KitError, TokenError) as error:
        print("kit_tokens: %s" % error, file=sys.stderr)
        return 1
    write_if_changed(arguments[0], header(found, STYLESHEET + " of this tree"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
