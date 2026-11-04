#
# The Arm GNU Toolchain the kernels are built with: aarch64-none-elf, the
# prefix Circle's Rules.mk takes for 64-bit builds (PREFIX64). It comes
# from Arm's release for this computer into the cache the first time, and
# its archive is checked against the digest Arm publishes beside it
# (<archive>.sha256asc), pinned here. Arm builds 15.2.rel1 for macOS on
# Apple silicon and for Linux on x86_64 and aarch64, not for macOS on
# Intel.
#
# After including this, PRVSLY_TOOLCHAIN_GCC is the compiler, which a rule
# that needs the toolchain takes as a prerequisite, and PRVSLY_TOOLCHAIN_BIN
# its folder for the PATH. PRVSLY_TOOLCHAIN_DIR may name a toolchain of
# the same release unpacked elsewhere.
#

PRVSLY_TOOLCHAIN_RELEASE := 15.2.rel1
PRVSLY_TOOLCHAIN_TARGET := aarch64-none-elf
PRVSLY_CACHE ?= $(if $(XDG_CACHE_HOME),$(XDG_CACHE_HOME),$(HOME)/.cache)/previously

prvsly_host := $(shell uname -s)-$(shell uname -m)
ifeq ($(prvsly_host),Darwin-arm64)
PRVSLY_TOOLCHAIN_HOST := darwin-arm64
PRVSLY_TOOLCHAIN_SHA256 := 37084c99bc05fda43a6c48900c638ae4fd6d93e2287ceb3e9bcda55437f1aadd
else ifeq ($(prvsly_host),Linux-x86_64)
PRVSLY_TOOLCHAIN_HOST := x86_64
PRVSLY_TOOLCHAIN_SHA256 := 66f7ce7c1bf662f589a4caf440812375f3cd8000a033ccf0971127a0726d6921
else ifneq ($(filter Linux-aarch64 Linux-arm64,$(prvsly_host)),)
PRVSLY_TOOLCHAIN_HOST := aarch64
PRVSLY_TOOLCHAIN_SHA256 := 46195685b6aec1077e3f1b7706b43a6aa1fef4d8d3bff3a411b7dad1c5b1196b
else
$(error Arm builds no GNU Toolchain $(PRVSLY_TOOLCHAIN_RELEASE) for $(prvsly_host); macOS on Apple silicon, or Linux on x86_64 or aarch64, builds Previously)
endif

prvsly_toolchain_name := arm-gnu-toolchain-$(PRVSLY_TOOLCHAIN_RELEASE)-$(PRVSLY_TOOLCHAIN_HOST)-$(PRVSLY_TOOLCHAIN_TARGET)
prvsly_toolchain_archive := $(PRVSLY_CACHE)/toolchains/$(prvsly_toolchain_name).tar.xz
prvsly_toolchain_url := https://gitlab.arm.com/api/v4/projects/tooling%2Fgnu-toolchains-for-arm/packages/generic/gnu-toolchain/$(PRVSLY_TOOLCHAIN_RELEASE)/$(prvsly_toolchain_name).tar.xz
PRVSLY_TOOLCHAIN_DIR ?= $(PRVSLY_CACHE)/toolchains/$(prvsly_toolchain_name)
PRVSLY_TOOLCHAIN_BIN := $(PRVSLY_TOOLCHAIN_DIR)/bin
PRVSLY_TOOLCHAIN_GCC := $(PRVSLY_TOOLCHAIN_BIN)/$(PRVSLY_TOOLCHAIN_TARGET)-gcc

# The archive, kept only once its digest is Arm's.
$(prvsly_toolchain_archive):
	@mkdir -p $(dir $@)
	@echo "  FETCH $(notdir $@)"
	@curl --fail --silent --show-error --location --retry 3 --output $@.part '$(prvsly_toolchain_url)'
	@echo "$(PRVSLY_TOOLCHAIN_SHA256)  $@.part" | shasum -a 256 -c --status || \
		{ echo "$(notdir $@): not Arm's digest $(PRVSLY_TOOLCHAIN_SHA256)" >&2; rm -f $@.part; exit 1; }
	@mv $@.part $@

# Unpacked beside it, from an archive checked again, since the cache may
# hold one that the rule above didn't fetch.
$(PRVSLY_TOOLCHAIN_GCC): | $(prvsly_toolchain_archive)
	@echo "$(PRVSLY_TOOLCHAIN_SHA256)  $(prvsly_toolchain_archive)" | shasum -a 256 -c --status || \
		{ echo "$(notdir $(prvsly_toolchain_archive)): not Arm's digest; delete it to fetch it again" >&2; exit 1; }
	@echo "  UNPACK $(prvsly_toolchain_name)"
	@rm -rf $(PRVSLY_TOOLCHAIN_DIR).part && mkdir -p $(PRVSLY_TOOLCHAIN_DIR).part
	@tar -xJf $(prvsly_toolchain_archive) -C $(PRVSLY_TOOLCHAIN_DIR).part
	@rm -rf $(PRVSLY_TOOLCHAIN_DIR) && mv $(PRVSLY_TOOLCHAIN_DIR).part/$(prvsly_toolchain_name) $(PRVSLY_TOOLCHAIN_DIR)
	@rmdir $(PRVSLY_TOOLCHAIN_DIR).part
	@touch $@
