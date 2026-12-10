#
# The admin's interface, compiled into the kernel: the files of previously-admin/web,
# written as one C++ source by scripts/build/admin_files.py into
# build/generated/ and built with the kernel's other sources.
#
# The source is written only when it would change.
#

PRVSLY_ADMIN_FILES_SOURCE := $(PRVSLY_GENERATED)/prvsly_admin_files.cpp
# What the source is made from besides its own script: the files of the
# interface, and the kit's faces, whose arrays the source points at.
PRVSLY_ADMIN_FILES_INPUTS := scripts/build/interface_kit.py $(shell find previously-admin/web -type f) \
                             scripts/build/kit_faces.py scripts/build/kit_tokens.py

$(PRVSLY_ADMIN_FILES_SOURCE): scripts/build/admin_files.py $(PRVSLY_ADMIN_FILES_INPUTS)
	@echo "  GEN   $@"
	@python3 $< $@
