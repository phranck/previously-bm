#!/usr/bin/env python3
"""What a kernel's file says about the build it is.

    import kernel_build
    kernel_build.is_test_build(content)

A test build (make pi4|pi5 PRVSLY_TEST_API=1) holds the routes only a test
build of the admin has, which let anyone on the network operate NeXTSTEP,
and a release holds none of them. check_card.py refuses a test build on a
card, and tests/pi/checks.py refuses to check a kernel that is not one.

Only Python's standard library is needed (docs/adr/0008).
"""

# What only a test build's kernel holds: the path of its screenshot route
# (kPathScreen in interface/admin-test/test_routes.cpp), a module that only
# a test build compiles (interface/admin-test/module.mk).
TEST_ENDPOINT = b"/api/test/screen"


def is_test_build(content):
    """Whether CONTENT, the bytes of a kernel's file, is a test build: True
    where it holds TEST_ENDPOINT, False for a release."""
    return TEST_ENDPOINT in content
