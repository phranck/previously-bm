#!/usr/bin/env python3
"""Where every part of the Cockpit stands, as a C++ header, so the kernel
draws the approved mockup without a place copied by hand.

    python3 scripts/build/f12_layout.py LAYOUT OUT

reads LAYOUT, which tools/f12-mockup/measure.mjs wrote by measuring
docs/f12-mockup/desk.html in WebKit at 800 by 600, and writes OUT: the
menu's frame and entries with their words, each panel's frame, title and
parts, a slider's unit, steps and ticks, a list's rows' names and the lamps
of a row or a chart of lamps among them,
the Disks panel as it stands for an optical or floppy drive, the Machine
panel for a station and for a cube holding a NeXTdimension, each of the three Machine
panels again with the ARM switch of a board that boosts, the questions Restart
NeXT, Restart Previously, Power Off, Eject and Set Password... ask, the
alert Set Password... shows where its two entries differ, Insert
Disk...'s, New Blank Disk...'s and Choose ROM...'s panels, the three messages
why the NeXT stopped, the three before it starts from a disk no drive
holds and the six of a card's first start, all with their words and the
first start's progress bar with its fill, as
prvsly::f12::generated's tables of the types in interface/f12/menu_layout.hpp.
With them go the notifications over the NeXT's picture, which measure.mjs
measured in docs/f12-mockup/notify.html at the NeXT's own 1120 by 832, each
with its words, as the types in interface/f12/notification_layout.hpp.
A part's key names the Setting it shows, a Setting and an option's index
("Output:1"), or for a button the Action it does, so a name the menu's
structure doesn't have fails to compile. OUT is written only when it would
change.

Only Python's standard library is needed (docs/adr/0008).
"""

import json
import sys

import kit_tokens

# The header's include guard.
HEADER_GUARD = "PRVSLY_F12_LAYOUT_HPP_"
# The panels in the menu's order, by their key in LAYOUT, and the C++ name of
# each one's table.
PANELS = ["Info", "Disks", "Machine", "Startup", "Display", "Sound", "KeyboardMouse", "Network", "Administration", "Cooling", "DisksOtherDrive",
          "MachineStation",
          "MachineDimension", "MachineBoost", "MachineStationBoost", "MachineDimensionBoost"]
# The questions, by their key in LAYOUT, and the C++ name of each one's table,
# which is the Action it asks for.
QUESTIONS = {"restart-next": "RestartNext", "restart-previously": "RestartPreviously", "power-off": "PowerOff",
             "eject": "Eject", "set-admin-password": "SetAdminPassword", "admin-passwords-differ": "AdminPasswordsDiffer"}
# The panels that offer something to choose before they act, by their key in
# LAYOUT, and the C++ name of each one's table, which is the Action it does.
CHOOSERS = {"insert-disk": "InsertDisk", "new-blank-disk": "NewBlankDisk", "choose-rom": "ChooseRom"}
# The messages, by their key in LAYOUT, and the C++ name of each one's table:
# why the NeXT stopped, that no drive holds the disk it starts from, and how a
# card's first start fetches its system.
MESSAGES = {"switched-off": "SwitchedOff", "halted": "Halted", "stopped": "PreviousStopped",
            "no-start-disk": "NoStartScsiDisk", "no-start-optical-disk": "NoStartOpticalDisk",
            "no-start-floppy-disk": "NoStartFloppyDisk", "fs-waiting": "FirstStartWaiting",
            "fs-fetching": "FirstStartFetching", "fs-unpacking": "FirstStartUnpacking", "fs-no-network": "FirstStartNoNetwork",
            "fs-no-wifi": "FirstStartNoWifi", "fs-failed": "FirstStartFailed"}
# The notifications, by their name in LAYOUT, and the C++ name of each one's
# layout, which is the notice it shows (prvsly_notice in
# emulator/previous/machine/front_calls.h); the admin's twice, unclaimed with
# its code and claimed without it.
NOTICES = {"admin": "Admin", "admin-claimed": "AdminClaimed", "disk": "MissingDisk", "previous": "Previous"}
# A part's kind in LAYOUT, and its PartKind.
KINDS = {
    "group": "Group", "radio": "Radio", "switch": "Switch", "slider": "Slider", "figure": "Figure",
    "thing": "Thing", "list": "List", "reading": "Reading", "row-label": "RowLabel", "label": "Label",
    "entry": "Entry", "button": "Button", "note": "Note", "portrait": "Portrait", "icon": "Icon",
    "name": "Name", "line": "Line", "pane": "Pane", "subtitle": "Subtitle", "browser": "Browser",
    "leds": "Leds", "chart": "Chart", "popup": "PopUp", "map": "Map", "bar": "Bar",
}
# What the boxes of a part are, by the key in LAYOUT that holds them.
BOXES = {"rows": "rows", "marks": "slot and name", "lamps": "lamps"}
# What stands between a Setting's name and an option's index in a key.
OPTION_SEPARATOR = ":"
# A part with no option.
NO_OPTION = -1


class LayoutError(Exception):
    """A layout that can't be read, with a message for people."""


