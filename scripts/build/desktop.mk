#
# The desktop simulator, built for the computer the build runs on
# (boards/desktop/simulator/), into build/desktop/.
#
#   make -f scripts/build/desktop.mk [PRVSLY_SANITIZE=1]
#
# Run from the tree's root, or "make desktop" there. PRVSLY_SANITIZE=1
# builds with AddressSanitizer and UndefinedBehaviorSanitizer into
# build/desktop-sanitize/, so the two builds never share an object file;
# both stop the program at their first report, so a test with one fails.
# "print-build-dir" prints the folder and "print-program" the program,
# which tests/desktop/run.py and scripts/desktop/live_simulator.sh ask for rather than
# naming them themselves.
#
# The simulator runs the emulator's modules unchanged on the desktop board:
# every module under core/, host and emulator/, boards/desktop/'s, the
# admin's interface/admin-* but for the test build's routes
# (interface/admin-test), and the front end every kernel has: the Control Board
# with its messages and notifications (interface/f12 and the modules under
# it, such as its turns on the emulator's thread in interface/f12/front), its drawing
# (interface/nextstep) and the boot screen (interface/boot), with Previous and
# zlib (scripts/build/previous_library.mk). The live page's server
# (boards/desktop/live/) is one of the modules.
#

include scripts/build/modules.mk
include scripts/gates/bar.mk
# The kit's headers and the Control Board's layout, which the front end's modules
# include.
include scripts/build/kit.mk
include scripts/build/stamp.mk
include scripts/build/version.mk
include scripts/build/compiler_cache.mk

CC ?= cc
CXX ?= c++
PRVSLY_SANITIZE ?= 0
ifeq ($(PRVSLY_SANITIZE),1)
DESKTOP_SANITIZER_FLAGS := $(PRVSLY_SANITIZER_FLAGS)
B := build/desktop-sanitize
else
DESKTOP_SANITIZER_FLAGS :=
B := build/desktop
endif
OBJ := $(B)/obj
PROGRAM := $(B)/previously-sim

# The C flags of everything C here: config.h turns on what the host's C
# library has beyond the Pi's (emulator/previous/host/include/config.h).
CFLAGS := -O2 -g -DPRVSLY_HOST_LIBC $(DESKTOP_SANITIZER_FLAGS)

# Previous, its CPU core and zlib, with SLiRP's ioctl() header as the
# host's C library has it.
PREVIOUS_CC = $(CC)
PREVIOUS_CXX = $(CXX)
PREVIOUS_AR = ar
PREVIOUS_BOARD_CFLAGS = $(CFLAGS)
PREVIOUS_BOARD_CXXFLAGS = -O2 -g -DPRVSLY_HOST_LIBC $(DESKTOP_SANITIZER_FLAGS) $(PRVSLY_CXX_STANDARD)
PREVIOUS_BOARD_PREFIX :=
PREVIOUS_BOARD_SLIRP := $(if $(wildcard /usr/include/sys/filio.h)$(filter Darwin,$(shell uname)),-DHAVE_SYS_FILIO_H)
include scripts/build/previous_library.mk

# A module only the Pi's test build has (kernel.mk's test_api) is no part of it:
# interface/admin-test and interface/test-api are test endpoints, which a release never has.
DESKTOP_MODULES := $(foreach module,$(filter core/% host emulator/% boards/desktop/% interface/admin-% interface/f12 \
                                              interface/f12/% interface/nextstep interface/boot,$(MODULES)),\
                     $(if $($(module).test_api),,$(module)))
MODULE_SRCS := $(foreach module,$(DESKTOP_MODULES),$($(module).sources))

# The tree's root for the project's own includes, with -iquote, so only
# quoted includes look there.
ROOT_INCLUDE := -iquote .

# The modules: the bar's flags (scripts/gates/bar.mk), and Previous's and
# SLiRP's headers as a system's, so the bar holds our code and not theirs.
MODULE_FLAGS = -O2 -g $(DESKTOP_SANITIZER_FLAGS) -DPRVSLY_TEST_API=0 $(PRVSLY_CXX_STANDARD) $(PRVSLY_BAR_WARNINGS) $(ROOT_INCLUDE) \
               $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES)) -isystem $(PREVIOUS)/slirp $(PREVIOUS_SLIRP_CFLAGS) \
               $(PREVIOUS_BOARD_SLIRP) $(PRVSLY_GENERATED_INCLUDE)

