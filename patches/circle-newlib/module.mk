# patches/circle-newlib: Changes to circle-newlib and their host tests.

MODULES += patches/circle-newlib
patches/circle-newlib.interface :=
patches/circle-newlib.sources :=
patches/circle-newlib.depends :=
patches/circle-newlib.test_depends := core/testing
patches/circle-newlib.tests :=

ifdef HOST_TESTS
CIRCLE_NEWLIB_SOURCES := third_party/circle-stdlib/libs/circle-newlib
CIRCLE_NEWLIB_COPY := $(OUT)/patches/circle-newlib/circle-newlib
CIRCLE_NEWLIB_PATCHES := $(sort $(wildcard patches/circle-newlib/*.diff))
CIRCLE_NEWLIB_TEST_OBJECTS := $(OUT)/patches/circle-newlib/io.o $(OUT)/patches/circle-newlib/filetable.o
CIRCLE_NEWLIB_FATFS_OBJECTS := $(OUT)/patches/circle/ff.o $(OUT)/patches/circle/ffunicode.o
# The host's off_t has the same 64-bit width as newlib's _off_t on AArch64.
CIRCLE_NEWLIB_TEST_FLAGS = -Ipatches/circle-newlib/stubs -Ipatches/circle/stubs \
                           -isystem $(CIRCLE_NEWLIB_COPY)/libgloss/circle \
                           -isystem third_party/circle-stdlib/include \
                           -isystem $(CIRCLE_NEWLIB_COPY)/host-include \
                           -isystem $(CIRCLE_COPY)/addon/fatfs -isystem $(CIRCLE_COPY)/addon \
                           -D_off_t=off_t -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3 \
                           $(addprefix -D,$(PRVSLY_CIRCLE_OPTIONS))
CIRCLE_NEWLIB_TEST_HEADERS := $(wildcard patches/circle-newlib/stubs/*.h patches/circle-newlib/stubs/*.hpp) \
                              $(wildcard patches/circle-newlib/stubs/circle/*.h patches/circle-newlib/stubs/circle/*.hpp) \
                              $(wildcard patches/circle-newlib/stubs/circle/*/*.h patches/circle-newlib/stubs/circle/*/*.hpp)
CUSTOM_TESTS += patches/circle-newlib/lseek_64bit_test

$(CIRCLE_NEWLIB_COPY)/.patched: $(CIRCLE_NEWLIB_PATCHES)
	@rm -rf $(CIRCLE_NEWLIB_COPY) && mkdir -p $(CIRCLE_NEWLIB_COPY)
	@git -C $(CIRCLE_NEWLIB_SOURCES) archive HEAD libgloss/circle | tar -x -C $(CIRCLE_NEWLIB_COPY)
	@mkdir -p $(CIRCLE_NEWLIB_COPY)/host-include/sys
	@cp $(CIRCLE_NEWLIB_SOURCES)/newlib/libc/sys/circle/sys/dirent.h $(CIRCLE_NEWLIB_COPY)/host-include/sys/
	@for patch in $(CIRCLE_NEWLIB_PATCHES); do patch -s -p1 -d $(CIRCLE_NEWLIB_COPY) < $$patch || exit 1; done
	@touch $@

$(CIRCLE_NEWLIB_TEST_OBJECTS): $(OUT)/patches/circle-newlib/%.o: $(CIRCLE_NEWLIB_COPY)/.patched \
    $(OUT)/patches/circle/circle/.patched $(CIRCLE_NEWLIB_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_NEWLIB_TEST_FLAGS) -Wall -c -o $@ \
		$(CIRCLE_NEWLIB_COPY)/libgloss/circle/$*.cpp

$(OUT)/patches/circle-newlib/lseek_64bit_test: patches/circle-newlib/lseek_64bit_test.cpp \
    $(CIRCLE_NEWLIB_TEST_OBJECTS) $(CIRCLE_NEWLIB_FATFS_OBJECTS) core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< \
		$(CIRCLE_NEWLIB_TEST_OBJECTS) $(CIRCLE_NEWLIB_FATFS_OBJECTS)
endif
