#
# The kernel for one board, built into build/<board>/.
#
#   make -f scripts/build/kernel.mk BOARD=pi4|pi5 [PRVSLY_TEST_API=1]
#
# The Makefile in the tree's root runs this once the board's libraries are
# built (scripts/build/libraries.mk) and with the toolchain on the PATH
# (scripts/build/toolchain.mk); run "make pi4" or "make pi5" there rather
# than this. Every object goes into build/<board>/obj/, Previous's and
# zlib's into build/<board>/previous/ and build/<board>/zlib/, and the
# kernel is build/<board>/previously-<board>.img, so both boards build side
# by side.
#

ROOT := $(CURDIR)

ifeq ($(filter pi4 pi5,$(BOARD)),)
$(error BOARD must be pi4 or pi5; run "make pi4" or "make pi5" in the tree's root)
endif

B := build/$(BOARD)
OBJ := $(B)/obj
STDLIB := $(B)/circle-stdlib
ifeq ($(wildcard $(STDLIB)/.built),)
$(error $(STDLIB) is not built; run "make $(BOARD)" in the tree's root)
endif

# circle-stdlib's configuration names the copy's folders, and Circle's
# holds the board (RASPPI), needed here before Rules.mk to pick the board's
# code.
include $(STDLIB)/Config.mk
include $(CIRCLEHOME)/Config.mk

# The kernel's name, which config.txt's kernel= loads on each board, in the
# board's folder. Circle's Rules.mk takes TARGET from here, as it sets its
# own with ?=.
TARGET := $(B)/previously-$(BOARD)

# The version the kernel shows.
include scripts/build/version.mk

# Previously's modules: each module.mk names its sources for the kernel,
# and the Pi (raspi) or the test build (test_api) a module is only for. A
# module for the desktop simulator alone (desktop) is never the kernel's.
include scripts/build/modules.mk
# The kit's headers and their folder, before INCLUDE takes the folder below.
include scripts/build/kit.mk
# The admin's interface, as one source.
include scripts/build/admin_files.mk
# The root certificates the HTTPS client trusts, as one source.
include scripts/build/ca_bundle.mk
# mbed TLS's configuration, as the library is built with it.
include scripts/build/mbedtls.mk
# $(call module_built,MODULE): MODULE if this build has it, or nothing.
module_built = $(if $(and $(if $($(1).desktop),,yes),$(if $($(1).raspi),$(filter $(RASPPI),$($(1).raspi)),yes),$(if $($(1).test_api),$(filter 1,$(PRVSLY_TEST_API)),yes)),$(1))
BUILT_MODULES = $(foreach module,$(MODULES),$(call module_built,$(module)))

# The kernel's sources: the admin's interface, the root certificates, and
# the modules'.
SOURCE_OBJS = $(PRVSLY_ADMIN_FILES_SOURCE:.cpp=.o) $(PRVSLY_CA_BUNDLE_SOURCE:.cpp=.o) \
              $(patsubst %.cpp,%.o,$(foreach module,$(BUILT_MODULES),$($(module).sources)))
OBJS = $(addprefix $(OBJ)/,$(SOURCE_OBJS))

# PRVSLY_TEST_API=1 builds the test endpoints (interface/test-api/testapi.cpp): a
# screenshot, keyboard and mouse input, and a test card in place of the
# NeXT's picture, over the admin's test routes (interface/admin-test), for
# tests/pi/testloop.py. They let anyone on the network operate
# NeXTSTEP, so a release never has them (docs/adr/0007). The setting goes into build/<board>/prvsly_test_api.h,
# which is rewritten only when it changes, so the files that include it
# are rebuilt then and only then.
# Only make's command line may switch it on: an exported variable would
# reach every build, a release's too.
ifeq ($(origin PRVSLY_TEST_API),environment)
$(error PRVSLY_TEST_API is set in the environment; give it on make's command line instead)
endif
PRVSLY_TEST_API ?= 0

# Only the offline acceptance kit supplies a pin. Never inherit it from a shell.
ifneq ($(origin PRVSLY_BOOT_PIN),undefined)
ifneq ($(origin PRVSLY_BOOT_PIN):$(PRVSLY_TEST_API),command line:1)
$(error PRVSLY_BOOT_PIN requires an explicit test build)
endif
ifneq ($(shell printf '%s' '$(subst ','"'"',$(PRVSLY_BOOT_PIN))' | grep -Ex '[0-9a-f]{64}'),$(PRVSLY_BOOT_PIN))
$(error Invalid PRVSLY_BOOT_PIN)
endif
ifeq ($(strip $(PRVSLY_BOOT_PIN)),)
$(error Missing PRVSLY_BOOT_PIN)
endif
endif

include scripts/gates/bar.mk
# Circle's Rules.mk takes C++17 unless told otherwise.
STANDARD := $(PRVSLY_CXX_STANDARD)

include $(CIRCLEHOME)/Rules.mk
include scripts/build/compiler_cache.mk

# Each compilation writes its dependency file beside its object
# (scripts/build/dependencies.mk). Empty dependency targets suppress
# Circle's separate preprocessing rules.
include scripts/build/dependencies.mk
ifeq ($(strip $(CHECK_DEPS)),1)
$(OBJS): $(OBJ)/%.o: $(OBJ)/%.d
$(DEPS): ;
endif

$(OBJ)/%.o: %.S
	@mkdir -p $(dir $@)
	@echo "  AS    $<"
	@$(call prvsly_compile,$(AS)) $(AFLAGS) $(PRVSLY_DEPENDENCY_FLAGS) -c -o $@ $<
	@$(PRVSLY_KEEP_DEPENDENCIES)

$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(call prvsly_compile,$(CC)) $(CFLAGS) $(C_STANDARD) $(PRVSLY_DEPENDENCY_FLAGS) -c -o $@ $<
	@$(PRVSLY_KEEP_DEPENDENCIES)

$(OBJ)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(call prvsly_compile,$(CPP)) $(CPPFLAGS) $(PRVSLY_DEPENDENCY_FLAGS) -c -o $@ $<
	@$(PRVSLY_KEEP_DEPENDENCIES)

# The root for the project's own includes (#include "core/text/text_line.hpp"),
# with -iquote, so only those quoted includes look there.
INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(CIRCLEHOME)/addon/fatfs \
           -I $(B) $(PRVSLY_GENERATED_INCLUDE) -iquote $(ROOT)

# Previous is built with Circle's flags as they are here, before the
# version's defines join them below, which only the files that show the
# version need: Previous's objects are built again when their flags change.
PREVIOUS_BOARD_CFLAGS := $(CFLAGS) -DPRVSLY_TEST_API=$(PRVSLY_TEST_API)
PREVIOUS_BOARD_CXXFLAGS := $(CPPFLAGS) -DPRVSLY_TEST_API=$(PRVSLY_TEST_API)

# The code that meets the bar for code quality (docs/building-and-testing.md): the
# modules', with the headers in a module's include/ folder, whose paths
# another project names (config.h and <SDL3/SDL.h> for Previous, <sys/un.h> for SLiRP).
# Its objects build without a single warning, and scripts/gates/tidy.sh
# checks these files ("print-bar-files"). The desktop simulator's modules
# are its own build's (scripts/build/desktop.mk).
PRVSLY_BAR_FILES := $(foreach module,$(MODULES),$(if $($(module).desktop),,$(filter-out %_test.cpp,$(wildcard $(module)/*.cpp $(module)/*.hpp $(module)/*.h $(module)/include/*.h $(module)/include/*/*.h))))
PRVSLY_BAR_OBJS := $(filter $(addprefix $(OBJ)/,$(patsubst %.cpp,%.o,$(filter %.cpp,$(PRVSLY_BAR_FILES)))),$(OBJS))
$(PRVSLY_BAR_OBJS): CPPFLAGS += $(PRVSLY_BAR_WARNINGS)

# The files of the bar this board's build compiles, and their headers.
print-bar-files:
	@echo $(patsubst $(OBJ)/%.o,%.cpp,$(PRVSLY_BAR_OBJS)) $(filter-out %.cpp,$(PRVSLY_BAR_FILES))

include scripts/build/stamp.mk
$(call prvsly_write_if_changed,$(B)/prvsly_test_api.h,$(prvsly_hash)define PRVSLY_TEST_API $(PRVSLY_TEST_API))

$(call prvsly_write_if_changed,$(B)/prvsly_boot_fixture.h,$(if $(PRVSLY_BOOT_PIN),$(prvsly_hash)define PRVSLY_BOOT_PIN "$(PRVSLY_BOOT_PIN)"))

# The kit's headers are made before compilation, so the dependency file
# records the generated headers as the compiler includes them.
$(OBJS): | $(PRVSLY_KIT_HEADERS)

# stat() of the card's root (boards/raspberry-pi/posix/posix.cpp).
LDFLAGS += --wrap=stat
# Serialize FatFs and native I/O at the physical device, below the volume locks.
LDFLAGS += --wrap=disk_status --wrap=disk_initialize --wrap=disk_read --wrap=disk_write --wrap=disk_ioctl
LDFLAGS += --wrap=File_MakeAbsoluteName
# Previous's log lines from the NeXTdimension's spare core
# (boards/raspberry-pi/posix/previous_log.cpp).
LDFLAGS += --wrap=Log_PrintfInt
# exit() ends the machine and runs no static object's destructor
# (boards/raspberry-pi/kernel/exit.cpp).
LDFLAGS += --wrap=exit

CFLAGS += $(VERSION_DEFINES)
CPPFLAGS += $(VERSION_DEFINES)

# The files that build the version in (grep PRVSLY_VERSION, PRVSLY_COMMIT
# and PRVSLY_PREVIOUS_REVISION in boards/ and interface/) are rebuilt
# when it changes: make would not see a change of these defines on its own.
PRVSLY_VERSION_STAMP := $(B)/prvsly_version
$(call prvsly_write_if_changed,$(PRVSLY_VERSION_STAMP),$(VERSION_DEFINES))
$(addprefix $(OBJ)/,boards/raspberry-pi/admin/pi_platform.o boards/raspberry-pi/admin-test/pi_test_machine.o boards/raspberry-pi/kernel/pi_kernel.o interface/f12/front/menu_front.o): $(PRVSLY_VERSION_STAMP)

# Previous, its CPU core and zlib (scripts/build/previous_library.mk), with what
# every machine needs before each of Previous's files
# (emulator/previous/host/prefix.h) and what the Pi's C library lacks or
# defines otherwise (boards/raspberry-pi/posix/posix.h, and the headers
# SLiRP includes that it hasn't, boards/raspberry-pi/posix/include/).
PREVIOUS_CC = $(CC)
PREVIOUS_CXX = $(CPP)
PREVIOUS_AR = $(AR)
PREVIOUS_BOARD_PREFIX := -include boards/raspberry-pi/posix/posix.h
PREVIOUS_BOARD_SLIRP := -I boards/raspberry-pi/posix/include
include scripts/build/previous_library.mk

# A patched header of Previous's CPU core is read from the library's copy,
# by the modules that include Previous's headers as by Previous's own files.
$(OBJS): | $(PREVIOUS_HEADERS_MADE)

# The PNG writer compresses with zlib's deflate, which Previous's library
# holds; its header is included as a system's, so the bar holds our code and
# not zlib's.
$(OBJ)/core/png/%.o: CPPFLAGS += -isystem $(ZLIB)

# The NeXTdimension's core builds MAME's decoder in, from this build's patched
# copy (scripts/build/mame_i860.mk).
MAME_I860_PATCHED_DIR := $(B)/mame-i860-patched
include scripts/build/mame_i860.mk
$(OBJ)/emulator/dimension/i860.o: CPPFLAGS += $(MAME_I860_FLAGS)
$(OBJ)/emulator/dimension/i860.o: $(MAME_I860_STAMP)

# NeXTSTEP's zone files are checked with zlib's CRC-32 before its localtime
# is pointed at one (core/next/next_zone.cpp), for the same reason.
$(OBJ)/core/next/%.o: CPPFLAGS += -isystem $(ZLIB)

# The disk systems' archives are read with the LZMA SDK's decoder and checked
# with zlib's CRC-32, both in Previous's library; their headers are included
# as a system's for the same reason (interface/admin-setup/).
$(OBJ)/interface/admin-setup/%.o: CPPFLAGS += $(LZMA_SDK_INCLUDE) -isystem $(ZLIB)

# The admin checks the Imager's password line with Openwall's yescrypt, in
# Previous's library as well; its header is included as a system's for the
# same reason (interface/admin-crypto/yescrypt.cpp).
$(OBJ)/interface/admin-crypto/%.o: CPPFLAGS += $(YESCRYPT_INCLUDE)

# The Pi's admin holds a system fetch, whose unpacker keeps the decoder's
# state (interface/admin-setup/disk_unpacker.hpp), so its files include the
# LZMA SDK's header too.
$(OBJ)/boards/raspberry-pi/admin/%.o: CPPFLAGS += $(LZMA_SDK_INCLUDE)

# The menu's drawing includes stb_truetype's header as a system's, so its
# code is held to its own standard and not the bar's (interface/nextstep/truetype.cpp).
$(OBJ)/interface/nextstep/%.o: CPPFLAGS += -isystem third_party/stb

# The emulator's modules include Previous's headers and SLiRP's as a
# system's, so the bar holds our code and not theirs, with the headers the
# Pi's C library lacks (boards/raspberry-pi/posix/include/).
$(OBJ)/emulator/previous/%.o: CPPFLAGS += $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES)) \
	-isystem $(PREVIOUS)/slirp -isystem boards/raspberry-pi/posix/include $(PREVIOUS_SLIRP_CFLAGS)

# The structured admin state also reads the NeXTdimension's board interface.
$(OBJ)/interface/admin-utcp/%.o: CPPFLAGS += $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES))

# The HTTPS client includes mbed TLS's headers and circle-stdlib's as a
# system's, so the bar holds our code and not theirs, configured as the
# library is built (scripts/build/libraries.mk).
$(OBJ)/boards/raspberry-pi/https/%.o: CPPFLAGS += -isystem $(STDLIB)/include -isystem $(STDLIB)/libs/mbedtls/include \
	-I $(dir $(PRVSLY_MBEDTLS_USER_CONFIG)) $(PRVSLY_MBEDTLS_FLAGS)

# Previous's log on the Pi reads its log types and its log level.
$(OBJ)/boards/raspberry-pi/posix/previous_log.o: CPPFLAGS += $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES))

$(TARGET).img: $(PREVIOUS_LIB)

# The libraries the kernel links, by name, in the order the linker needs:
# each needs only those after it. newlib's are in circle-stdlib's copy, and
# each of Circle's is named by its folder in Circle and its name.
PRVSLY_NEWLIB_LIBRARIES := m c circlenewlib
# mbed TLS and circle-stdlib's modules for it, in the copy; they need
# newlib's and Circle's.
PRVSLY_MBEDTLS_LIBRARIES := src/circle-mbedtls/libcircle-mbedtls.a libs/mbedtls/library/libmbedtls.a \
                            libs/mbedtls/library/libmbedx509.a libs/mbedtls/library/libmbedcrypto.a
PRVSLY_CIRCLE_LIBRARIES := addon/SDCard/sdcard lib/usb/usb lib/input/input addon/fatfs/fatfs lib/fs/fs lib/net/net \
                           addon/wlan/hostap/wpa_supplicant/wpa_supplicant addon/wlan/wlan lib/sound/sound \
                           lib/sched/sched lib/circle
LIBS := $(PREVIOUS_LIB) $(addprefix $(STDLIB)/,$(PRVSLY_MBEDTLS_LIBRARIES)) $(foreach library,$(PRVSLY_NEWLIB_LIBRARIES),$(CIRCLE_STDLIB_INSTALL_DIR)/lib/lib$(library).a) \
        $(foreach library,$(PRVSLY_CIRCLE_LIBRARIES),$(CIRCLEHOME)/$(dir $(library))lib$(notdir $(library)).a)

# The gate over who can reach Circle's scheduler reads the listing Circle's
# rule writes with the image. Its stamp is the build's goal, so every kernel
# build runs the gate after the link, and again when the gate or its
# reviewed list changes. A kernel with a chain into the scheduler whose top
# is not reviewed loses its image, so nothing copies or starts it; its
# listing stays for the reading.
PRVSLY_SCHEDULER_GATE := scripts/gates/scheduler_callers.py
PRVSLY_SCHEDULER_REVIEWED := scripts/gates/scheduler_callers.txt
PRVSLY_SCHEDULER_STAMP := $(TARGET).scheduler-checked
$(PRVSLY_SCHEDULER_STAMP): $(TARGET).img $(PRVSLY_SCHEDULER_GATE) $(PRVSLY_SCHEDULER_REVIEWED)
	@echo "  GATE  $(TARGET).lst"
	@python3 $(PRVSLY_SCHEDULER_GATE) $(TARGET).lst || { rm -f $(TARGET).img; exit 1; }
	@touch $@

.DEFAULT_GOAL := $(PRVSLY_SCHEDULER_STAMP)
.PHONY: print-bar-files

-include $(wildcard $(DEPS))