OBJS := $(addprefix $(OBJ)/,$(MODULE_SRCS:.cpp=.o))

# The code of the desktop board that meets the bar: what the Pi's kernels
# build is the Pi's gates' (scripts/build/kernel.mk's PRVSLY_BAR_FILES), the
# desktop board's modules are this build's, with host/'s headers, which
# document the functions the board defines.
PRVSLY_DESKTOP_BAR_FILES := $(foreach module,$(filter boards/desktop/%,$(DESKTOP_MODULES)),\
                              $(filter-out %_test.cpp,$(wildcard $(module)/*.cpp $(module)/*.hpp $(module)/*.h))) \
                            $(wildcard host/*.h)

.DEFAULT_GOAL := $(PROGRAM)
.PHONY: print-build-dir print-program print-bar-files

# Linked as C++, for the modules.
$(PROGRAM): $(OBJS) $(PREVIOUS_LIB)
	@echo "  LD    $@"
	@$(CXX) $(DESKTOP_SANITIZER_FLAGS) -o $@ $(OBJS) $(PREVIOUS_LIB) -lm -pthread

# The kit's headers, made before anything is compiled, as kernel.mk makes
# them, and the copy of a patched header of Previous's CPU core, which the
# modules read as Previous's own files do (scripts/build/previous_library.mk).
$(OBJS): | $(PRVSLY_KIT_HEADERS) $(PREVIOUS_HEADERS_MADE)

# The menu's drawing includes stb_truetype's header as a system's, as
# kernel.mk gives it (interface/nextstep/truetype.cpp).
$(OBJ)/interface/nextstep/%.o: MODULE_FLAGS += -isystem third_party/stb

# The disk systems' archives are read with the LZMA SDK's decoder, whose
# header is included as kernel.mk gives it (interface/admin-setup/).
$(OBJ)/interface/admin-setup/%.o: MODULE_FLAGS += $(LZMA_SDK_INCLUDE)

# The simulator gives the live page's server its page where the tree has it
# (boards/desktop/live/module.mk).
$(OBJ)/boards/desktop/simulator/simulator.o: MODULE_FLAGS += $(boards/desktop/live.page_flag)

# The version the simulator shows, in the Control Board's Info panel and the
# admin, as a kernel shows it. The files that build it in are rebuilt when it
# changes: make would not see a change of these defines on its own.
PRVSLY_DESKTOP_VERSIONED := $(addprefix $(OBJ)/,interface/f12/front/menu_front.o boards/desktop/admin/host_platform.o)
PRVSLY_VERSION_STAMP := $(B)/prvsly_version
$(call prvsly_write_if_changed,$(PRVSLY_VERSION_STAMP),$(VERSION_DEFINES))
$(PRVSLY_DESKTOP_VERSIONED): MODULE_FLAGS += $(VERSION_DEFINES)
$(PRVSLY_DESKTOP_VERSIONED): $(PRVSLY_VERSION_STAMP)

# A module's object is built again when a header of the modules changes:
# few, and the build is quick.
MODULE_HEADERS := $(foreach module,$(DESKTOP_MODULES),$(wildcard $(module)/*.hpp $(module)/*.h))
$(addprefix $(OBJ)/,$(MODULE_SRCS:.cpp=.o)): $(OBJ)/%.o: %.cpp $(MODULE_HEADERS)
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(call prvsly_compile,$(CXX)) $(MODULE_FLAGS) -c -o $@ $<

# The standalone core builds MAME's decoder in, from this build's patched copy.
MAME_I860_PATCHED_DIR := $(B)/mame-i860-patched
include scripts/build/mame_i860.mk
$(OBJ)/emulator/dimension/i860.o: MODULE_FLAGS += $(MAME_I860_FLAGS)
$(OBJ)/emulator/dimension/i860.o: $(MAME_I860_STAMP)

print-build-dir:
	@echo $(B)

print-program:
	@echo $(PROGRAM)

# The files of the bar this build compiles, and their headers, for
# scripts/gates/tidy.sh and docs.sh.
print-bar-files:
	@echo $(PRVSLY_DESKTOP_BAR_FILES)
