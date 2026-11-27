#!/usr/bin/env python3
"""Names the kernel's code addresses of a profile recording with the symbols
of the kernel's ELF.

    import profiler_symbols
    path = profiler_symbols.recording_elf(recording.board, recording.commit)
    symbols = profiler_symbols.SymbolTable.of_elf(path)
    symbols.function_at(address)   # the Function the address lies in, or None
    symbols.name_at(address)       # its name, or the address as text

The ELF is the one a build for the recording's board writes,
build/<board>/previously-<board>.elf. A test build and a release share that
folder, so recording_elf() refuses an ELF that is not a test build of the
commit the recording names, read from the banner as scripts/build/
kernel_build.py reads a kernel image's.

The symbols are read once with the toolchain's nm, which `make -s
print-toolchain-nm` names, and each address is found by binary search and
kept. A function the compiler inlined has no symbol, so its addresses belong
to the function it was inlined into.

Only Python's standard library is needed (docs/adr/0008).
"""

import bisect
import dataclasses
import os
import subprocess

import testloop
import kernel_build  # noqa: E402,I100 (scripts/build, on the path testloop.py gives it)
import make_environment  # noqa: E402,I100 (scripts/build, as above)

# The make target that prints the path of the toolchain's nm (Makefile).
NM_TARGET = "print-toolchain-nm"
# What nm is asked for: the symbols defined in the file, sorted by address,
# each with its size where it has one, C++ names demangled.
NM_OPTIONS = ("--defined-only", "--numeric-sort", "--print-size", "--demangle")
# The types nm gives a symbol in a code section: T and t for a global and a
# local one, W and w for a weak one.
CODE_TYPES = frozenset("TtWw")
# The base nm prints an address and a size in: hexadecimal.
NM_BASE = 16
# How an address without a function is named: eight hexadecimal digits.
ADDRESS_FORMAT = "0x%08x"
# The extension of a build's ELF beside its image (TARGET in
# scripts/build/kernel.mk).
ELF_EXTENSION = ".elf"
# The bytes of an AArch64 instruction: `4`. A symbol without a size that no
# other follows reaches over one instruction.
INSTRUCTION_BYTES = 4
# make is run without the job server of a make this may run under, whose
# descriptors Python closes (make_environment.py).
MAKE_ENV = make_environment.without_parent_make()


class SymbolError(Exception):
    """An ELF that cannot name a recording's addresses, with a message that
    says why and what to do."""


@dataclasses.dataclass(frozen=True)
class Function:
    """A function of the kernel: its first address START, the address END
    after its last byte, and its NAME as nm demangles it."""

    start: int
    end: int
    name: str


def parse_nm(output):
    """The Functions in OUTPUT, what nm prints with NM_OPTIONS, sorted by
    their start.

    Only symbols of CODE_TYPES are functions. One without a size reaches to
    the next function's start, or over one instruction where none follows.
    Of several symbols at one address the first one with a size is kept."""
    found = {}
    for line in output.splitlines():
        parts = line.split(None, 3)
        if len(parts) == 4 and len(parts[2]) == 1:
            address, size, kind, name = parts
            size = int(size, NM_BASE)
        elif len(parts) == 3 and len(parts[1]) == 1:
            (address, kind, name), size = parts, None
        else:
            continue
        start = int(address, NM_BASE)
        if kind in CODE_TYPES and (start not in found or (found[start][0] is None and size is not None)):
            found[start] = (size, name)
    starts = sorted(found)
    functions = []
    for index, start in enumerate(starts):
        size, name = found[start]
        if size is None:
            size = (starts[index + 1] - start) if index + 1 < len(starts) else INSTRUCTION_BYTES
        functions.append(Function(start, start + size, name))
    return functions


class SymbolTable:
    """The kernel's functions by address, which names the addresses of a
    recording."""

    def __init__(self, functions):
        """A table of FUNCTIONS, Functions sorted by their start."""
        self.functions = list(functions)
        self.starts = [function.start for function in self.functions]
        self.found = {}

    @classmethod
    def of_elf(cls, path):
        """The table of the ELF at PATH, read with the toolchain's nm.
        Raises SymbolError where make names no nm or nm fails."""
        try:
            nm = subprocess.run(["make", "-s", NM_TARGET], cwd=testloop.ROOT, env=MAKE_ENV, check=True,
                                capture_output=True, text=True).stdout.strip()
            output = subprocess.run([nm, *NM_OPTIONS, path], check=True, capture_output=True, text=True).stdout
        except (OSError, subprocess.CalledProcessError) as error:
            raise SymbolError("the symbols of %s cannot be read with the toolchain's nm: %s" % (path, error))
        return cls(parse_nm(output))

    def function_at(self, address):
        """The Function ADDRESS lies in, None where it lies in none."""
        if address not in self.found:
            index = bisect.bisect_right(self.starts, address) - 1
            function = self.functions[index] if index >= 0 else None
            self.found[address] = function if function is not None and address < function.end else None
        return self.found[address]

    def name_at(self, address):
        """The name of the function ADDRESS lies in, or ADDRESS as
        ADDRESS_FORMAT where it lies in none."""
        function = self.function_at(address)
        return function.name if function is not None else ADDRESS_FORMAT % address


def elf_path(board):
    """The ELF a build for BOARD, a board's name as a recording's header
    gives it, writes. Raises testloop.TestLoopError for a board testloop.py
    knows no kernel of."""
    raspi, image = testloop.board(board)
    return os.path.join(testloop.build_folder(raspi), os.path.splitext(image)[0] + ELF_EXTENSION)


def require_recording_elf(path, commit):
    """Raises SymbolError unless the ELF at PATH is a test build of COMMIT,
    which is what a recording's header names; the message says how to build
    the right one."""
    try:
        with open(path, "rb") as elf:
            content = elf.read()
    except OSError as error:
        raise SymbolError("%s cannot be read (%s): build the test kernel of %s with %s"
                          % (path, error.strerror, commit, testloop.TEST_BUILD_COMMAND))
    if not kernel_build.is_test_build(content):
        raise SymbolError("%s is a release, and the recording comes from a test build of %s: build it with %s"
                          % (path, commit, testloop.TEST_BUILD_COMMAND))
    built = kernel_build.banner_commit(content)
    if built != commit:
        raise SymbolError("%s is a test build of %s, and the recording comes from %s: check out %s and build "
                          "it with %s" % (path, built, commit, commit, testloop.TEST_BUILD_COMMAND))


def recording_elf(board, commit):
    """The ELF that names the addresses of a recording of BOARD and COMMIT,
    as its header names them: elf_path(BOARD), once require_recording_elf()
    has found it a test build of COMMIT."""
    path = elf_path(board)
    require_recording_elf(path, commit)
    return path
