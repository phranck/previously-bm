# emulator/previous/host: What Previous's host.h asks of the machine, the header included before each of Previous's files, the reading of the NeXT's Ethernet chip it declares, and Previous's build options and <SDL3/SDL.h> for host.h (include/).

MODULES += emulator/previous/host
emulator/previous/host.interface := emulator/previous/host/prefix.h emulator/previous/host/ethernet_reading.h
emulator/previous/host.sources := emulator/previous/host/host_calls.cpp emulator/previous/host/temporary_file.cpp
emulator/previous/host.depends := emulator/previous/profile host
emulator/previous/host.test_depends := core/storage core/testing third_party/previous/src/includes/file.h
emulator/previous/host.tests := emulator/previous/host/host_calls_test emulator/previous/host/prefix_test
emulator/previous/host/host_calls_test.sources := emulator/previous/host/host_calls_test.cpp emulator/previous/host/host_calls.cpp emulator/previous/host/temporary_file.cpp emulator/previous/profile/profile.cpp
emulator/previous/host/prefix_test.sources := emulator/previous/host/prefix_test.cpp

# Where Previous finds config.h and its host.h <SDL3/SDL.h>, and the header
# that comes before each of Previous's files: for every build of Previous's
# files (scripts/build/previous_library.mk).
PRVSLY_PREVIOUS_INCLUDE := emulator/previous/host/include
PRVSLY_PREVIOUS_PREFIX := emulator/previous/host/prefix.h

# The test compiles host_calls.cpp, which includes Previous's host.h.
emulator/previous/host/host_calls_test.flags := -isystem third_party/previous/src/includes -isystem $(PRVSLY_PREVIOUS_INCLUDE)

# scsi.c is C, so its test is a custom rule (scripts/build/host_tests.mk builds
# the listed sources with the C++ compiler). The copy of scsi.c has the patches
# that change it applied, as the build applies them
# (scripts/build/previous_patches.mk), and is compiled with Previous's own
# flags (scripts/build/previous_flags.mk), with the stand-ins of
# scsi_test_stubs.c for what it calls in file.c, the statusbar, the activity
# output and the log. Its setvbuf() is the stand-ins' prvsly_test_setvbuf(),
# as the image it gets from File_Open() is no stream.
ifdef HOST_TESTS
SCSI_TEST_PATCHES := $(call prvsly_patches_changing,scsi.c)
SCSI_TEST_COPY := $(OUT)/emulator/previous/host/previous
SCSI_TEST_SCSI_C := $(SCSI_TEST_COPY)/src/scsi.c
SCSI_TEST_INCLUDES := -include $(PRVSLY_PREVIOUS_PREFIX) $(PREVIOUS_SOURCE_INCLUDES) -iquote .
SCSI_TEST_FLAGS := $(PREVIOUS_CFLAGS) -DPRVSLY_TEST_API=1 $(SCSI_TEST_INCLUDES)
SCSI_TEST_SCSI_FLAGS := $(SCSI_TEST_FLAGS) -DPRVSLY_EMMC_TEST -Dsetvbuf=prvsly_test_setvbuf
SCSI_TEST_STUBS_FLAGS := -std=gnu11 -Wall -Werror $(SCSI_TEST_INCLUDES)
SCSI_TEST_OBJECTS := $(OUT)/emulator/previous/host/scsi.o $(OUT)/emulator/previous/host/scsi_test_stubs.o
SCSI_TEST_STORAGE := core/storage/emmc.cpp core/storage/memory_card.cpp
CUSTOM_TESTS += emulator/previous/host/scsi_transfer_test

$(SCSI_TEST_SCSI_C): $(call prvsly_patched_copy_inputs,$(SCSI_TEST_COPY),scsi.c,$(SCSI_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(SCSI_TEST_COPY),scsi.c,$(SCSI_TEST_PATCHES))

$(OUT)/emulator/previous/host/scsi.o: $(SCSI_TEST_SCSI_C) $(PRVSLY_PREVIOUS_PREFIX) emulator/previous/host/module.mk
	@mkdir -p $(dir $@)
	$(CC) $(SCSI_TEST_SCSI_FLAGS) -c -o $@ $(SCSI_TEST_SCSI_C)

$(OUT)/emulator/previous/host/scsi_test_stubs.o: emulator/previous/host/scsi_test_stubs.c $(PRVSLY_PREVIOUS_PREFIX)
	@mkdir -p $(dir $@)
	$(CC) $(SCSI_TEST_STUBS_FLAGS) -c -o $@ $<

$(OUT)/emulator/previous/host/scsi_transfer_test: emulator/previous/host/scsi_transfer_test.cpp $(SCSI_TEST_OBJECTS) \
                                                  core/testing/check.hpp $(SCSI_TEST_STORAGE) core/storage/emmc_runtime.hpp core/storage/emmc.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) -isystem third_party/previous/src/includes -o $@ $< $(SCSI_TEST_OBJECTS) $(SCSI_TEST_STORAGE)

# File_Write() itself runs here, from the same patched copy as the Pi build.
# Probes replace fwrite() and fflush(), failing them or calling the real ones.
# Function sections and dead stripping leave unrelated file.c dependencies out.
FILE_WRITE_TEST_PATCHES := $(call prvsly_patches_changing,file.c)
FILE_WRITE_TEST_COPY := $(OUT)/emulator/previous/host/file-write
FILE_WRITE_TEST_C := $(FILE_WRITE_TEST_COPY)/src/file.c
FILE_WRITE_TEST_OBJECT := $(OUT)/emulator/previous/host/file_write.o
CUSTOM_TESTS += emulator/previous/host/file_write_test emulator/previous/host/file_read_test

$(FILE_WRITE_TEST_C): $(call prvsly_patched_copy_inputs,$(FILE_WRITE_TEST_COPY),file.c,$(FILE_WRITE_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(FILE_WRITE_TEST_COPY),file.c,$(FILE_WRITE_TEST_PATCHES))

$(FILE_WRITE_TEST_OBJECT): $(FILE_WRITE_TEST_C) $(PRVSLY_PREVIOUS_PREFIX) emulator/previous/host/module.mk
	@mkdir -p $(dir $@)
	$(CC) $(SCSI_TEST_FLAGS) -ffunction-sections -fdata-sections -DPRVSLY_TEST_API=1 -Dfwrite=PrvslyTestWrite -Dfflush=PrvslyTestFlush -c -o $@ $<

$(OUT)/emulator/previous/host/file_write_test: emulator/previous/host/file_write_test.cpp $(FILE_WRITE_TEST_OBJECT) \
                                               core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) -isystem third_party/previous/src/includes -isystem emulator/previous/host/include $(PRVSLY_DEAD_STRIP) -o $@ $< $(FILE_WRITE_TEST_OBJECT)

$(OUT)/emulator/previous/host/file_read_test: emulator/previous/host/file_read_test.cpp $(FILE_WRITE_TEST_OBJECT) \
                                             core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) -isystem third_party/previous/src/includes -isystem emulator/previous/host/include $(PRVSLY_DEAD_STRIP) -o $@ $< $(FILE_WRITE_TEST_OBJECT)
endif
