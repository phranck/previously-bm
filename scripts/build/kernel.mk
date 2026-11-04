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

# The version the kernel shows (scripts/build/version.py); the test loop
# gives the commit on the command line, so that two builds of the same
# uncommitted changes can be told apart.
PRVSLY_VERSION ?= $(shell python3 scripts/build/version.py --release)
PRVSLY_COMMIT ?= $(shell python3 scripts/build/version.py --commit)
# "r1858": the Subversion revision of Previous in third_party/previous.
PRVSLY_PREVIOUS_REVISION := r$(shell python3 scripts/build/fetch_previous.py --pinned)

# Previously's modules: each module.mk names its sources for the kernel,
# and the Pi (raspi) or the test build (test_api) a module is only for. A
# module for the desktop simulator alone (desktop) is never the kernel's.
include scripts/build/modules.mk
# The kit's headers and their folder, before INCLUDE takes the folder below.
include scripts/build/kit.mk
# The admin's interface, as one source.
include scripts/build/admin_files.mk
# $(call module_built,MODULE): MODULE if this build has it, or nothing.
module_built = $(if $(and $(if $($(1).desktop),,yes),$(if $($(1).raspi),$(filter $(RASPPI),$($(1).raspi)),yes),$(if $($(1).test_api),$(filter 1,$(PRVSLY_TEST_API)),yes)),$(1))
BUILT_MODULES = $(foreach module,$(MODULES),$(call module_built,$(module)))

# The kernel's sources in src/, and the modules'.
SOURCE_OBJS = src/port/menu.o src/port/osd.o \
              $(PRVSLY_ADMIN_FILES_SOURCE:.cpp=.o) \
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

include scripts/gates/bar.mk
# Circle's Rules.mk takes C++17 unless told otherwise.
STANDARD := $(PRVSLY_CXX_STANDARD)

include $(CIRCLEHOME)/Rules.mk

# Every object and dependency file goes into the board's folder. Circle's
# Rules.mk would build each beside its source, so these rules take an
# object under $(OBJ) from the source of the same path; Circle's never
# match there, as no source lies under build/. A dependency file names its
# object and itself, and -MP adds a target for each header it names, so a
# header moved or deleted leaves make no rule it lacks, and an incremental
# build goes on; GCC refuses -MP without -M, so it stays out of the compile
# flags.
PRVSLY_DEPENDENCY_FLAGS = -M -MG -MP -MT $(OBJ)/$*.o -MT $@ -MF $@

$(OBJ)/%.o: %.S
	@mkdir -p $(dir $@)
	@echo "  AS    $<"
	@$(AS) $(AFLAGS) -c -o $@ $<

$(OBJ)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) $(C_STANDARD) -c -o $@ $<

$(OBJ)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(CPP) $(CPPFLAGS) -c -o $@ $<

$(OBJ)/%.d: %.S
	@mkdir -p $(dir $@)
	@$(AS) $(AFLAGS) $(PRVSLY_DEPENDENCY_FLAGS) $<

$(OBJ)/%.d: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(PRVSLY_DEPENDENCY_FLAGS) $<

$(OBJ)/%.d: %.cpp
	@mkdir -p $(dir $@)
	@$(CPP) $(CPPFLAGS) $(PRVSLY_DEPENDENCY_FLAGS) $<

# The root for the project's own includes (#include "core/text/text_line.hpp"),
# with -iquote, so only those quoted includes look there.
INCLUDE := $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(CIRCLEHOME)/addon/fatfs \
           -I $(B) $(PRVSLY_GENERATED_INCLUDE) -iquote $(ROOT)

# Previous is built with Circle's flags as they are here, before the
# version's defines join them below, which only the files that show the
# version need: Previous's objects are built again when their flags change.
PREVIOUS_BOARD_CFLAGS := $(CFLAGS)

# The code that meets the bar for code quality (docs/BUILDING.md): the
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

# The kit's headers (scripts/build/kit.mk), made before anything is compiled
# or its dependencies are read, so a dependency file names them as they are.
$(OBJS) $(DEPS): | $(PRVSLY_KIT_HEADERS)

# stat() of the card's root (boards/raspberry-pi/posix/posix.cpp).
LDFLAGS += --wrap=stat

