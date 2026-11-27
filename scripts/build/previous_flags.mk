#
# Where Previous's files and SLiRP's find their headers, and the flags they
# are built with: for the library every build links
# (scripts/build/previous_library.mk), and for the host tests that build one
# of Previous's files on its own (scripts/build/host_tests.mk), so a test
# compiles that file as the build does.
#
# PREVIOUS_SOURCE_INCLUDES reads PRVSLY_PREVIOUS_INCLUDE from
# emulator/previous/host/module.mk when it is used.
#

PREVIOUS := third_party/previous/src

# Previous's include folders, in its build's order (src/CMakeLists.txt),
# after the one with config.h and <SDL3/SDL.h> (emulator/previous/host/).
PREVIOUS_INCLUDE_DIRS := includes debug dsp softfloat dimension cpu
# Those folders and src/ itself, after the one with config.h. The library
# adds the CPU core's generated headers and zlib's (PREVIOUS_INCLUDES).
# PREVIOUS_FOLDER_BEFORE_<folder> comes right before that folder: the library
# sets PREVIOUS_FOLDER_BEFORE_cpu to its copy's cpu folder where a patch
# changes a header of the CPU core (scripts/build/previous_library.mk), and
# it is empty for every other folder and every other build.
PREVIOUS_SOURCE_INCLUDES = -I $(PRVSLY_PREVIOUS_INCLUDE) \
        $(foreach folder,$(PREVIOUS_INCLUDE_DIRS),$(addprefix -I ,$(PREVIOUS_FOLDER_BEFORE_$(folder))) -I $(PREVIOUS)/$(folder)) -I $(PREVIOUS)

# The flags Previous's build gives its sources: the CPU core is WinUAE's
# and kept in step with it, so its warnings are left alone (-w); -fwrapv as
# Previous's build has it, as the CPU core counts on signed overflow
# wrapping. GCC 14 and later make passing an int * for an int32_t * an
# error; with the 32-bit Arm toolchain int32_t is a long, of the same size.
# -fno-common puts a variable defined without a value in more than one
# file into BSS as one, as GCC does by default and Apple's clang does not:
# the macOS linker otherwise gathers them in a common section whose
# alignment it has to reduce.
PREVIOUS_CFLAGS := -std=gnu11 -fwrapv -fno-common -w -Wno-incompatible-pointer-types

# SLiRP's folders, after Previous's.
PREVIOUS_SLIRP_INCLUDES := -I $(PREVIOUS)/slirp -I $(PREVIOUS)/slirp/rpc
# What SLiRP's CMake build finds (src/slirp/CMakeLists.txt) on a C library
# with BSD sockets.
PREVIOUS_SLIRP_CFLAGS := -DHAVE_SYS_IOCTL_H -DHAVE_UNISTD_H -DHAVE_STRERROR
# SLiRP's and Previous's servers' socket calls are the NeXT network's
# (emulator/previous/sockets/socket_redirect.h, with the tree's root for
# its quoted includes).
SOCKET_REDIRECT := emulator/previous/sockets/socket_redirect.h
