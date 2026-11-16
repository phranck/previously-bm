#!/usr/bin/env python3
"""The environment for a make that a script or a test starts.

    import make_environment
    subprocess.run(["make", ...], env=make_environment.without_parent_make())
    subprocess.run(["make", ...], env=make_environment.with_toolchain(root))

A script that make runs inherits that make's own variables: its flags,
which name the descriptors of its job server, and its depth. Python closes
those descriptors, so a make the script starts would wait for a job server
it cannot reach and would take over its parent's command-line variables.
without_parent_make() leaves those variables out. with_toolchain() also puts
the toolchain the Makefile names first on the PATH, which the kernel's
makefile needs while it is read.

Only Python's standard library is needed (docs/adr/0008).
"""

import os
import subprocess

# The variables a make passes to what it runs about itself: its flags in
# every spelling, which name its job server's descriptors, and its depth.
PARENT_MAKE_VARIABLES = frozenset({"MAKEFLAGS", "MFLAGS", "GNUMAKEFLAGS", "MAKELEVEL"})
# The Makefile's target that prints the folder of the toolchain's programs.
TOOLCHAIN_TARGET = "print-toolchain-bin"


def without_parent_make(environment=None):
    """ENVIRONMENT, a mapping of variables, os.environ where it is None (the
    default), without PARENT_MAKE_VARIABLES, as a new dict."""
    source = os.environ if environment is None else environment
    return {name: value for name, value in source.items() if name not in PARENT_MAKE_VARIABLES}


def toolchain_bin(root):
    """The folder of the toolchain's programs, as the Makefile at ROOT, the
    tree's root, prints it with TOOLCHAIN_TARGET. Raises
    subprocess.CalledProcessError where make cannot name it."""
    return subprocess.run(["make", "-s", TOOLCHAIN_TARGET], cwd=root, env=without_parent_make(),
                          check=True, capture_output=True, text=True).stdout.strip()


def with_toolchain(root):
    """without_parent_make() of os.environ with toolchain_bin(ROOT) first on
    the PATH, for a make of the kernel's makefile, which calls the toolchain's
    compiler while it is read."""
    environment = without_parent_make()
    environment["PATH"] = toolchain_bin(root) + os.pathsep + environment.get("PATH", "")
    return environment
