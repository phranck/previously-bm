#!/usr/bin/env python3
"""Which of Previous's and zlib's sources the builds compile, read from
their own CMake files, written as a make fragment.

    previous_sources.py [PREVIOUS_SRC ZLIB]

prints the variables scripts/build/previous_library.mk builds the library from:

    PREVIOUS_CORE_SRCS       src/CMakeLists.txt's SOURCES
    PREVIOUS_CPU_SRCS        src/cpu's library, without what its generators write
    PREVIOUS_CPUGEN_SRCS     what gencpu writes
    PREVIOUS_CPUDEFS_SRC     what build68k writes
    PREVIOUS_SOFTFLOAT_SRCS  src/softfloat's library
    PREVIOUS_DSP_SRCS        src/dsp's library
    PREVIOUS_DEBUG_SRCS      src/debug's library
    PREVIOUS_SLIRP_SRCS      src/slirp's library
    ZLIB_SRCS                zlib's ZLIB_SRCS

each without the files the port replaces (REPLACED, each with its reason),
so a new revision of Previous needs no list copied by hand. The CMake
files are read only as far as they list sources: set(), add_library(),
add_custom_command()'s OUTPUT and COMMAND, and if()/elseif()/else() with
the options in OPTIONS on, as Previous's build is configured here
(emulator/previous/host/include/config.h).

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PREVIOUS_SRC = os.path.join(ROOT, "third_party", "previous", "src")
ZLIB = os.path.join(ROOT, "third_party", "zlib")

# Previous's build options as the builds configure them.
CONFIG_H = os.path.join(ROOT, "emulator", "previous", "host", "include", "config.h")
# An option config.h switches on, as the CMake files name it: "#define ENABLE_... 1".
ON_OPTION = re.compile(r"^#define\s+(ENABLE_[A-Z0-9_]+)\s+1\s*$", re.MULTILINE)


def on_options(path=CONFIG_H):
    """The ENABLE_ options config.h at PATH defines as 1: the ones the CMake
    files' if() tests take as on, every other being off, as in the build."""
    with open(path, encoding="utf-8") as config:
        return set(ON_OPTION.findall(config.read()))


# The options the CMake files test that are on here, read from config.h so
# the two can't disagree.
OPTIONS = on_options()

# Previous's sources the port replaces, by folder, each with its reason.
REPLACED = {
    "": {
        "main.c": "its main() and SDL main loop; emulator/previous/machine/ runs the CPU on the one thread there is",
        "enet_slirp.c": "SLiRP on a thread of its own; emulator/previous/network/ runs it on the emulator's",
        "enet_pcap.c": "the host's network card through libpcap, which no build has",
        "scandir.c": "scandir() and alphasort() for C libraries without them; only the SDL file selector calls them",
    },
    "slirp": {
        "rpc/csocket.c": "a thread for Previous's servers' sockets; emulator/previous/network/ polls them",
        "rpc/udpsocket.c": "the same, for UDP",
        "rpc/tcpsocket.c": "the same, for TCP",
    },
    "dimension": {
        "nd_sdl.cpp": "the NeXTdimension's SDL windows and repaint thread; emulator/previous/screen/nd_sdl.cpp holds no host window",
        "i860.cpp": "Previous's noncommercial i860 core; emulator/dimension/ uses MAME's BSD-licensed core instead",
        "i860dis.cpp": "the disassembler of Previous's noncommercial i860 core, which is not imported",
    },
}

# The folders src/CMakeLists.txt adds whose sources are read here.
READ_FOLDERS = ("cpu", "softfloat", "dsp", "debug", "slirp", "dimension")

# The folders it adds that no build here compiles, each with its reason.
LEFT_OUT_FOLDERS = {
    "gui-sdl": "the SDL front end, whose functions emulator/previous/ and the Control Board in interface/f12/ have",
    "ditool": "a separate disk image tool",
}

# The commands that write the CPU core's generated sources.
BUILD68K = "build68k"
GENCPU = "gencpu"

# The words in add_library() and add_custom_command() that aren't files.
LIBRARY_KEYWORDS = {"STATIC", "SHARED", "MODULE", "OBJECT", "EXCLUDE_FROM_ALL"}
CUSTOM_COMMAND_KEYWORDS = {"OUTPUT", "COMMAND", "DEPENDS", "WORKING_DIRECTORY", "COMMENT", "VERBATIM", "MAIN_DEPENDENCY",
                           "BYPRODUCTS", "IMPLICIT_DEPENDS", "APPEND", "USES_TERMINAL"}

