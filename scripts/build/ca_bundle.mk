#
# The root certificates the kernel's HTTPS client trusts, compiled into the
# kernel: third_party/ca-certificates/cacert.pem, written as one C++ source
# by scripts/build/ca_bundle.py into build/generated/ and built with the
# kernel's other sources (boards/raspberry-pi/https/ca_bundle.hpp).
#
# The source is written only when it would change.
#

PRVSLY_CA_BUNDLE_SOURCE := $(PRVSLY_GENERATED)/prvsly_ca_bundle.cpp
# What the source is made from besides its own script: the bundle, and the
# helpers that write the literal and the file.
PRVSLY_CA_BUNDLE_INPUTS := third_party/ca-certificates/cacert.pem scripts/build/admin_files.py scripts/build/kit_tokens.py

$(PRVSLY_CA_BUNDLE_SOURCE): scripts/build/ca_bundle.py $(PRVSLY_CA_BUNDLE_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@
