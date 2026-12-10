#!/usr/bin/env python3
"""The numbers the admin's lamps are drawn by, as a C++ header, so the F12
menu lights its rows and its chart of lamps by the same rules as the admin's
Activity window without a number copied by hand.

    python3 scripts/build/kit_meters.py OUT

reads the kit's script (previously-admin/interface/nextstep.js) for how many lamps a row
and a chart have and from which share a row's lamp is warm or hot, and the
Activity window's (previously-admin/interface/app/activity.js) for the share of the
cores' count from which the load's chart is warm. It writes OUT, the
constants as prvsly::kit's, each named after the script's name
(LEDS_IN_A_ROW is kLedsInARow), only when it would change.

Only Python's standard library is needed (docs/adr/0008).
"""

import re
import sys

import interface_kit
import kit_tokens

# The header's include guard.
HEADER_GUARD = "PRVSLY_KIT_METERS_HPP_"
# The scripts read, by their path from the tree's root, and the names each
# declares that the kernel needs.
SCRIPTS = {
    "previously-admin/interface/nextstep.js": ["LEDS_IN_A_ROW", "LEDS_WARM_FROM", "LEDS_HOT_FROM", "CHART_COLUMNS", "CHART_LAMPS"],
    "previously-admin/interface/app/activity.js": ["LOAD_WARM_SHARE"],
}
# A declaration of a number at the start of a line: its name and its value.
DECLARATION = re.compile(r"^const ([A-Z][A-Z0-9_]*) = ([0-9]+(?:\.[0-9]+)?);", re.MULTILINE)


class MeterError(Exception):
    """A script that lacks a name or declares it twice, with a message for
    people."""


def constant_name(name):
    """The C++ constant of the script's NAME: LEDS_IN_A_ROW is kLedsInARow."""
    return "k" + "".join(word.capitalize() for word in name.split("_"))


def numbers(script, names):
    """The NAMES declared in SCRIPT, each its C++ type and value: an int for
    a whole number, a double for one with a fraction. Raises MeterError for a
    name not declared or declared more than once."""
    declared = {}
    for name, value in DECLARATION.findall(script):
        declared.setdefault(name, []).append(value)
    found = {}
    for name in names:
        values = declared.get(name, [])
        if len(values) != 1:
            raise MeterError("%s is declared %d times, not once" % (name, len(values)))
        found[name] = ("double" if "." in values[0] else "int", values[0])
    return found


def header(found):
    """The header holding FOUND, the numbers by the script they came from."""
    lines = kit_tokens.opening(HEADER_GUARD, "The numbers the admin's lamps are drawn by.",
                               kit_tokens.generated("scripts/build/kit_meters.py", ", ".join(found)), [])
    for script, declared in found.items():
        for name, (kind, value) in declared.items():
            lines.append("/// `const %s = %s;` in `%s`." % (name, value, script))
            lines.append("inline constexpr %s %s = %s;" % (kind, constant_name(name), value))
    lines += kit_tokens.closing(HEADER_GUARD)
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    found = {}
    try:
        for script, names in SCRIPTS.items():
            with open(interface_kit.kit_file(script), encoding="utf-8") as source:
                found[script] = numbers(source.read(), names)
    except (interface_kit.KitError, MeterError) as error:
        print("kit_meters: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(arguments[0], header(found))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
