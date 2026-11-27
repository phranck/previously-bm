#!/usr/bin/env python3
"""The files a release is built from, and whether each one is committed.

    import release_inputs
    release_inputs.problems(["pi4", "pi5"])

A release's kernels are built from the files that make's dependency graph
reaches from each board's release kernel: every source and header its
objects were compiled from, as the compiler recorded them, every file a
generated source is made from, every patch, and every makefile make read,
each module.mk included. The Makefile's own goal adds what the boards'
libraries are made from, their patches among them. The card adds the tree's
files that the Makefile copies onto it (print-card-sources). Together they
are the release's inputs. They are read from make, so nothing here lists
them.

problems() names every input that is not a file of its repository's last
commit, whether it is untracked, ignored or changed since, and every
submodule whose checkout is not the revision its parent pins. A file that no
release reads, such as a local note or a report, is never one. What the
build writes into build/ is made from the inputs, so it is not one either.
check_card.py --release refuses a card while any of these is found.

Only Python's standard library is needed (docs/adr/0008).
"""

import collections
import dataclasses
import os
import re
import subprocess

import make_environment

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
# The folder every build writes into, relative to the tree's root
# (.gitignore's /build/). Its files are made from the inputs.
BUILD_FOLDER = "build"
# The kernel's makefile and the setting that makes its build a release
# (scripts/build/kernel.mk).
KERNEL_MAKEFILE = "scripts/build/kernel.mk"
RELEASE_SETTING = "PRVSLY_TEST_API=0"
# The Makefile's target that prints the tree's files the card holds.
CARD_SOURCES_TARGET = "print-card-sources"
# What make -p prints: the heading of its rules, the variable that names the
# goal, and the one that names every makefile make read.
FILES_HEADING = "# Files"
DEFAULT_GOAL_VARIABLE = ".DEFAULT_GOAL"
MAKEFILE_LIST_VARIABLE = "MAKEFILE_LIST"
# A rule's line in make -p's Files section: "TARGET: PREREQUISITES" or
# "TARGET:: PREREQUISITES". The groups are the target and the prerequisites.
RULE = re.compile(r"^([^#\s][^:]*?)::?(?!=)(.*)$")
# A variable's line in make -p's variables: "NAME := VALUE" or "NAME =
# VALUE". The groups are the name and the value.
VARIABLE = re.compile(r"^(\S+) :?= ?(.*)$")
# The word that puts the order-only prerequisites after the others.
ORDER_ONLY = "|"
# make -q's exit statuses: 0 where the goal is up to date, 1 where something
# would be built. Any other status is an error.
UP_TO_DATE = 0
OUT_OF_DATE = 1
# A line of git submodule status: the state, the commit checked out and the
# path, then a description in brackets where git has one. The state is " "
# for the commit the parent's index names, "+" for another one, "-" for a
# submodule that is not checked out and "U" for one in a merge conflict.
SUBMODULE_LINE = re.compile(r"^([ +\-U])([0-9a-f]+) (.+?)(?: \(.*\))?$")
NOT_CHECKED_OUT = "-"
# The words of a submodule's entry in its parent's tree (git ls-tree): its
# mode, its type and the commit it pins.
GITLINK_FIELDS = 3
# What git separates the names it prints with under -z.
GIT_NAME_SEPARATOR = "\0"
# The path of the tree's root among the repositories: the root itself.
TREE_REPOSITORY = ""
# The lines for people that problems() gives.
NOT_COMMITTED = "Not in the last commit, and a release is built from it: %s"
CHANGED = "Changed since the last commit, and a release is built from it: %s"
UNPINNED = "%s is checked out at %s, and %s pins %s: check out the pinned revision (git submodule update --recursive)"
NOT_PINNED = "%s is not in the last commit of %s: commit it there"
OLDER = "The %s kernel in build/ is older than files it is built from: build it again"
UNKNOWN = "The inputs of %s cannot be read from make: %s"


class InputsUnknown(Exception):
    """make could not say what a goal is built from. The message says which
    goal and why, for people."""


