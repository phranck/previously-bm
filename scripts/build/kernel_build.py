#!/usr/bin/env python3
"""What a kernel's file says about the build it is.

    import kernel_build
    kernel_build.is_test_build(content)
    kernel_build.dirty_banner(content)

A test build (make pi4|pi5 PRVSLY_TEST_API=1) holds the routes only a test
build of the admin has, which let anyone on the network operate NeXTSTEP,
and a release holds none of them. check_card.py refuses a test build on a
card, and tests/pi/checks.py refuses to check a kernel that is not one.

Every kernel carries a banner that names the commit it was built from, with
version.DIRTY_SUFFIX where the tree had uncommitted changes. check_card.py
refuses such a kernel for a release, and tests/pi/testloop.py refuses to
deploy one.

Only Python's standard library is needed (docs/adr/0008).
"""

import re

import version

# What only a test build's kernel holds: the path of its screenshot route
# (kPathScreen in interface/admin-test/test_routes.cpp), a module that only
# a test build compiles (interface/admin-test/module.mk).
TEST_ENDPOINT = b"/api/test/screen"

# The banner every kernel carries and logs as its first line, "Previously
# VERSION (COMMIT, Previous rN)" (boards/raspberry-pi/kernel/pi_kernel.cpp);
# the group is the commit.
BANNER = re.compile(rb"Previously [^ ()]+ \(([^,()]+), Previous [^()]*\)")
# What may follow a commit's version.DIRTY_SUFFIX in a banner: a run once
# added "+" and the time after it.
TIME_SEPARATOR = "+"
# How a banner's bytes are read as text: ASCII, with any other byte replaced.
BANNER_ENCODING = "ascii"
BANNER_ERRORS = "replace"


def is_test_build(content):
    """Whether CONTENT, the bytes of a kernel's file, is a test build: True
    where it holds TEST_ENDPOINT, False for a release."""
    return TEST_ENDPOINT in content


def is_dirty(commit):
    """Whether COMMIT, as version.commit() gives it or a banner names it,
    names a build of uncommitted changes: True where it ends in
    version.DIRTY_SUFFIX, before any TIME_SEPARATOR, and False otherwise."""
    return commit.partition(TIME_SEPARATOR)[0].endswith(version.DIRTY_SUFFIX)


def banner_text(raw):
    """RAW, bytes of a banner, as text (BANNER_ENCODING, BANNER_ERRORS)."""
    return raw.decode(BANNER_ENCODING, BANNER_ERRORS)


def banner_commit(content):
    """The commit the banner in CONTENT, the bytes of a kernel's file, names,
    as text and as /api/status reports it once the kernel runs; None where
    CONTENT holds no banner (BANNER)."""
    found = BANNER.search(content)
    return banner_text(found.group(1)) if found else None


def dirty_banner(content):
    """The banner in CONTENT, the bytes of a kernel's file, as text where it
    names a build of uncommitted changes (is_dirty()); None where it names a
    committed build or CONTENT holds no banner (BANNER)."""
    found = BANNER.search(content)
    if found and is_dirty(banner_text(found.group(1))):
        return banner_text(found.group(0))
    return None
