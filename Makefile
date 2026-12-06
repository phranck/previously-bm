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
#                     dependencies, the Python's lint, the interface's lint
#                     and types, clang-tidy and Doxygen; and the host tests'
#                     coverage; make check-static, check-pi4, check-pi5,
#                     check-desktop and check-coverage run one part of it
#   make submodules   the submodules the build uses, cloned at their pins, and
#                     no others
#   make kit, web     the generated interface files (scripts/build/admin_kit.mk)
#   make docs         the modules' interfaces as HTML in build/docs
#   make card         the card's boot partition in build/card, with both
#                     kernels built for release, once the tests pass, and
#                     checked as make card-check checks it; make card-files
#                     makes it without make test first
#   make card-check   checks build/card as a release: complete, its kernels
#                     built from this tree's last commit and no test builds,
#                     and every file a release is built from committed
#                     (scripts/build/check_card.py --release)
#   make clean        the kernels and their objects
#   make distclean    all of build/, the boards' libraries included
#
# PRVSLY_TEST_API=1 on the command line builds test kernels, whose admin
# lets tests/pi/testloop.py see the screen and type (interface/admin-test).
#
# Each build and test run takes one job per core; PRVSLY_JOBS=N on the
# command line takes N (scripts/build/jobs.mk).
#
# The first build of a board makes its libraries (scripts/build/libraries.mk)
# and fetches the toolchain (scripts/build/toolchain.mk); later ones build
# only what changed.
#

include scripts/build/toolchain.mk
include scripts/build/libraries.mk
include scripts/build/kit.mk
include scripts/build/admin_kit.mk
include scripts/build/jobs.mk

# Every recipe and sub-make runs with the toolchain first on the PATH,
# which Circle's Rules.mk asks for its libraries while it is read.
export PATH := $(PRVSLY_TOOLCHAIN_BIN):$(PATH)

.DEFAULT_GOAL := all
.PHONY: all $(PRVSLY_BOARDS) desktop test check docs submodules card card-files card-check clean distclean print-toolchain-bin \
        print-toolchain-nm print-card-sources print-stdlib-submodules

all: $(PRVSLY_BOARDS)

# $(call prvsly_board_rules,BOARD) builds a board's kernel.
define prvsly_board_rules
$(1): $(call prvsly_libraries,$(1)) $(PRVSLY_TOOLCHAIN_GCC)
	@$$(MAKE) --no-print-directory $$(PRVSLY_SUBMAKE_JOBS) -f scripts/build/kernel.mk BOARD=$(1)
endef
$(foreach board,$(PRVSLY_BOARDS),$(eval $(call prvsly_board_rules,$(board))))

# The desktop simulator, for the computer the build runs on.
desktop:
	@$(MAKE) --no-print-directory $(PRVSLY_SUBMAKE_JOBS) -f scripts/build/desktop.mk

# The host tests, then the desktop simulator's (tests/desktop/run.py), which
# need the NeXT's ROMs in the folder PRVSLY_ROMS names.
test:
	@$(MAKE) --no-print-directory $(PRVSLY_SUBMAKE_JOBS) -f scripts/build/host_tests.mk test
	@$(MAKE) --no-print-directory kit-test
	@if [ -n "$$PRVSLY_ROMS" ]; then tests/desktop/run.py; else \
		echo "PRVSLY_ROMS is not set: the desktop simulator's tests are left out."; fi

# make check is its parts, one after the other; CI runs each part in a job
# of its own (.github/workflows/ci.yml). check-static: the modules'
# dependencies, the build's tests, the Python's lint and the interface's.
# check-pi4, check-pi5 and check-desktop: clang-tidy and Doxygen for one
# board. check-coverage: the host tests' coverage.
PRVSLY_CHECK_BOARDS := $(PRVSLY_BOARDS) desktop
PRVSLY_CHECKS := check-static $(addprefix check-,$(PRVSLY_CHECK_BOARDS)) check-coverage
.PHONY: $(PRVSLY_CHECKS)
check: $(PRVSLY_CHECKS)

check-static:
	@python3 scripts/gates/depends.py
	@python3 scripts/build/submodules_test.py
	@scripts/gates/lint.sh
	@$(MAKE) --no-print-directory kit-lint

# The gates read the test builds' code, the endpoints included, as tidy.sh
# and docs.sh run each source with the flags of a build, so a Pi's libraries
# have to be built, and the kit's headers have to be there for the sources
# that include them. The kernel makefile's own test builds with the Pi 4's
# libraries.
define prvsly_check_rules
check-$(1): $(call prvsly_libraries,$(1)) $(PRVSLY_TOOLCHAIN_GCC) $(PRVSLY_KIT_HEADERS)
	$(if $(filter pi4,$(1)),@python3 scripts/build/kernel_dependencies_test.py)
	@$$(MAKE) --no-print-directory -f scripts/build/kernel.mk BOARD=$(1) PRVSLY_TEST_API=1 mame-i860-patched
	@scripts/gates/tidy.sh $(1)
	@scripts/gates/docs.sh $(1)
endef
$(foreach board,$(PRVSLY_BOARDS),$(eval $(call prvsly_check_rules,$(board))))

check-desktop: $(PRVSLY_KIT_HEADERS)
	@$(MAKE) --no-print-directory -f scripts/build/desktop.mk mame-i860-patched
	@scripts/gates/tidy.sh desktop
	@scripts/gates/docs.sh desktop

check-coverage:
	@python3 scripts/gates/coverage.py

docs:
	@python3 scripts/build/docs.py

# The submodules the build uses, each at the revision its parent pins:
# every one of this repository's, and of circle-stdlib's only those
# prvsly_stdlib_submodules (scripts/build/libraries.mk) names. The others
# of circle-stdlib's, which nothing here builds or reads, stay uncloned.
# After a clone, and again whenever a submodule's pin changes.
submodules:
	@git submodule update --init
	@python3 scripts/build/submodules.py $(prvsly_stdlib_sources) $(prvsly_stdlib_submodules)

# For scripts/build/submodules_test.py: the submodules of circle-stdlib the
# build uses.
print-stdlib-submodules:
	@echo $(prvsly_stdlib_submodules)

# The card. Its kernels are release builds: a test build's endpoints let
# anyone on the network operate NeXTSTEP.
PRVSLY_CARD := build/card
# What the user's folders hold, so they stay in zip files as well.
prvsly_disks_readme := Disk images: NeXTSTEP on a SCSI hard disk image, CD-ROM, optical and floppy disk images (insert them from the menu, F12, Disks)
# The tree's files the card holds, each as SOURCE=PLACE, where PLACE is its
# path on the card. print-card-sources prints the sources, which
# scripts/build/release_inputs.py counts among a release's inputs.
PRVSLY_CARD_FILES := card/config.txt=config.txt card/cmdline.txt=cmdline.txt \
	card/wpa_supplicant.conf.example=wpa_supplicant.conf.example LICENSE=LICENSE.txt \
	card/README.txt=README.txt docs/guide.md=guide.md card/roms.txt=roms/README.txt card/roms/ND_step1_v43.BIN=roms/ND_step1_v43.BIN \
	$(foreach notice,$(wildcard card/licenses/*),$(notice)=licenses/$(notdir $(notice)))
# $(call prvsly_card_source,FILE) and $(call prvsly_card_place,FILE): the
# source and the place of FILE, an entry of PRVSLY_CARD_FILES.
prvsly_card_source = $(firstword $(subst =, ,$(1)))
prvsly_card_place = $(lastword $(subst =, ,$(1)))

card: test
	@$(MAKE) --no-print-directory card-files

# The card without make test first, for CI, which runs make test in a job
# of its own.
card-files:
	$(if $(filter 1,$(PRVSLY_TEST_API)),$(error A card never has a test build; run make card without PRVSLY_TEST_API=1))
	@$(MAKE) --no-print-directory $(PRVSLY_SUBMAKE_JOBS) $(PRVSLY_BOARDS) PRVSLY_TEST_API=0
	@echo "  CARD  $(PRVSLY_CARD)"
	@rm -rf $(PRVSLY_CARD) && mkdir -p $(PRVSLY_CARD)/disks $(PRVSLY_CARD)/roms $(PRVSLY_CARD)/licenses
	@python3 scripts/build/fetch_firmware.py $(PRVSLY_CARD)
	@mkdir -p $(PRVSLY_CARD)/kernel && cp $(PRVSLY_CARD)/*.dtb $(PRVSLY_CARD)/kernel/
	@$(foreach file,$(PRVSLY_CARD_FILES),cp $(call prvsly_card_source,$(file)) $(PRVSLY_CARD)/$(call prvsly_card_place,$(file)) &&) true
	@printf '%s\r\n' '$(prvsly_disks_readme)' > $(PRVSLY_CARD)/disks/README.txt
	@cp $(foreach board,$(PRVSLY_BOARDS),build/$(board)/previously-$(board).img) $(PRVSLY_CARD)/
	@cp $(call prvsly_stdlib,pi4)/libs/circle/boot/armstub8-rpi4.bin $(PRVSLY_CARD)/
	@$(MAKE) --no-print-directory card-check

# The card's check as a release, which make card ends with: a card is only
# ever a release, so its kernels must come from committed files
# (scripts/build/release_inputs.py).
card-check:
	@python3 scripts/build/check_card.py --release $(PRVSLY_CARD)

# For scripts/build/release_inputs.py: the tree's files the card holds.
print-card-sources:
	@echo $(foreach file,$(PRVSLY_CARD_FILES),$(call prvsly_card_source,$(file)))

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