def cpp_string(text):
    """TEXT as a C++ string literal, its quotes and backslashes escaped and
    every byte past ASCII written as a hexadecimal escape, so the header is
    ASCII whatever the mockup says."""
    escaped = []
    for byte in text.encode("utf-8"):
        character = chr(byte)
        if character in '"\\':
            escaped.append("\\" + character)
        elif 0x20 <= byte < 0x7F:
            escaped.append(character)
        else:
            escaped.append('\\x%02X""' % byte)
    return '"%s"' % "".join(escaped)


def box(values):
    """A box [left, top, width, height] as C++."""
    if values is None:
        return "{}"
    if len(values) != 4:
        raise LayoutError("a box has four numbers, not %r" % (values,))
    return "{%sF, %sF, %sF, %sF}" % tuple(repr(float(value)) for value in values)


def color(part):
    """The fill a part's mockup gives it as C++, a 0xRRGGBB word: a bar's
    [red, green, blue]; 0U for every other part."""
    fill = part.get("fill")
    if fill is None:
        return "0U"
    if len(fill) != 3 or any(not 0 <= value <= 255 for value in fill):
        raise LayoutError("a fill has three values from 0 to 255, not %r" % (fill,))
    return "0x%02X%02X%02XU" % tuple(fill)


def binding(part):
    """The Setting, option and Action a part's key names, as C++."""
    key = part.get("key", "")
    if part["kind"] == "button":
        return "Setting::None", NO_OPTION, "Action::%s" % key if key else "Action::None"
    if not key:
        return "Setting::None", NO_OPTION, "Action::None"
    name, separator, option = key.partition(OPTION_SEPARATOR)
    return "Setting::%s" % name, int(option) if separator else NO_OPTION, "Action::None"


def words(name, values, what, lines):
    """Appends VALUES, a list of words, as the table NAME, which WHAT
    describes, to LINES, and returns the name to refer to it by: "{}" for
    none."""
    if not values:
        return "{}"
    lines.append("/// %s" % what)
    lines.append("inline constexpr std::array<std::string_view, %d> %s{{%s}};" % (len(values), name, ", ".join(cpp_string(each) for each in values)))
    return name


def table(name, parts, lines):
    """Appends PARTS as the table NAME, and before it the tables of boxes the
    lists' rows, the things' marks and the lamps of a row or a chart of
    lamps among them need, and of the words a
    slider's steps and ticks and a list's rows say, to LINES."""
    entries = []
    for at, part in enumerate(parts):
        kind = KINDS.get(part["kind"])
        if kind is None:
            raise LayoutError("%s: no kind %r" % (name, part["kind"]))
        held = next((key for key in BOXES if part.get(key)), None)
        boxes = part[held] if held else []
        boxes_name = "{}"
        if boxes:
            boxes_name = "%sBoxes%d" % (name, at)
            lines.append("/// The boxes of `%s`'s part %d: its %s." % (name, at, BOXES[held]))
            lines.append("inline constexpr std::array<Box, %d> %s{{%s}};" % (len(boxes), boxes_name, ", ".join(box(each) for each in boxes)))
        words_name = words("%sWords%d" % (name, at), part.get("words"),
                           "The words of `%s`'s part %d: its %s." % (name, at, "steps' figures" if part["kind"] == "slider" else "rows' names"),
                           lines)
        ticks_name = words("%sTicks%d" % (name, at), part.get("ticks"), "The tick marks of `%s`'s part %d, one a step." % (name, at), lines)
        setting, option, action = binding(part)
        inner = part.get("legend") or part.get("content") or part.get("icon")
        entries.append("    Part{.kind = PartKind::%s, .box = %s, .text = %s, .off_text = %s, .setting = %s, .option = %d, "
                       ".action = %s, .inner = %s, .caption = %s, .boxes = %s, .words = %s, .ticks = %s, .fill = %s}"
                       % (kind, box(part["box"]), cpp_string(part.get("text", "")), cpp_string(part.get("off", "")), setting,
                          option, action, box(inner), box(part.get("caption")), boxes_name, words_name, ticks_name, color(part)))
    lines.append("/// The parts of `%s`, in the mockup's order." % name)
    lines.append("inline constexpr std::array<Part, %d> %sParts{{" % (len(entries), name))
    lines.append(",\n".join(entries))
    lines.append("}};")


def attention(measured, names, prefix, what, lines):
    """Appends the attention panels NAMES lists, each out of MEASURED by its
    key, as tables named PREFIX and its C++ name, to LINES; WHAT says in a
    message for people and in each table's comment which they are."""
    for key, name in names.items():
        if key not in measured:
            raise LayoutError("no %s %s" % (what, key))
        panel = measured[key]
        table(prefix + name, panel["parts"], lines)
        lines.append("/// The %s %s, its words the mockup's." % (what, key))
        lines.append("inline constexpr PanelLayout %s%s{.frame = %s, .title = {}, .parts = %s%sParts};"
                     % (prefix, name, box(panel["frame"]), prefix, name))


