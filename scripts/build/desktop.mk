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
# every module under core/, host and emulator/, boards/desktop/'s and the
# admin's interface/admin-* but for the test build's routes (interface/admin-test), with Previous and zlib (scripts/build/previous_library.mk), and the menu (src/port/menu.c,
# osd.c). The live page's server (boards/desktop/live/) is one of the modules.
#

include scripts/build/modules.mk
include scripts/gates/bar.mk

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
PREVIOUS_AR = ar
PREVIOUS_BOARD_CFLAGS = $(CFLAGS)
PREVIOUS_BOARD_PREFIX :=
PREVIOUS_BOARD_SLIRP := $(if $(wildcard /usr/include/sys/filio.h)$(filter Darwin,$(shell uname)),-DHAVE_SYS_FILIO_H)
include scripts/build/previous_library.mk

# A module only the Pi's test build has (kernel.mk's test_api) is no part of it:
# interface/admin-test and interface/test-api are test endpoints, which a release never has.
DESKTOP_MODULES := $(foreach module,$(filter core/% host emulator/% boards/desktop/% interface/admin-%,$(MODULES)),\
                     $(if $($(module).test_api),,$(module)))
MODULE_SRCS := $(foreach module,$(DESKTOP_MODULES),$($(module).sources))

# The tree's root for the project's own includes, with -iquote, so only
# quoted includes look there.
ROOT_INCLUDE := -iquote .

# The modules: the bar's flags (scripts/gates/bar.mk), and Previous's and
# SLiRP's headers as a system's, so the bar holds our code and not theirs.
MODULE_FLAGS = -O2 -g $(DESKTOP_SANITIZER_FLAGS) $(PRVSLY_CXX_STANDARD) $(PRVSLY_BAR_WARNINGS) $(ROOT_INCLUDE) \
               $(subst -I ,-isystem ,$(PREVIOUS_INCLUDES)) -isystem $(PREVIOUS)/slirp $(PREVIOUS_SLIRP_CFLAGS) \
               $(PREVIOUS_BOARD_SLIRP)

PORT_SRCS := src/port/menu.c src/port/osd.c
OBJS := $(addprefix $(OBJ)/,$(PORT_SRCS:.c=.o) $(MODULE_SRCS:.cpp=.o))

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

# The menu: Previous's headers and the modules' C headers.
$(addprefix $(OBJ)/,$(PORT_SRCS:.c=.o)): $(OBJ)/%.o: %.c src/port/osd.h emulator/previous/machine/next_machine.h \
                                         emulator/previous/machine/front_calls.h $(wildcard host/*.h)
	@mkdir -p $(dir $@)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) -std=gnu11 $(PREVIOUS_INCLUDES) $(PREVIOUS_PREFIX) $(ROOT_INCLUDE) \
	      -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -c -o $@ $<

# The simulator gives the live page's server its page where the tree has it
# (boards/desktop/live/module.mk).
$(OBJ)/boards/desktop/simulator/simulator.o: MODULE_FLAGS += $(boards/desktop/live.page_flag)

# A module's object is built again when a header of the modules changes:
# few, and the build is quick.
MODULE_HEADERS := $(foreach module,$(DESKTOP_MODULES),$(wildcard $(module)/*.hpp $(module)/*.h))
$(addprefix $(OBJ)/,$(MODULE_SRCS:.cpp=.o)): $(OBJ)/%.o: %.cpp $(MODULE_HEADERS)
	@mkdir -p $(dir $@)
	@echo "  CPP   $<"
	@$(CXX) $(MODULE_FLAGS) -c -o $@ $<

print-build-dir:
	@echo $(B)

print-program:
	@echo $(PROGRAM)

# The files of the bar this build compiles, and their headers, for
# scripts/gates/tidy.sh and docs.sh.
print-bar-files:
	@echo $(PRVSLY_DESKTOP_BAR_FILES)
