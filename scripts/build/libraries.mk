#
# circle-stdlib, Circle and newlib, for each board in a folder of its own.
#
# circle-stdlib's configure writes the board into the tree it sits in, and
# Circle and newlib build into theirs, so one tree serves one board at a
# time. Each board therefore gets its own copy, build/<board>/circle-stdlib,
# made from the committed sources of third_party/circle-stdlib and the
# submodules the build needs, so the working tree is never patched. The
# copy gets patches/circle-newlib/, is configured for
# the board with Circle's options (scripts/build/circle_options.mk), and
# built with the addons the kernel links and with mbed TLS, configured as
# circle-stdlib configures it and as
# boards/raspberry-pi/https/include/prvsly_mbedtls_config.h changes it.
#
# A stamp file marks each step done: .copied, .configured and .built in
# the copy. A new revision of a submodule, a patch added, changed or taken
# away, or another of Circle's options makes the copy anew, and so builds
# the board's libraries again.
#
# After including this, $(call prvsly_libraries,BOARD) is the stamp a
# board's kernel waits for, and $(call prvsly_stdlib,BOARD) the copy. The
# includer puts the toolchain (scripts/build/toolchain.mk) on the PATH.
#

PRVSLY_BOARDS := pi4 pi5
prvsly_stdlib_sources := third_party/circle-stdlib
# The submodules circle-stdlib's configure and build read, which are the ones
# of circle-stdlib's that make submodules (Makefile) clones.
prvsly_stdlib_submodules := libs/circle libs/circle-newlib libs/circle/addon/wlan/hostap libs/mbedtls
prvsly_circle_newlib_patches := $(sort $(wildcard patches/circle-newlib/*.diff))
# The addons the kernel links besides those circle-stdlib builds: the
# card's file system and Wi-Fi.
prvsly_addons := fatfs wlan
prvsly_wpa_supplicant := wlan/hostap/wpa_supplicant
# configure's own size for the kernel image, in megabytes: the emulator
# and its tables need more than Circle's default.
prvsly_kernel_max_mb := 48
# mbed TLS's configuration, which circle-stdlib's Makefile hands to the
# library's build as its MBED_DEFINE.
include scripts/build/mbedtls.mk
# The folders the library's build reads headers from, as circle-stdlib's
# Makefile names them from libs/mbedtls/library, and Previously's after them.
prvsly_mbedtls_include := -I../../../include -I../../circle/include -I$(CURDIR)/$(dir $(PRVSLY_MBEDTLS_USER_CONFIG))

include scripts/build/circle_options.mk

prvsly_stdlib = build/$(1)/circle-stdlib
prvsly_libraries = $(call prvsly_stdlib,$(1))/.built
prvsly_raspi = $(patsubst pi%,%,$(1))

# What a copy is made and configured from: the revisions, the patches and
# Circle's options. build/<board>/stdlib-inputs is rewritten only when one
# of them changes, so the copy depends on its time; a patch changed is
# newer than the copy as well. A clone has none of the submodules before
# make submodules (Makefile), so make reads their revisions without a word.
prvsly_stdlib_inputs := $(shell git -C $(prvsly_stdlib_sources) rev-parse HEAD 2>/dev/null) \
	$(foreach submodule,$(prvsly_stdlib_submodules),$(shell git -C $(prvsly_stdlib_sources)/$(submodule) rev-parse HEAD 2>/dev/null)) \
	$(prvsly_circle_newlib_patches) $(PRVSLY_CIRCLE_OPTIONS)

# circle-stdlib's configure needs bash 4 and GNU getopt; on macOS they come
# from Homebrew (brew install bash gnu-getopt), ahead of the system's.
ifeq ($(shell uname -s),Darwin)
prvsly_brew := $(shell brew --prefix 2>/dev/null)
prvsly_configure_path := $(prvsly_brew)/opt/gnu-getopt/bin:$(prvsly_brew)/bin:
endif

# newlib's build makes its manuals with makeinfo, which nothing here reads;
# where texinfo isn't installed, a stand-in writes empty ones.
prvsly_makeinfo_stub := build/tools/makeinfo
prvsly_makeinfo_path := $(if $(shell command -v makeinfo 2>/dev/null),,$(CURDIR)/$(dir $(prvsly_makeinfo_stub)):)

$(prvsly_makeinfo_stub):
	@mkdir -p $(dir $@)
	@printf '%s\n' '#!/bin/sh' '# A stand-in for makeinfo (scripts/build/libraries.mk): writes an empty manual.' \
		'while [ $$# -gt 0 ]; do case "$$1" in -o) shift; : > "$$1" ;; --version) echo "makeinfo (GNU texinfo) 7.0"; exit 0 ;; esac; shift; done' > $@
	@chmod +x $@

# $(call prvsly_libraries_rules,BOARD) defines a board's steps.
define prvsly_libraries_rules
build/$(1)/stdlib-inputs: FORCE
	@mkdir -p $$(dir $$@)
	@echo '$(prvsly_stdlib_inputs)' > $$@.new
	@cmp -s $$@.new $$@ && rm -f $$@.new || mv $$@.new $$@

$(call prvsly_stdlib,$(1))/.copied: build/$(1)/stdlib-inputs $(prvsly_circle_newlib_patches) $(PRVSLY_MBEDTLS_USER_CONFIG) $(PRVSLY_MBEDTLS_FILES)
	@echo "  COPY  circle-stdlib for the $(1)"
	@rm -rf $(call prvsly_stdlib,$(1)) && mkdir -p $(call prvsly_stdlib,$(1))
	@git -C $(prvsly_stdlib_sources) archive HEAD | tar -x -C $(call prvsly_stdlib,$(1))
	@for submodule in $(prvsly_stdlib_submodules); do \
		mkdir -p $(call prvsly_stdlib,$(1))/$$$$submodule && \
		git -C $(prvsly_stdlib_sources)/$$$$submodule archive HEAD | tar -x -C $(call prvsly_stdlib,$(1))/$$$$submodule || exit 1; \
	done
	@for patch in $(prvsly_circle_newlib_patches); do \
		echo "  PATCH $$$$patch"; patch -s -p1 -d $(call prvsly_stdlib,$(1))/libs/circle-newlib < $$$$patch || exit 1; \
	done
	@touch $$@

$(call prvsly_stdlib,$(1))/.configured: $(call prvsly_stdlib,$(1))/.copied $(PRVSLY_TOOLCHAIN_GCC)
	@echo "  CONFIGURE circle-stdlib for the $(1)"
	@cd $(call prvsly_stdlib,$(1)) && PATH="$(prvsly_configure_path)$$$$PATH" \
		bash ./configure --raspberrypi=$(call prvsly_raspi,$(1)) --kernel-max-size $(prvsly_kernel_max_mb) \
		$(addprefix -o ,$(PRVSLY_CIRCLE_OPTIONS)) -p $(PRVSLY_TOOLCHAIN_TARGET)- > configure.log 2>&1 || { tail -20 configure.log; exit 1; }
	@touch $$@

$(call prvsly_stdlib,$(1))/.built: $(call prvsly_stdlib,$(1))/.configured | $(prvsly_makeinfo_stub)
	@echo "  BUILD circle-stdlib for the $(1)"
	@PATH="$(prvsly_makeinfo_path)$$$$PATH" $$(MAKE) $$(PRVSLY_SUBMAKE_JOBS) -C $(call prvsly_stdlib,$(1)) > $(call prvsly_stdlib,$(1))/build.log 2>&1 || \
		{ tail -30 $(call prvsly_stdlib,$(1))/build.log; exit 1; }
	@for addon in $(prvsly_addons); do \
		$$(MAKE) $$(PRVSLY_SUBMAKE_JOBS) -C $(call prvsly_stdlib,$(1))/libs/circle/addon/$$$$addon >> $(call prvsly_stdlib,$(1))/build.log 2>&1 || \
			{ tail -30 $(call prvsly_stdlib,$(1))/build.log; exit 1; }; \
	done
	@$$(MAKE) $$(PRVSLY_SUBMAKE_JOBS) -C $(call prvsly_stdlib,$(1))/libs/circle/addon/$(prvsly_wpa_supplicant) \
		-f Makefile.circle >> $(call prvsly_stdlib,$(1))/build.log 2>&1 || { tail -30 $(call prvsly_stdlib,$(1))/build.log; exit 1; }
	@$$(MAKE) -C $(call prvsly_stdlib,$(1)) mbedtls AR=$(PRVSLY_TOOLCHAIN_TARGET)-ar MBEDTLS_INCLUDE="$(prvsly_mbedtls_include)" \
		MBED_DEFINE="$(PRVSLY_MBEDTLS_FLAGS)" >> $(call prvsly_stdlib,$(1))/build.log 2>&1 || \
		{ tail -30 $(call prvsly_stdlib,$(1))/build.log; exit 1; }
	$(if $(filter pi4,$(1)),@$$(MAKE) -C $(call prvsly_stdlib,$(1))/libs/circle/boot armstub64 \
		>> $(call prvsly_stdlib,$(1))/build.log 2>&1 || { tail -30 $(call prvsly_stdlib,$(1))/build.log; exit 1; })
	@touch $$@
endef

$(foreach board,$(PRVSLY_BOARDS),$(eval $(call prvsly_libraries_rules,$(board))))

.PHONY: FORCE
FORCE:
