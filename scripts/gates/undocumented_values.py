#!/usr/bin/env python3
"""The enumerators, anonymous enums and members of anonymous types that
Doxygen passes without a comment, for the documentation gate (docs.sh).

    scripts/gates/undocumented_values.py XML_FOLDER

reads the XML Doxygen wrote into XML_FOLDER and prints one line per
enumerator, per anonymous enum and per member of an anonymous struct, union
or enum that has neither a brief nor a detailed description, as
`FILE:LINE: error: ...`, the line being its declaration's or, for an
enumerator, its enum's. It exits with `FOUND` where it printed one and with
`USAGE` without a folder. Doxygen itself warns about none of them, though
WARN_IF_UNDOCUMENTED is set (scripts/gates/Doxyfile).

Only Python's standard library is needed (docs/adr/0008). Its XML parser
reads nothing but what Doxygen wrote from this tree.
"""

import os
import sys
import xml.etree.ElementTree as ElementTree

# The exit status where every value is documented.
CLEAN = 0
# The exit status where one is not.
FOUND = 1
# The exit status without a folder.
USAGE = 2
# What Doxygen begins the name of an anonymous enum, struct or union with.
ANONYMOUS_MARK = "@"
# The files of the XML folder that describe no code.
NOT_CODE = ("index.xml", "Doxyfile.xml")
# The elements that hold a comment's text.
DESCRIPTIONS = ("briefdescription", "detaileddescription")


def described(element):
    """Whether ELEMENT has a brief or a detailed description with any text in
    it. Only ELEMENT's own descriptions count, not its enumerators'."""
    for tag in DESCRIPTIONS:
        part = element.find(tag)
        if part is not None and "".join(part.itertext()).strip():
            return True
    return False


def anonymous(name):
    """Whether NAME, the last part of a qualified name or a compound's whole
    name, is Doxygen's for an anonymous enum, struct or union."""
    return ANONYMOUS_MARK in name


def location(member):
    """The FILE and LINE of MEMBER's declaration, or `?` and `0` where Doxygen
    gives none."""
    where = member.find("location")
    if where is None:
        return "?", 0
    return where.get("file", "?"), int(where.get("line", "0"))


def findings(folder):
    """Every undocumented enumerator, anonymous enum and member of an
    anonymous type in the XML of FOLDER, each once, as (FILE, LINE, TEXT),
    sorted by file, line and text."""
    found = set()
    for file_name in sorted(os.listdir(folder)):
        if not file_name.endswith(".xml") or file_name in NOT_CODE:
            continue
        root = ElementTree.parse(os.path.join(folder, file_name)).getroot()
        for compound in root.iter("compounddef"):
            in_anonymous = anonymous(compound.findtext("compoundname") or "")
            kind = compound.get("kind", "type")
            for member in compound.iter("memberdef"):
                file, line = location(member)
                name = member.findtext("name") or ""
                if member.get("kind") == "enum":
                    enum = "an anonymous enum" if anonymous(name) else "the enum " + name
                    if anonymous(name) and not described(member):
                        found.add((file, line, "an anonymous enum has no comment."))
                    for value in member.iter("enumvalue"):
                        if not described(value):
                            found.add((file, line, "the enumerator %s of %s has no comment." % (
                                value.findtext("name"), enum)))
                elif in_anonymous and not described(member):
                    found.add((file, line, "the member %s of an anonymous %s has no comment." % (name, kind)))
    return sorted(found)


def main(arguments):
    """Prints the findings for the folder in ARGUMENTS (see the module's
    docstring) and gives the exit status."""
    if len(arguments) != 1:
        print(__doc__.strip().splitlines()[3].strip(), file=sys.stderr)
        return USAGE
    found = findings(arguments[0])
    for file, line, text in found:
        print("%s:%d: error: %s" % (file, line, text), file=sys.stderr)
    return FOUND if found else CLEAN


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
