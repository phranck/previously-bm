#
# Previously's bare-metal kernels for the Raspberry Pi 4 and 5, their
# tests, checks and documentation.
#
#   make              both kernels: build/pi4/previously-pi4.img and
#                     build/pi5/previously-pi5.img
#   make pi4, pi5     one of them
#   make desktop      the desktop simulator: build/desktop/previously-sim
#   make test         the host tests (scripts/build/host_tests.mk), the
#                     kit's and the page's tests, and the desktop simulator's
#   make check        the gates on both Pis and the desktop: the modules'
#                     dependencies, the interface's lint and types,
#                     clang-tidy and Doxygen; and the host tests' coverage
#   make kit, web     the generated interface files (scripts/build/admin_kit.mk)
#   make docs         the modules' interfaces as HTML in build/docs
#   make card         the card's boot partition in build/card, with both
#                     kernels built for release, once the tests pass
#   make clean        the kernels and their objects
#   make distclean    all of build/, the boards' libraries included
#
# PRVSLY_TEST_API=1 on the command line builds test kernels, whose admin
# lets tests/pi/testloop.py see the screen and type (interface/admin-test).
#
# The first build of a board makes its libraries (scripts/build/libraries.mk)
# and fetches the toolchain (scripts/build/toolchain.mk); later ones build
# only what changed.
#

include scripts/build/toolchain.mk
include scripts/build/libraries.mk
include scripts/build/kit.mk
include scripts/build/admin_kit.mk

# Every recipe and sub-make runs with the toolchain first on the PATH,
# which Circle's Rules.mk asks for its libraries while it is read.
export PATH := $(PRVSLY_TOOLCHAIN_BIN):$(PATH)

.DEFAULT_GOAL := all
.PHONY: all $(PRVSLY_BOARDS) desktop test check docs card clean distclean print-toolchain-bin print-toolchain-nm

all: $(PRVSLY_BOARDS)

# $(call prvsly_board_rules,BOARD) builds a board's kernel.
define prvsly_board_rules
$(1): $(call prvsly_libraries,$(1)) $(PRVSLY_TOOLCHAIN_GCC)
	@$$(MAKE) --no-print-directory -f scripts/build/kernel.mk BOARD=$(1)
endef
$(foreach board,$(PRVSLY_BOARDS),$(eval $(call prvsly_board_rules,$(board))))

# The desktop simulator, for the computer the build runs on.
desktop:
	@$(MAKE) --no-print-directory -f scripts/build/desktop.mk

# The host tests, then the desktop simulator's (tests/desktop/run.py), which
# need the NeXT's ROMs in the folder PRVSLY_ROMS names.
test:
	@$(MAKE) --no-print-directory -f scripts/build/host_tests.mk test
	@$(MAKE) --no-print-directory kit-test
	@if [ -n "$$PRVSLY_ROMS" ]; then tests/desktop/run.py; else \
		echo "PRVSLY_ROMS is not set: the desktop simulator's tests are left out."; fi

# The gates read the test builds' code, the endpoints included, as tidy.sh
# and docs.sh run each source with the flags of a build, and the kit's
# headers have to be there for the sources that include them.
check: $(foreach board,$(PRVSLY_BOARDS),$(call prvsly_libraries,$(board))) $(PRVSLY_TOOLCHAIN_GCC) $(PRVSLY_KIT_HEADERS)
	@python3 scripts/gates/depends.py
	@python3 scripts/build/kernel_dependencies_test.py
	@$(MAKE) --no-print-directory kit-lint
	@for board in $(PRVSLY_BOARDS) desktop; do \
		scripts/gates/tidy.sh $$board || exit 1; \
		scripts/gates/docs.sh $$board || exit 1; \
	done
	@python3 scripts/gates/coverage.py

docs:
	@python3 scripts/build/docs.py

# The card. Its kernels are release builds: a test build's endpoints let
# anyone on the network operate NeXTSTEP.
PRVSLY_CARD := build/card
# What the user's folders hold, so they stay in zip files as well.
prvsly_disks_readme := Disk images: NeXTSTEP on a SCSI hard disk image, CD-ROM, optical and floppy disk images (insert them from the menu, F12, Disks)

card: test
	$(if $(filter 1,$(PRVSLY_TEST_API)),$(error A card never has a test build; run make card without PRVSLY_TEST_API=1))
	@$(MAKE) --no-print-directory $(PRVSLY_BOARDS) PRVSLY_TEST_API=0
	@echo "  CARD  $(PRVSLY_CARD)"
	@rm -rf $(PRVSLY_CARD) && mkdir -p $(PRVSLY_CARD)/disks $(PRVSLY_CARD)/roms
	@python3 scripts/build/fetch_firmware.py $(PRVSLY_CARD)
	@mkdir -p $(PRVSLY_CARD)/kernel && cp $(PRVSLY_CARD)/*.dtb $(PRVSLY_CARD)/kernel/
	@cp sdcard/config.txt sdcard/cmdline.txt sdcard/wpa_supplicant.conf.example $(PRVSLY_CARD)/
	@cp LICENSE $(PRVSLY_CARD)/LICENSE.txt
	@cp -R sdcard/licenses $(PRVSLY_CARD)/
	@cp docs/SDCARD_README.txt $(PRVSLY_CARD)/README.txt
	@printf '%s\r\n' '$(prvsly_disks_readme)' > $(PRVSLY_CARD)/disks/README.txt
	@cp docs/ROMS.txt $(PRVSLY_CARD)/roms/ROMS.txt
	@cp sdcard/roms/ND_step1_v43.BIN $(PRVSLY_CARD)/roms/
	@cp $(foreach board,$(PRVSLY_BOARDS),build/$(board)/previously-$(board).img) $(PRVSLY_CARD)/
	@cp $(call prvsly_stdlib,pi4)/libs/circle/boot/armstub8-rpi4.bin $(PRVSLY_CARD)/
	@python3 scripts/build/check_card.py $(PRVSLY_CARD)

# For the gates, which run outside make: where the toolchain is.
print-toolchain-bin:
	@echo $(PRVSLY_TOOLCHAIN_BIN)

# For tests/pi/profiler_symbols.py, which reads a kernel's symbols with it:
# the toolchain's nm.
print-toolchain-nm:
	@echo $(PRVSLY_TOOLCHAIN_BIN)/$(PRVSLY_TOOLCHAIN_TARGET)-nm

clean:
	@rm -rf $(foreach board,$(PRVSLY_BOARDS),build/$(board)/obj build/$(board)/previous build/$(board)/previous-patched \
		build/$(board)/previous-patched.patches build/$(board)/zlib build/$(board)/gen \
		build/$(board)/libprevious.a build/$(board)/previous_sources.mk build/$(board)/previous_flags \
		build/$(board)/previously-$(board).*)

distclean:
	@rm -rf build
