#
# Openwall's yescrypt (third_party/yescrypt/), which the admin checks the
# password line of Raspberry Pi Imager with (interface/admin-crypto/yescrypt.hpp).
# Read by scripts/build/previous_library.mk, which builds it into Previous's
# library for a kernel and for the desktop simulator, and by
# scripts/build/host_tests.mk, which builds it for the tests that link it. A
# build applies the patches of patches/yescrypt/, in the order of their names,
# to a copy of the files they change in YESCRYPT_PATCHED_DIR
# (scripts/build/patched_copy.mk). The including makefile sets that folder
# inside its own build folder before it reads this, so builds that run at once
# never write the same copy. third_party/yescrypt stays as Openwall has it.
#
#   YESCRYPT          the folder of its files
#   YESCRYPT_SRCS     its C sources, relative to YESCRYPT; yescrypt-opt.c
#                     includes yescrypt-platform.c itself
#   YESCRYPT_PATCHED  the sources the patches change, relative to YESCRYPT. A
#                     patch that changes another file does not apply to the
#                     copy, which stops the build.
#   YESCRYPT_CFLAGS   what each build compiles them with besides its own
#                     flags: no warnings, since the files are kept as
#                     Openwall has them and the bar holds our code only; the
#                     folder of the files a copy includes from beside its
#                     original; and the tree's root, which the hook the
#                     patches call is included from
#                     (interface/admin-crypto/yescrypt_steps.h)
#   YESCRYPT_INCLUDE  what a C++ source of ours that includes its header is
#                     given, as a system's include folder, so the bar holds
#                     our code and not yescrypt's
#   YESCRYPT_INPUTS   what each of its objects is built again for: the copy,
#                     its files and the hook's header
#   prvsly_yescrypt_source  $(call prvsly_yescrypt_source,FILE): where a build
#                     compiles FILE of YESCRYPT_SRCS from, which is the copy
#                     for a patched file and YESCRYPT for any other
#

include scripts/build/patched_copy.mk

YESCRYPT := third_party/yescrypt
YESCRYPT_SRCS := yescrypt-opt.c yescrypt-common.c sha256.c insecure_memzero.c
YESCRYPT_PATCHED := yescrypt-opt.c
YESCRYPT_PATCHES := $(sort $(wildcard patches/yescrypt/*.diff))
YESCRYPT_PATCHED_STAMP := $(YESCRYPT_PATCHED_DIR)/.patched
YESCRYPT_CFLAGS := -w -iquote $(YESCRYPT) -iquote .
YESCRYPT_INCLUDE := -isystem $(YESCRYPT)
YESCRYPT_INPUTS := $(YESCRYPT_PATCHED_STAMP) $(wildcard $(YESCRYPT)/*.c $(YESCRYPT)/*.h) interface/admin-crypto/yescrypt_steps.h
prvsly_yescrypt_source = $(if $(filter $(1),$(YESCRYPT_PATCHED)),$(YESCRYPT_PATCHED_DIR)/$(1),$(YESCRYPT)/$(1))

$(YESCRYPT_PATCHED_STAMP): $(call prvsly_copy_inputs,$(YESCRYPT_PATCHED_DIR),$(YESCRYPT),$(YESCRYPT_PATCHED),$(YESCRYPT_PATCHES))
	@$(call prvsly_copy_and_patch,$(YESCRYPT_PATCHED_DIR),$(YESCRYPT),$(YESCRYPT_PATCHED),$(YESCRYPT_PATCHES))
	@touch $@