COMMAND = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)\s*\(", re.MULTILINE)
VARIABLE = re.compile(r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}")
SOURCE = re.compile(r".*\.(c|cpp)$")


def without_comments(text):
    """TEXT without its comments: from a '#' outside a quoted string to the
    line's end."""
    lines = []
    for line in text.splitlines():
        quoted = False
        for index, character in enumerate(line):
            if character == '"':
                quoted = not quoted
            elif character == "#" and not quoted:
                line = line[:index]
                break
        lines.append(line)
    return "\n".join(lines)


def commands(text):
    """The commands of a CMake file: (name in lower case, its arguments)."""
    text = without_comments(text)
    position = 0
    while True:
        found = COMMAND.search(text, position)
        if found is None:
            return
        depth = 1
        end = found.end()
        while end < len(text) and depth > 0:
            depth += {"(": 1, ")": -1}.get(text[end], 0)
            end += 1
        yield found.group(1).lower(), text[found.end():end - 1].split()
        position = end


def condition(arguments):
    """Whether an if()'s ARGUMENTS hold: an option in OPTIONS, or NOT one
    that isn't; anything else is off."""
    if len(arguments) == 2 and arguments[0] == "NOT":
        return not condition(arguments[1:])
    return len(arguments) == 1 and arguments[0] in OPTIONS


class CMakeFile:
    """What a CMake file lists: its variables, its libraries, and the files
    its custom commands write, by the command that writes them."""

    def __init__(self, text):
        self.variables = {}
        self.libraries = {}
        self.outputs = {}
        self.subdirectories = []
        # Each if() open: whether its branch now runs, whether one already ran.
        branches = []
        for name, arguments in commands(text):
            if name == "if":
                runs = all(running for running, _ in branches) and condition(arguments)
                branches.append((runs, runs))
            elif name == "elseif" and branches:
                _, taken = branches[-1]
                runs = not taken and condition(arguments)
                branches[-1] = (runs, taken or runs)
            elif name == "else" and branches:
                _, taken = branches[-1]
                branches[-1] = (not taken, True)
            elif name == "endif" and branches:
                branches.pop()
            elif all(running for running, _ in branches):
                self.run(name, [self.expand(argument) for argument in arguments])

    def expand(self, argument):
        """ARGUMENT with ${VARIABLE} replaced by the variable's value."""
        return VARIABLE.sub(lambda match: " ".join(self.variables.get(match.group(1), [])), argument)

    def run(self, name, arguments):
        """Notes what a command lists."""
        words = " ".join(arguments).split()
        if name == "set" and words:
            self.variables[words[0]] = words[1:]
        elif name == "add_subdirectory" and words:
            self.subdirectories.append(words[0])
        elif name == "add_library" and words:
            self.libraries[words[0]] = [word for word in words[1:] if word not in LIBRARY_KEYWORDS]
        elif name == "add_custom_command" and "OUTPUT" in words and "COMMAND" in words:
            outputs = []
            for word in words[words.index("OUTPUT") + 1:]:
                if word in CUSTOM_COMMAND_KEYWORDS:
                    break
                outputs.append(os.path.basename(word))
            program = os.path.basename(words[words.index("COMMAND") + 1])
            self.outputs[program] = outputs


def read(path):
    """The CMake file at PATH."""
    with open(path, encoding="utf-8") as cmake:
        return CMakeFile(cmake.read())


def sources(names, folder=""):
    """The C and C++ files among NAMES, without those the port replaces in
    FOLDER."""
    replaced = REPLACED.get(folder, {})
    return [name for name in names if SOURCE.match(name) and name not in replaced]


def lists(previous_src=PREVIOUS_SRC, zlib=ZLIB):
    """The source lists, by make variable."""
    top = read(os.path.join(previous_src, "CMakeLists.txt"))
    cpu = read(os.path.join(previous_src, "cpu", "CMakeLists.txt"))
    generated = cpu.outputs.get(BUILD68K, []) + cpu.outputs.get(GENCPU, [])
    library = [name for names in cpu.libraries.values() for name in names]
    return {
        "PREVIOUS_CORE_SRCS": sources(top.variables.get("SOURCES", [])),
        "PREVIOUS_CPU_SRCS": [name for name in sources(library, "cpu") if name not in generated],
        "PREVIOUS_CPUGEN_SRCS": cpu.outputs.get(GENCPU, []),
        "PREVIOUS_CPUDEFS_SRC": cpu.outputs.get(BUILD68K, []),
        "PREVIOUS_SOFTFLOAT_SRCS": library_sources(previous_src, "softfloat"),
        "PREVIOUS_DSP_SRCS": library_sources(previous_src, "dsp"),
        "PREVIOUS_DEBUG_SRCS": library_sources(previous_src, "debug"),
        "PREVIOUS_SLIRP_SRCS": library_sources(previous_src, "slirp"),
        "PREVIOUS_DIMENSION_SRCS": library_sources(previous_src, "dimension"),
        "ZLIB_SRCS": sources(read(os.path.join(zlib, "CMakeLists.txt")).variables.get("ZLIB_SRCS", []), "zlib"),
    }


def library_sources(previous_src, folder):
    """The sources of the library FOLDER's CMake file adds, without those
    the port replaces."""
    cmake = read(os.path.join(previous_src, folder, "CMakeLists.txt"))
    return sources([name for names in cmake.libraries.values() for name in names], folder)


def main(arguments):
    """Prints the lists as make variables (see the module's docstring)."""
    if len(arguments) not in (0, 2):
        print(__doc__.strip(), file=sys.stderr)
        return 2
    found = lists(*arguments) if arguments else lists()
    print("# Written by scripts/build/previous_sources.py from Previous's and zlib's CMake files.")
    for variable, names in found.items():
        print("%s := %s" % (variable, " ".join(names)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