@dataclasses.dataclass
class Database:
    """What make -p printed after reading a makefile and checking its goal.

    PREREQUISITES maps each file make knows to the files it is made from,
    the order-only ones included, as make names them: relative to the folder
    make ran in, or absolute. VARIABLES maps a variable's name to its value,
    as make printed it."""

    prerequisites: dict
    variables: dict


def read_database(text):
    """The Database in TEXT, what make -p printed: the rules of its Files
    section and the variables before it."""
    prerequisites = collections.defaultdict(list)
    variables = {}
    in_files = False
    for line in text.splitlines():
        if line == FILES_HEADING:
            in_files = True
            continue
        match = (RULE if in_files else VARIABLE).match(line)
        if match is None:
            continue
        if in_files:
            prerequisites[match.group(1)].extend(word for word in match.group(2).split() if word != ORDER_ONLY)
        else:
            variables[match.group(1)] = match.group(2).strip()
    return Database(dict(prerequisites), variables)


def reached(database, goals):
    """Every name make knows a file by that one of GOALS is made from, the
    GOALS and their prerequisites' prerequisites included, in DATABASE."""
    found = set()
    waiting = list(goals)
    while waiting:
        name = waiting.pop()
        if name not in found:
            found.add(name)
            waiting.extend(database.prerequisites.get(name, ()))
    return found


def tree_path(name, root):
    """NAME, a file as make or the compiler names it from ROOT, as a path
    relative to ROOT, with symbolic links resolved. None where it lies
    outside ROOT or in BUILD_FOLDER."""
    real_root = os.path.realpath(root)
    path = os.path.realpath(os.path.join(real_root, name))
    if not path.startswith(real_root + os.sep):
        return None
    relative = os.path.relpath(path, real_root)
    return None if relative.split(os.sep)[0] == BUILD_FOLDER else relative


def tree_files(names, root):
    """The files of NAMES, as make names them from ROOT, that lie in ROOT
    outside BUILD_FOLDER, as paths relative to ROOT. A name that is no file,
    such as a phony target or a folder, is left out."""
    paths = (tree_path(name, root) for name in names)
    return {path for path in paths if path is not None and os.path.isfile(os.path.join(root, path))}


def goal_inputs(root, arguments, environment):
    """What make, run in ROOT with ARGUMENTS and ENVIRONMENT, builds its goal
    from: the files of the tree at ROOT that the goal and every makefile make
    read reach in make's dependency graph (tree_files()), and whether the
    goal is up to date. The goal is the default goal of the makefile
    ARGUMENTS name. Raises InputsUnknown where make fails."""
    command = ["make", "--no-print-directory", "-p", "-q", *arguments]
    result = subprocess.run(command, cwd=root, env=environment, capture_output=True, text=True, check=False)
    database = read_database(result.stdout)
    goal = database.variables.get(DEFAULT_GOAL_VARIABLE)
    if result.returncode not in (UP_TO_DATE, OUT_OF_DATE) or not goal:
        lines = result.stderr.strip().splitlines()
        raise InputsUnknown(UNKNOWN % (goal or " ".join(arguments), lines[-1] if lines else "make failed"))
    makefiles = database.variables.get(MAKEFILE_LIST_VARIABLE, "").split()
    return tree_files(reached(database, [goal] + makefiles), root), result.returncode == UP_TO_DATE


def card_sources(root, environment):
    """The tree's files the card holds, as the Makefile at ROOT prints them
    (CARD_SOURCES_TARGET), relative to ROOT. Raises InputsUnknown where make
    fails."""
    result = subprocess.run(["make", "--no-print-directory", "-s", CARD_SOURCES_TARGET], cwd=root, env=environment,
                            capture_output=True, text=True, check=False)
    if result.returncode != UP_TO_DATE:
        lines = result.stderr.strip().splitlines()
        raise InputsUnknown(UNKNOWN % ("the card", lines[-1] if lines else "make failed"))
    return tree_files(result.stdout.split(), root)


def git(repository, *arguments):
    """What git prints for ARGUMENTS in REPOSITORY, a folder. Raises
    subprocess.CalledProcessError where git fails."""
    return subprocess.run(["git", "-C", repository, *arguments], capture_output=True, text=True, check=True).stdout