def notifications(measured, lines):
    """Appends the notifications MEASURED holds to LINES: the picture they
    were measured in, the stack's box, and each notification's layout with
    its words, the lines of its message first. Raises LayoutError for a
    notification missing, for a sample its message doesn't hold, and for a
    code it doesn't hold after the sample, which the kernel couldn't fill
    in."""
    width, height = measured["view"]
    lines.append("/// The NeXT's picture the notifications were measured in, at its own size.")
    lines.append("inline constexpr Box kNotificationView = %s;" % box([0, 0, width, height]))
    lines.append("/// The stack of the mockup's three notifications.")
    lines.append("inline constexpr Box kNotificationStack = %s;" % box(measured["stack"]))
    for key, name in NOTICES.items():
        if key not in measured["notices"]:
            raise LayoutError("no notification %s" % key)
        notice = measured["notices"][key]
        sample = notice["message"].find(notice["sample"])
        if sample < 0:
            raise LayoutError("notification %s: no sample %r in its message" % (key, notice["sample"]))
        code = notice.get("code", "")
        if code and notice["message"].find(code, sample + len(notice["sample"])) < 0:
            raise LayoutError("notification %s: no code %r after its sample" % (key, code))
        lines.append("/// The lines of the %s notification's message, each the box of its words." % key)
        lines.append("inline constexpr std::array<Box, %d> kNotification%sLines{{%s}};"
                     % (len(notice["lines"]), name, ", ".join(box(each) for each in notice["lines"])))
        lines.append("/// The %s notification, its words the mockup's." % key)
        lines.append("inline constexpr NotificationLayout kNotification%s{.frame = %s, .close = %s, .sign = %s, "
                     ".headline = %s, .message = %s, .lines = kNotification%sLines, .words = {.art = %s, "
                     ".headline = %s, .message = %s, .sample = %s, .code = %s}};"
                     % (name, box(notice["frame"]), box(notice["close"]), box(notice["sign"]), box(notice["headline_box"]),
                        box(notice["message_box"]), name, cpp_string(notice["art"]), cpp_string(notice["headline"]),
                        cpp_string(notice["message"]), cpp_string(notice["sample"]), cpp_string(code)))


def header(layout, source):
    """The header holding LAYOUT, saying it came from SOURCE."""
    lines = ["/**", " * @file", " * @brief Where every part of the Cockpit stands, as the approved mockup",
             " *        measured in WebKit lays it out.", " *",
             " * Generated by scripts/build/f12_layout.py from %s. Do not edit by hand:" % source,
             " * measure the mockup again with tools/f12-mockup/measure.mjs.", " */", "",
             "#ifndef %s" % HEADER_GUARD, "#define %s" % HEADER_GUARD, "",
             '#include "interface/f12/menu_layout.hpp"', '#include "interface/f12/notification_layout.hpp"', "",
             "#include <array>", "#include <string_view>", "",
             "namespace prvsly::f12::generated {", ""]
    menu = layout["menu"]
    lines.append("/// The menu's frame.")
    lines.append("inline constexpr Box kMenuFrame = %s;" % box(menu["frame"]))
    lines.append("/// Each entry's row, from the top.")
    lines.append("inline constexpr std::array<Box, %d> kMenuEntries{{%s}};" % (len(menu["entries"]), ", ".join(box(each) for each in menu["entries"])))
    if len(menu["words"]) != len(menu["entries"]):
        raise LayoutError("the menu has %d entries and %d entries' words" % (len(menu["entries"]), len(menu["words"])))
    words("kMenuWords", menu["words"], "Each entry's words, from the top.", lines)
    lines.append("")
    for panel in PANELS:
        if panel not in layout["panels"]:
            raise LayoutError("no panel %s" % panel)
        measured = layout["panels"][panel]
        table("k" + panel, measured["parts"], lines)
        lines.append("/// The %s panel%s." % (panel, " as it stands for an optical or floppy drive" if panel == "DisksOtherDrive" else ""))
        lines.append("inline constexpr PanelLayout k%s{.frame = %s, .title = %s, .parts = k%sParts};"
                     % (panel, box(measured["frame"]), cpp_string(measured["title"]), panel))
        lines.append("")
    attention(layout["questions"], QUESTIONS, "kQuestion", "question", lines)
    attention(layout["choosers"], CHOOSERS, "kChooser", "chooser", lines)
    attention(layout["messages"], MESSAGES, "kMessage", "message", lines)
    lines.append("")
    notifications(layout["notifications"], lines)
    lines += ["", "}  // namespace prvsly::f12::generated", "", "#endif  // %s" % HEADER_GUARD, ""]
    return "\n".join(lines)


def main(arguments):
    """Writes the header (see the module's docstring)."""
    if len(arguments) != 2:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    source, out = arguments
    try:
        with open(source, encoding="utf-8") as measured:
            text = header(json.load(measured), source)
    except (OSError, ValueError, KeyError, LayoutError) as error:
        print("f12_layout: %s" % error, file=sys.stderr)
        return 1
    kit_tokens.write_if_changed(out, text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
