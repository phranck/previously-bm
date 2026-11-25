#!/usr/bin/env python3
"""The dependency gate: what every module includes against its module.mk.

    python3 scripts/gates/depends.py

Reads the tree it sits in and fails, naming each problem, when

- a module's folder holds a source or a test its module.mk doesn't list,
  or the module.mk lists one, or a header of its interface, that isn't
  there;
- a file outside a module, in another module or outside them all,
  includes a header the module keeps private: one its "interface" doesn't
  name;
- a quoted include doesn't name its file from the tree's root;
- a module's own files include a module or a file outside the modules
  that its "depends" doesn't name, or "depends" names one they don't
  include; and the same for its tests and "test_depends";
- a module depends on a layer above its own (LAYERS);
- a file outside the boards and the tests includes one of Circle's headers
  or mbed TLS's (<circle/...>, <circle-mbedtls/...>, <mbedtls/...>,
  CIRCLE_LAYERS);
- the modules depend on each other in a circle;
- code under a module root sits in no module.

A folder without a module.mk inside a module's folder belongs to that
module, such as the stand-ins the heap patch's test builds against.
"""

import functools
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# Where the build lists the folders modules live in.
MODULES_MAKEFILE = os.path.join("scripts", "build", "modules.mk")
MODULE_ROOTS_VARIABLE = "PRVSLY_MODULE_ROOTS"
# What each layer may depend on: only itself and the layers below it. The
# boards start everything, so they come last.
LAYERS = {
    "core": {"core"},
    "host": {"core", "host"},
    "emulator": {"core", "host", "emulator"},
    "interface": {"core", "host", "emulator", "interface"},
    "boards": {"core", "host", "emulator", "interface", "boards"},
    "patches": {"core"},
    "tests": {"core"},
}
# The makefiles that write headers no tree holds: the test build's switch
# (kernel.mk's prvsly_write_if_changed), and the kit's headers and the F12
# menu's layout (kit.mk). The names are read out of them, so a header the
# build begins to write needs no second entry here.
GENERATING_MAKEFILES = (os.path.join("scripts", "build", "kernel.mk"), os.path.join("scripts", "build", "kit.mk"))
# A header's name where a makefile writes it: after a folder's slash,
# "prvsly_" and the rest of a C or C++ header's name.
GENERATED_HEADER = re.compile(r"/(prvsly_\w+\.(?:hpp|h))\b")

MODULE_FILE = "module.mk"
CODE_SUFFIXES = (".cpp", ".hpp", ".h")
C_SUFFIX = ".c"
HEADER_SUFFIXES = (".hpp", ".h")
# Folders outside our code: the vendored projects and what the build writes.
SKIPPED = {"third_party", "build", "build-sanitize", "out"}
SOURCE_SUFFIX = ".cpp"
TEST_SUFFIX = "_test.cpp"
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
# An include of one of Circle's own headers, or of mbed TLS's and the glue
# circle-stdlib puts between the two, in angle brackets: the kernel build
# hands every file their include paths (scripts/build/kernel.mk), so only
# this gate keeps them in the layers that may know Circle.
CIRCLE_INCLUDE = re.compile(r"^\s*#\s*include\s*<((?:circle|circle-mbedtls|mbedtls)/[^>]+)>", re.M)
# The layers whose files may include Circle's headers: the boards, which
# wrap Circle for the layers above, and the tests of Circle's own code
# (tests/circle).
CIRCLE_LAYERS = ("boards", "tests")
ASSIGNMENT = re.compile(r"^([\w./+-]+)\s*(?:\+=|:=|=)\s*(.*)$")
# A module.mk's first line: the module's name and what it holds.
SUMMARY = re.compile(r"^#\s*([\w./-]+):\s*(.+)$")


class Module:
    """A module as its module.mk declares it."""

    def __init__(self, name):
        self.name = name
        self.sources = set()
        self.tests = set()
        self.depends = set()
        self.test_depends = set()
        self.interface = set()
        self.boards = set()
        self.summary = ""


def module_roots(root):
    """The folders the tree at ROOT keeps its modules in, as its
    MODULES_MAKEFILE lists them; none if it lists none."""
    path = os.path.join(root, MODULES_MAKEFILE)
    if not os.path.isfile(path):
        return []
    with open(path, encoding="utf-8") as makefile:
        for line in makefile:
            match = ASSIGNMENT.match(line.strip())
            if match and match.group(1) == MODULE_ROOTS_VARIABLE:
                return match.group(2).split()
    return []