VERSION_DEFINES = -DPRVSLY_VERSION=\"$(PRVSLY_VERSION)\" -DPRVSLY_COMMIT=\"$(PRVSLY_COMMIT)\" \
                  -DPRVSLY_PREVIOUS_REVISION=\"$(PRVSLY_PREVIOUS_REVISION)\"
CFLAGS += $(VERSION_DEFINES)
CPPFLAGS += $(VERSION_DEFINES)

# The files that build the version in (grep PRVSLY_VERSION, PRVSLY_COMMIT
# and PRVSLY_PREVIOUS_REVISION in boards/, interface/ and src/) are rebuilt
# when it changes: make would not see a change of these defines on its own.
PRVSLY_VERSION_STAMP := $(B)/prvsly_version
$(call prvsly_write_if_changed,$(PRVSLY_VERSION_STAMP),$(VERSION_DEFINES))
$(addprefix $(OBJ)/,boards/raspberry-pi/admin/pi_platform.o boards/raspberry-pi/kernel/pi_kernel.o interface/f12/menu_front.o src/port/menu.o): $(PRVSLY_VERSION_STAMP)

# Previous, its CPU core and zlib (scripts/build/previous_library.mk), with what
# every machine needs before each of Previous's files
# (emulator/previous/host/prefix.h) and what the Pi's C library lacks or
# defines otherwise (boards/raspberry-pi/posix/posix.h, and the headers
# SLiRP includes that it hasn't, boards/raspberry-pi/posix/include/).
PREVIOUS_CC = $(CC)
PREVIOUS_AR = $(AR)
PREVIOUS_BOARD_PREFIX := -include boards/raspberry-pi/posix/posix.h
PREVIOUS_BOARD_SLIRP := -I boards/raspberry-pi/posix/include
include scripts/build/previous_library.mk

# The PNG writer compresses with zlib's deflate, which Previous's library
# holds; its header is included as a system's, so the bar holds our code and
# not zlib's.
$(OBJ)/core/png/%.o $(OBJ)/core/png/%.d: CPPFLAGS += -isystem $(ZLIB)

# The port's C files include Previous's headers.
$(OBJ)/src/port/%.o $(OBJ)/src/port/%.d: CFLAGS += $(PREVIOUS_INCLUDES) -std=gnu11 $(PREVIOUS_PREFIX)

# The menu's drawing includes stb_truetype's header as a system's, so its
# code is held to its own standard and not the bar's (interface/nextstep/truetype.cpp).
$(OBJ)/interface/nextstep/%.o $(OBJ)/interface/nextstep/%.d: CPPFLAGS += -isystem third_party/stb

# The emulator's modules include Previous's headers and SLiRP's as a
# system's, so the bar holds our code and not theirs, with the headers the
# Pi's C library lacks (boards/raspberry-pi/posix/include/).
$(OBJ)/emulator/previous/%.o $(OBJ)/emulator/previous/%.d: CPPFLAGS += $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES)) \
	-isystem $(PREVIOUS)/slirp -isystem boards/raspberry-pi/posix/include $(PREVIOUS_SLIRP_CFLAGS)

$(TARGET).img: $(PREVIOUS_LIB)

# The libraries the kernel links, by name, in the order the linker needs:
# each needs only those after it. newlib's are in circle-stdlib's copy, and
# each of Circle's is named by its folder in Circle and its name.
PRVSLY_NEWLIB_LIBRARIES := m c circlenewlib
PRVSLY_CIRCLE_LIBRARIES := addon/SDCard/sdcard lib/usb/usb lib/input/input addon/fatfs/fatfs lib/fs/fs lib/net/net \
                           addon/wlan/hostap/wpa_supplicant/wpa_supplicant addon/wlan/wlan lib/sound/sound \
                           lib/sched/sched lib/circle
LIBS := $(PREVIOUS_LIB) $(foreach library,$(PRVSLY_NEWLIB_LIBRARIES),$(CIRCLE_STDLIB_INSTALL_DIR)/lib/lib$(library).a) \
        $(foreach library,$(PRVSLY_CIRCLE_LIBRARIES),$(CIRCLEHOME)/$(dir $(library))lib$(notdir $(library)).a)

.DEFAULT_GOAL := $(TARGET).img
.PHONY: print-bar-files

-include $(DEPS)
