#
# Previously's modules (P001's structure), for the kernel's Makefile and the
# host tests alike: every module.mk under the module roots. The dependency
# gate (scripts/gates/depends.py) reads PRVSLY_MODULE_ROOTS from here, so
# the build and the gate find the same modules.
#

PRVSLY_MODULE_ROOTS := core host boards emulator interface patches tests
MODULES :=
include $(sort $(shell find $(wildcard $(PRVSLY_MODULE_ROOTS)) -name module.mk))
