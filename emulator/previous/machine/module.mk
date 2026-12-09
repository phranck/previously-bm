# emulator/previous/machine: The NeXT as a machine: Previous started and run, paused, switched off and on, its display's pace, the requests to restart it or switch the Pi off, the RAM Previous holds for it, the disk it starts from, its disk work added up, the gaps between its frames and ticks, Previous's settings on the card and its dialogs, and which of the pictures a test waits for its picture shows.

MODULES += emulator/previous/machine
emulator/previous/machine.interface := emulator/previous/machine/next_machine.h emulator/previous/machine/front_calls.h emulator/previous/machine/next_settings.hpp emulator/previous/machine/card_folders.hpp emulator/previous/machine/blank_disks.hpp emulator/previous/machine/second_picture.hpp emulator/previous/machine/start_disk.hpp emulator/previous/machine/state.hpp emulator/previous/machine/disk_tally.hpp emulator/previous/machine/gap_tally.hpp
emulator/previous/machine.sources := emulator/previous/machine/blank_disks.cpp emulator/previous/machine/card_folders.cpp emulator/previous/machine/machine_rules.cpp emulator/previous/machine/previous_run.cpp emulator/previous/machine/requests.cpp emulator/previous/machine/settings_publication.cpp emulator/previous/machine/machine_settings.cpp emulator/previous/machine/rom_settings.cpp emulator/previous/machine/next_ram.cpp emulator/previous/machine/front_end.cpp emulator/previous/machine/first_start.cpp emulator/previous/machine/guest_zone.cpp emulator/previous/machine/dialog_calls.cpp emulator/previous/machine/next_settings.cpp emulator/previous/machine/shown_screen.cpp emulator/previous/machine/start_disk.cpp emulator/previous/machine/state.cpp emulator/previous/machine/disk_tally.cpp
emulator/previous/machine.depends := core/concurrency core/memory core/network core/next core/picture core/settings core/storage core/text emulator/dimension emulator/previous/dimension emulator/previous/host emulator/previous/input emulator/previous/network emulator/previous/profile emulator/previous/screen emulator/previous/sound host third_party/previous/src/dimension/dimension.hpp
emulator/previous/machine.test_depends := core/testing
emulator/previous/machine.tests := emulator/previous/machine/blank_disks_test emulator/previous/machine/card_folders_test emulator/previous/machine/disk_tally_test emulator/previous/machine/gap_tally_test emulator/previous/machine/machine_test emulator/previous/machine/next_ram_test emulator/previous/machine/next_settings_test emulator/previous/machine/requests_test emulator/previous/machine/settings_publication_test emulator/previous/machine/second_picture_test emulator/previous/machine/shown_screen_test emulator/previous/machine/start_disk_test emulator/previous/machine/state_test emulator/previous/machine/state_threads_test
emulator/previous/machine/state_test.sources := emulator/previous/machine/state_test.cpp emulator/previous/machine/state.cpp core/next/next_images.cpp core/text/any_case.cpp
emulator/previous/machine/state_threads_test.sources := emulator/previous/machine/state_threads_test.cpp emulator/previous/machine/state.cpp core/next/next_images.cpp core/text/any_case.cpp
emulator/previous/machine/state_threads_test.sanitizers := thread
emulator/previous/machine/blank_disks_test.sources := emulator/previous/machine/blank_disks_test.cpp emulator/previous/machine/blank_disks.cpp emulator/previous/machine/machine_rules.cpp core/next/next_blanks.cpp core/next/next_folder.cpp core/storage/open_file.cpp core/text/any_case.cpp core/text/text_line.cpp
emulator/previous/machine/card_folders_test.sources := emulator/previous/machine/card_folders_test.cpp emulator/previous/machine/card_folders.cpp emulator/previous/machine/machine_rules.cpp core/next/next_folder.cpp core/next/next_images.cpp core/text/any_case.cpp core/text/copy_text.cpp core/text/text_line.cpp
emulator/previous/machine/machine_test.sources := emulator/previous/machine/machine_test.cpp emulator/previous/machine/machine_rules.cpp core/next/next_folder.cpp core/text/any_case.cpp core/text/text_line.cpp
emulator/previous/machine/next_ram_test.sources := emulator/previous/machine/next_ram_test.cpp emulator/previous/machine/next_ram.cpp
emulator/previous/machine/next_settings_test.sources := emulator/previous/machine/next_settings_test.cpp emulator/previous/machine/next_settings.cpp emulator/previous/machine/rom_settings.cpp emulator/previous/machine/card_folders.cpp emulator/previous/machine/machine_rules.cpp core/next/next_choices.cpp core/next/next_folder.cpp core/next/next_images.cpp core/text/any_case.cpp core/text/copy_text.cpp core/text/text_line.cpp
emulator/previous/machine/shown_screen_test.sources := emulator/previous/machine/shown_screen_test.cpp emulator/previous/machine/shown_screen.cpp core/picture/find_part.cpp
emulator/previous/machine/start_disk_test.sources := emulator/previous/machine/start_disk_test.cpp emulator/previous/machine/start_disk.cpp
emulator/previous/machine/second_picture_test.sources := emulator/previous/machine/second_picture_test.cpp
emulator/previous/machine/disk_tally_test.sources := emulator/previous/machine/disk_tally_test.cpp emulator/previous/machine/disk_tally.cpp
emulator/previous/machine/gap_tally_test.sources := emulator/previous/machine/gap_tally_test.cpp

