# emulator/previous/host: What Previous's host.h asks of the machine, the header included before each of Previous's files, and Previous's build options and <SDL3/SDL.h> for host.h (include/).

MODULES += emulator/previous/host
emulator/previous/host.interface := emulator/previous/host/prefix.h
emulator/previous/host.sources := emulator/previous/host/host_calls.cpp emulator/previous/host/temporary_file.cpp
emulator/previous/host.depends := emulator/previous/profile host
emulator/previous/host.test_depends := core/testing
emulator/previous/host.tests := emulator/previous/host/host_calls_test
emulator/previous/host/host_calls_test.sources := emulator/previous/host/host_calls_test.cpp emulator/previous/host/host_calls.cpp emulator/previous/host/temporary_file.cpp emulator/previous/profile/profile.cpp

# Where Previous finds config.h and its host.h <SDL3/SDL.h>, and the header
# that comes before each of Previous's files: for every build of Previous's
# files (scripts/build/previous_library.mk).
PRVSLY_PREVIOUS_INCLUDE := emulator/previous/host/include
PRVSLY_PREVIOUS_PREFIX := emulator/previous/host/prefix.h

# The test compiles host_calls.cpp, which includes Previous's host.h.
emulator/previous/host/host_calls_test.flags := -isystem third_party/previous/src/includes -isystem $(PRVSLY_PREVIOUS_INCLUDE)