def read_modules(root, roots):
    """The modules of the tree at ROOT by name, from every module.mk under
    the module roots ROOTS."""
    modules = {}
    for module_root in roots:
        for folder, _, files in os.walk(os.path.join(root, module_root)):
            if MODULE_FILE in files:
                read_module_file(root, os.path.join(folder, MODULE_FILE), modules)
    return modules


def read_module_file(root, path, modules):
    """Adds what the module.mk at PATH declares to MODULES."""
    declared = {}
    summaries = {}
    with open(path, encoding="utf-8") as module_file:
        for line in module_file:
            summary = SUMMARY.match(line.strip())
            if summary and not summaries:
                summaries[summary.group(1)] = summary.group(2)
            match = ASSIGNMENT.match(line.strip())
            if match:
                key, value = match.group(1), match.group(2).split()
                declared.setdefault(key, []).extend(value)
    for name in declared.get("MODULES", []):
        module = modules.setdefault(name, Module(name))
        module.sources.update(declared.get(name + ".sources", []))
        module.tests.update(test + SOURCE_SUFFIX for test in declared.get(name + ".tests", []))
        for test in declared.get("CUSTOM_TESTS", []):
            if os.path.dirname(test) == name:
                module.tests.update(custom_test_files(declared, test))
        module.depends.update(declared.get(name + ".depends", []))
        module.test_depends.update(declared.get(name + ".test_depends", []))
        module.interface.update(declared.get(name + ".interface", []))
        module.boards.update(declared.get(name + ".raspi", []))
        module.summary = summaries.get(name, module.summary)


def custom_test_files(declared, test):
    """The test files the custom test TEST builds from, which its module's
    folder has to hold: the ones its "<test>.sources" names, as for a test
    built twice from one file with other flags, or else TEST's own name
    with SOURCE_SUFFIX. DECLARED is what the module.mk assigns, by key."""
    named = [path for path in declared.get(test + ".sources", []) if path.endswith(TEST_SUFFIX)]
    return named or [test + SOURCE_SUFFIX]


@functools.cache
def generated_headers():
    """The headers this tree's build writes, by name, as its
    GENERATING_MAKEFILES name them. Read from the build beside this gate
    rather than from the tree it checks, since a tree the tests make up has
    no makefiles."""
    names = set()
    for makefile in GENERATING_MAKEFILES:
        with open(os.path.join(ROOT, makefile), encoding="utf-8") as text:
            names.update(GENERATED_HEADER.findall(text.read()))
    return frozenset(names)


def includes(root, path, problems=None):
    """What the file at PATH, from ROOT, includes in quotes, each as a path
    from ROOT. Where PROBLEMS is given, an include that isn't rooted is one;
    elsewhere, such an include is a file's own neighbor and left out."""
    found = set()
    with open(os.path.join(root, path), encoding="utf-8", errors="replace") as source:
        text = source.read()
    for name in INCLUDE.findall(text):
        if os.path.isfile(os.path.join(root, name)):
            found.add(os.path.normpath(name))
        elif problems is not None and name not in generated_headers():
            problems.append("%s: #include \"%s\" doesn't name the file from the tree's root" % (path, name))
    return found


def code_files(root):
    """Every C and C++ file of the tree at ROOT, as paths from ROOT, but for
    the vendored code and what the build writes."""
    for folder, folders, files in os.walk(root):
        folders[:] = sorted(name for name in folders if name not in SKIPPED and not name.startswith("."))
        for name in sorted(files):
            if name.endswith(CODE_SUFFIXES + (C_SUFFIX,)):
                yield os.path.relpath(os.path.join(folder, name), root)


def enclosing(modules, folder):
    """The module FOLDER is, or lies in; None if it lies in none."""
    while folder:
        if folder in modules:
            return folder
        folder = os.path.dirname(folder)
    return None


def owner(modules, path):
    """The module the file at PATH belongs to, or PATH itself outside them."""
    return enclosing(modules, os.path.dirname(path)) or path


def check_files(root, module, problems):
    """Compares a module's folder with the sources and tests it lists.
    Returns the folder's own code files and its tests."""
    files = sorted(os.listdir(os.path.join(root, module.name)))
    paths = [module.name + "/" + name for name in files if name.endswith(CODE_SUFFIXES)]
    tests = {path for path in paths if path.endswith(TEST_SUFFIX)}
    sources = {path for path in paths if path.endswith(SOURCE_SUFFIX)} - tests
    for path in sorted(sources - module.sources):
        problems.append("%s: %s isn't in its sources" % (module.name, path))
    for path in sorted(module.sources - sources):
        problems.append("%s: its sources name %s, which isn't in its folder" % (module.name, path))
    for path in sorted(tests - module.tests):
        problems.append("%s: %s isn't among its tests" % (module.name, path))
    for path in sorted(module.tests - tests):
        problems.append("%s: its tests name %s, which isn't in its folder" % (module.name, path))
    headers = {path for path in paths if path.endswith(HEADER_SUFFIXES)}
    for path in sorted(module.interface - headers):
        problems.append("%s: its interface names %s, which isn't a header in its folder" % (module.name, path))
    return [path for path in paths if path not in tests], sorted(tests)