def submodules(root):
    """Every submodule of the tree at ROOT that is checked out, theirs
    included, as a dict from its path relative to ROOT to the commit it has
    checked out."""
    checked_out = {}
    for line in git(root, "submodule", "status", "--recursive").splitlines():
        match = SUBMODULE_LINE.match(line)
        if match and match.group(1) != NOT_CHECKED_OUT:
            checked_out[match.group(3)] = match.group(2)
    return checked_out


def repository_of(path, repositories):
    """The path, relative to the tree's root, of the repository of
    REPOSITORIES, submodules' paths, that holds PATH: the longest one PATH
    lies in, or TREE_REPOSITORY where it lies in none."""
    holding = [repository for repository in repositories if path.startswith(repository + os.sep)]
    return max(holding, key=len) if holding else TREE_REPOSITORY


def unpinned(root, checked_out):
    """A line for people for each submodule of CHECKED_OUT, as submodules()
    gives it for the tree at ROOT, whose commit is not the one the last
    commit of its parent pins."""
    found = []
    for path, commit in sorted(checked_out.items()):
        parent = repository_of(path, checked_out)
        entry = git(os.path.join(root, parent), "ls-tree", "HEAD", "--", os.path.relpath(path, parent or "."))
        fields = entry.split(None, GITLINK_FIELDS)
        parent_name = parent or "the tree"
        if len(fields) < GITLINK_FIELDS:
            found.append(NOT_PINNED % (path, parent_name))
        elif fields[GITLINK_FIELDS - 1] != commit:
            found.append(UNPINNED % (path, commit, parent_name, fields[GITLINK_FIELDS - 1]))
    return found


def uncommitted(root, inputs, checked_out):
    """A line for people for each of INPUTS, files relative to ROOT, that is
    not a file of its repository's last commit, or that has changed since.
    CHECKED_OUT is submodules() of ROOT, which says what repository holds
    each file."""
    by_repository = collections.defaultdict(list)
    for path in inputs:
        by_repository[repository_of(path, checked_out)].append(path)
    found = []
    for repository, paths in by_repository.items():
        folder = os.path.join(root, repository)
        committed = set(git(folder, "ls-tree", "-r", "-z", "--name-only", "HEAD").split(GIT_NAME_SEPARATOR))
        changed = set(git(folder, "diff", "--name-only", "-z", "--no-renames", "--ignore-submodules=all",
                          "HEAD").split(GIT_NAME_SEPARATOR))
        for path in paths:
            name = os.path.relpath(path, repository or ".")
            if name not in committed:
                found.append(NOT_COMMITTED % path)
            elif name in changed:
                found.append(CHANGED % path)
    return sorted(found)


def problems(boards, root=ROOT):
    """Every reason, as lines for people, that the tree at ROOT is not what
    a release of the kernels of BOARDS ("pi4", "pi5") and its card is built
    from: an input that is not committed (uncommitted()), a submodule off
    its pin (unpinned()), a kernel in build/ older than its inputs, and
    inputs that make cannot name. An empty list where there is none.

    The Makefile's own goal is never up to date for make -q, because each
    board's target runs the kernel's makefile again, so only its inputs
    count."""
    found = []
    inputs = set()
    try:
        environment = make_environment.with_toolchain(root)
    except subprocess.CalledProcessError as error:
        return [UNKNOWN % ("the toolchain", error)]
    try:
        inputs |= goal_inputs(root, [], environment)[0]
    except InputsUnknown as error:
        found.append(str(error))
    for board in boards:
        try:
            files, current = goal_inputs(root, ["-f", KERNEL_MAKEFILE, "BOARD=" + board, RELEASE_SETTING],
                                         environment)
        except InputsUnknown as error:
            found.append(str(error))
            continue
        inputs |= files
        if not current:
            found.append(OLDER % board)
    try:
        inputs |= card_sources(root, environment)
    except InputsUnknown as error:
        found.append(str(error))
    checked_out = submodules(root)
    return found + unpinned(root, checked_out) + uncommitted(root, inputs, checked_out)