# The settings' test builds next_settings.cpp and rom_settings.cpp, which
# include Previous's configuration.h and its drives' headers, as
# emulator/previous/host/module.mk gives its test Previous's headers.
emulator/previous/machine/next_settings_test.flags = -isystem third_party/previous/src/includes -isystem $(PRVSLY_PREVIOUS_INCLUDE)
emulator/previous/machine/requests_test.sources := emulator/previous/machine/requests_test.cpp emulator/previous/machine/requests.cpp core/next/next_folder.cpp core/next/next_images.cpp core/next/next_shutdown.cpp core/text/any_case.cpp core/text/copy_text.cpp core/text/text_line.cpp
emulator/previous/machine/requests_test.flags = -isystem third_party/previous/src/includes -isystem $(PRVSLY_PREVIOUS_INCLUDE)
emulator/previous/machine/settings_publication_test.sources := emulator/previous/machine/settings_publication_test.cpp emulator/previous/machine/settings_publication.cpp core/next/next_images.cpp core/text/any_case.cpp
emulator/previous/machine/settings_publication_test.flags := -isystem third_party/previous/src/includes -isystem third_party/previous/src/dimension -isystem third_party/previous/src/cpu -isystem third_party/previous/src/softfloat -isystem third_party/previous/src/debug -isystem emulator/previous/dimension -isystem emulator/previous/host/include

# The requests' test again with ThreadSanitizer, for its requests posted on
# one thread while another takes them up. Both builds come from one file,
# which the dependency gate (scripts/gates/depends.py) reads here as the
# test's source.
ifdef HOST_TESTS
CUSTOM_TESTS += emulator/previous/machine/requests_threads_test
emulator/previous/machine/requests_threads_test.sources := emulator/previous/machine/requests_test.cpp
$(OUT)/emulator/previous/machine/requests_threads_test: $(emulator/previous/machine/requests_test.sources) \
    $(wildcard core/concurrency/*.hpp emulator/previous/machine/*.hpp emulator/previous/machine/*.h)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(THREAD_SANITIZER_FLAGS) $(emulator/previous/machine/requests_test.flags) -o $@ \
		$(emulator/previous/machine/requests_test.sources)
endif

# The 68040's instruction fetch matches the transparent translation registers
# as the registers give it, after every write of one by MOVEC
# (patches/previous/mmu_ttr_table.diff). cpummu.c is C, so its test is a
# custom rule, as scsi.c's (emulator/previous/host/module.mk): a copy of
# cpummu.c and cpummu.h with the patches that change them applied, as the
# build applies them (scripts/build/previous_patches.mk), compiled with
# Previous's own flags (scripts/build/previous_flags.mk) and function
# sections. Dead stripping leaves out what neither the fetches nor the table
# walk reach.
ifdef HOST_TESTS
MMU_FETCH_TEST_FILES := cpu/cpummu.c cpu/cpummu.h
MMU_FETCH_TEST_PATCHES := $(sort $(foreach file,$(MMU_FETCH_TEST_FILES),$(call prvsly_patches_changing,$(file))))
MMU_FETCH_TEST_COPY := $(OUT)/emulator/previous/machine/cpummu
MMU_FETCH_TEST_C := $(MMU_FETCH_TEST_COPY)/src/cpu/cpummu.c
MMU_FETCH_TEST_FLAGS := $(PREVIOUS_CFLAGS) -ffunction-sections -fdata-sections -include $(PRVSLY_PREVIOUS_PREFIX) \
                        -I $(MMU_FETCH_TEST_COPY)/src/cpu $(PREVIOUS_SOURCE_INCLUDES) -iquote .
MMU_FETCH_TEST_OBJECTS := $(OUT)/emulator/previous/machine/cpummu.o $(OUT)/emulator/previous/machine/mmu_fetch_test_stubs.o
CUSTOM_TESTS += emulator/previous/machine/mmu_fetch_test
emulator/previous/machine/mmu_fetch_test.sources := emulator/previous/machine/mmu_fetch_test.cpp

$(MMU_FETCH_TEST_C): $(call prvsly_patched_copy_inputs,$(MMU_FETCH_TEST_COPY),$(MMU_FETCH_TEST_FILES),$(MMU_FETCH_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(MMU_FETCH_TEST_COPY),$(MMU_FETCH_TEST_FILES),$(MMU_FETCH_TEST_PATCHES))

$(OUT)/emulator/previous/machine/cpummu.o: $(MMU_FETCH_TEST_C) $(PRVSLY_PREVIOUS_PREFIX) emulator/previous/machine/module.mk
	@mkdir -p $(dir $@)
	$(CC) $(MMU_FETCH_TEST_FLAGS) -c -o $@ $(MMU_FETCH_TEST_C)

$(OUT)/emulator/previous/machine/mmu_fetch_test_stubs.o: emulator/previous/machine/mmu_fetch_test_stubs.c \
                                                        emulator/previous/machine/mmu_fetch_test.h $(MMU_FETCH_TEST_C) \
                                                        $(PRVSLY_PREVIOUS_PREFIX)
	@mkdir -p $(dir $@)
	$(CC) $(MMU_FETCH_TEST_FLAGS) -c -o $@ $<

$(OUT)/emulator/previous/machine/mmu_fetch_test: emulator/previous/machine/mmu_fetch_test.cpp \
                                                emulator/previous/machine/mmu_fetch_test.h $(MMU_FETCH_TEST_OBJECTS) \
                                                core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(PRVSLY_DEAD_STRIP) -o $@ $< $(MMU_FETCH_TEST_OBJECTS)
endif