def compare(module, key, declared, needed, problems):
    """Reports what NEEDED holds that DECLARED doesn't, and the reverse."""
    for name in sorted(needed - declared):
        problems.append("%s: includes %s, which its %s doesn't name" % (module.name, name, key))
    for name in sorted(declared - needed):
        problems.append("%s: its %s names %s, which it doesn't include" % (module.name, key, name))


def layer(name):
    """The layer of the module NAME: its first folder."""
    return name.split("/", 1)[0]


def check_layers(modules, problems):
    """Reports every dependency on a module of a layer above."""
    for module in modules.values():
        allowed = LAYERS.get(layer(module.name), set())
        for name in sorted((module.depends | module.test_depends) & set(modules)):
            if layer(name) not in allowed:
                problems.append("%s: depends on %s, a layer above %s" % (module.name, name, layer(module.name)))


def check_circles(modules, problems):
    """Reports each circle of modules that depend on each other."""
    done, path = set(), []

    def visit(name):
        if name in path:
            problems.append("a circle: " + " -> ".join(path[path.index(name):] + [name]))
            return
        if name in done:
            return
        path.append(name)
        for depend in sorted(modules[name].depends & set(modules)):
            visit(depend)
        path.pop()
        done.add(name)

    for name in sorted(modules):
        visit(name)


def check_interfaces(root, modules, problems):
    """Reports every include of a header a module keeps private, from a
    file that isn't the module's."""
    for path in code_files(root):
        mine = owner(modules, path)
        for name in sorted(includes(root, path)):
            theirs = owner(modules, name)
            if theirs in modules and theirs != mine and name not in modules[theirs].interface:
                problems.append("%s: includes %s, which %s keeps private" % (path, name, theirs))


def check_circle_includes(root, problems):
    """Reports every include of one of Circle's headers from a file outside
    the CIRCLE_LAYERS, whether in a module or outside them all."""
    for path in code_files(root):
        if layer(path) in CIRCLE_LAYERS:
            continue
        with open(os.path.join(root, path), encoding="utf-8", errors="replace") as source:
            text = source.read()
        for name in CIRCLE_INCLUDE.findall(text):
            problems.append("%s: includes <%s>, a header of Circle or mbed TLS, which only %s may include"
                            % (path, name, " and ".join(CIRCLE_LAYERS)))


def check_orphans(root, roots, modules, problems):
    """Reports code under one of the module roots ROOTS that belongs to no
    module."""
    for module_root in roots:
        for folder, _, files in os.walk(os.path.join(root, module_root)):
            relative = os.path.relpath(folder, root)
            if any(name.endswith(CODE_SUFFIXES) for name in files) and enclosing(modules, relative) is None:
                problems.append("%s: code in no module (it has no %s)" % (relative, MODULE_FILE))


def check(root):
    """Every problem of the tree at ROOT, as lines for people."""
    problems = []
    roots = module_roots(root)
    if not roots:
        problems.append("%s lists no %s" % (MODULES_MAKEFILE, MODULE_ROOTS_VARIABLE))
    for module_root in roots:
        if module_root not in LAYERS:
            problems.append("%s: a module root with no layer in LAYERS" % module_root)
    modules = read_modules(root, roots)
    for module in modules.values():
        own, tests = check_files(root, module, problems)
        needed = {owner(modules, name) for path in own for name in includes(root, path, problems)}
        needed.discard(module.name)
        compare(module, "depends", module.depends, needed, problems)
        for_tests = {owner(modules, name) for path in tests for name in includes(root, path, problems)}
        compare(module, "test_depends", module.test_depends, for_tests - needed - {module.name}, problems)
    check_layers(modules, problems)
    check_circles(modules, problems)
    check_interfaces(root, modules, problems)
    check_circle_includes(root, problems)
    check_orphans(root, roots, modules, problems)
    return problems, len(modules)


def main():
    """Checks this tree and says what it found."""
    problems, count = check(ROOT)
    for problem in problems:
        print(problem, file=sys.stderr)
    if problems:
        return 1
    print("Dependencies: each of the %d modules includes what its %s declares, nothing above its layer,"
          " and no other module's private header; only %s include Circle's and mbed TLS's headers."
          % (count, MODULE_FILE, " and ".join(CIRCLE_LAYERS)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
