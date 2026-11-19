# tests/circle: Host tests for Circle's integrated changes, and for the first pushes of its interrupt stub, which a test build's profiler reads.

MODULES += tests/circle
tests/circle.interface :=
tests/circle.sources :=
# The checks of core/testing, which the tests and the connection driver they
# share (tcp_connection.hpp) report through.
tests/circle.depends := core/testing
tests/circle.test_depends :=
tests/circle.tests :=

# The tests build Circle's include/, lib/ and addon/fatfs/ from the pinned
# integration into a copy of their own, with the board's options
# (scripts/build/circle_options.mk). Stand-ins for Circle's spin lock,
# logger and cache line length (stubs/circle/) come before Circle's headers,
# which count as a system's so that the bar holds the tests and not Circle.
# Circle's own files build with Circle's warnings (-Wall), and every warning
# stops the build (-Werror); FatFs's are C. Only the host tests
# (scripts/build/host_tests.mk) define the rules.
ifdef HOST_TESTS
include scripts/build/circle_options.mk
CIRCLE_SOURCES := third_party/circle-stdlib/libs/circle
# The Circle commit the tests build: `HEAD`, the pinned integration, by
# default. `tests/circle/red_run.py` sets it, and `CIRCLE_SOURCES` with it, to
# build a test from the commit before the change it tests.
CIRCLE_REVISION := HEAD
CIRCLE_COPY := $(OUT)/tests/circle/circle
# The board's options as defines, without FATFS_READ_AHEAD: only the
# read-ahead's build of diskio.cpp and its test are given that one
# (CIRCLE_DISKIO_FLAGS), so the build without it stays without it.
CIRCLE_OPTION_DEFINES := $(addprefix -D,$(filter-out FATFS_READ_AHEAD,$(PRVSLY_CIRCLE_OPTIONS)))
CIRCLE_TEST_FLAGS := -Itests/circle/stubs -isystem $(CIRCLE_COPY)/include -isystem $(CIRCLE_COPY)/addon/fatfs \
                     -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3 $(CIRCLE_OPTION_DEFINES)
# The stand-ins of stubs/circle/ and its folders, which every build with
# CIRCLE_TEST_FLAGS may read and therefore depends on, so a changed stand-in
# rebuilds every object and test that reads it.
CIRCLE_STUB_HEADERS := $(wildcard tests/circle/stubs/circle/*.h tests/circle/stubs/circle/*/*.h)
# The stand-in of Circle's heap (heap_stubs/circle/memory.h), for the builds
# whose Circle code takes memory from CMemorySystem: the task test's, the
# read-ahead tests' and the background task test of
# boards/raspberry-pi/kernel/module.mk, which names the folder itself. It
# comes before Circle's headers, and each such test defines the heap's
# functions itself.
CIRCLE_HEAP_STUB_FLAGS := -Itests/circle/heap_stubs
CIRCLE_HEAP_STUB_HEADERS := $(wildcard tests/circle/heap_stubs/circle/*.h)
CIRCLE_FATFS_OBJECTS := $(OUT)/tests/circle/ff.o $(OUT)/tests/circle/ffunicode.o
# What a build of a Circle commit other than the pinned integration may add to
# Circle's warnings, such as -Wno-deprecated-volatile for a review branch on
# develop, which lacks the integration's C++20 fixes. tests/circle/red_run.py
# passes it when asked to; the gate never sets it.
CIRCLE_EXTRA_WARNINGS :=
# The warnings Circle's own files build with: Circle's -Wall, each one an error.
CIRCLE_WARNINGS := -Wall -Werror $(CIRCLE_EXTRA_WARNINGS)
CUSTOM_TESTS += tests/circle/timer_2038_ntp_era_test tests/circle/timer_counter_wrap_test tests/circle/heap_large_blocks_test tests/circle/fatfs_read_ahead_test tests/circle/fatfs_cluster_map_test tests/circle/usb_bolt_rollover_test tests/circle/socket_listen_table_test tests/circle/socket_send_yield_test tests/circle/dhcp_domain_name_test tests/circle/tcp_repeated_syn_test tests/circle/tcp_reset_timer_test tests/circle/tcp_handle_ownership_test tests/circle/tcp_time_wait_room_test tests/circle/tcp_half_open_test tests/circle/tcp_segment_map_test tests/circle/tcp_handle_rule_test tests/circle/tcp_listen_again_test tests/circle/tcp_handshake_ack_test tests/circle/tcp_timeout_in_task_test tests/circle/tcp_accept_established_test tests/circle/httpd_worker_count_test tests/circle/cputhrottle_fan_pin_test tests/circle/property_tags_two_cores_test

# The clock tests use Circle's real timer.h, not the monotonic timer stub
# used by the TCP tests. The other stand-ins provide only what timer.cpp
# and ntpclient.cpp need on the host. The flags of a build for the Raspberry
# Pi model $(1): RASPPI=1 keeps Arm-specific timer instructions out of the
# host build without changing the calendar code, and the counter tests build
# for model 5.
circle_clock_test_flags = -Itests/circle/clock_stubs -isystem $(CIRCLE_COPY)/include -isystem $(CIRCLE_COPY)/addon/fatfs \
                          -DAARCH=64 -DRASPPI=$(1) -DSTDLIB_SUPPORT=3 $(CIRCLE_OPTION_DEFINES)
CIRCLE_CLOCK_TEST_FLAGS := $(call circle_clock_test_flags,1)
CIRCLE_CLOCK_TEST_HEADERS := $(wildcard tests/circle/clock_stubs/circle/*.h tests/circle/clock_stubs/circle/*/*.h \
                                        tests/circle/clock_stubs/circle/*/*/*.h)
CIRCLE_CLOCK_LDFLAGS := -Wl,--gc-sections
ifeq ($(shell uname),Darwin)
CIRCLE_CLOCK_LDFLAGS := -Wl,-dead_strip
endif
# timer.cpp increments volatile counters in its IRQ path, which C++20
# deprecates. That existing code is outside this patch.
CIRCLE_CLOCK_WARNINGS := $(CIRCLE_WARNINGS) -Wno-deprecated-volatile

# What Circle's assert() calls on the host: a stand-in for the function
# Circle's kernel defines (stubs/assertion_failed.cpp), which the Circle tests
# link.
CIRCLE_ASSERT_OBJECT := $(OUT)/tests/circle/assertion_failed.o

$(CIRCLE_ASSERT_OBJECT): tests/circle/stubs/assertion_failed.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) -c -o $@ $<

# What Circle's CNetBuffer::Dump() and its heap allocator call on the host:
# stand-ins for the functions Circle's lib/debug.cpp defines
# (stubs/debug.cpp), which every test with Circle's TCP objects or its heap
# allocator links. They take Circle's types, so they build with its headers.
CIRCLE_DEBUG_OBJECT := $(OUT)/tests/circle/debug.o

$(CIRCLE_DEBUG_OBJECT): tests/circle/stubs/debug.cpp $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -c -o $@ $<

# The copy depends on this file and the Circle revision it is made from.
$(OUT)/tests/circle/circle-revision: FORCE
	@mkdir -p $(dir $@)
	@git -C $(CIRCLE_SOURCES) rev-parse $(CIRCLE_REVISION) > $@.new
	@cmp -s $@.new $@ && rm -f $@.new || mv $@.new $@

$(CIRCLE_COPY)/.copied: $(OUT)/tests/circle/circle-revision tests/circle/module.mk
	@rm -rf $(CIRCLE_COPY) && mkdir -p $(CIRCLE_COPY)
	@git -C $(CIRCLE_SOURCES) archive $(CIRCLE_REVISION) include lib addon/fatfs | tar -x -C $(CIRCLE_COPY)
	@touch $@

# The heap tests run Circle's real lib/heapallocator.cpp twice: as Circle
# builds it by default, with its assert() checks, and with NDEBUG, where a
# check the allocator makes in every build is the only one left. Both builds
# of the test come from one file, which the dependency gate
# (scripts/gates/depends.py) reads here as the second one's source.
CUSTOM_TESTS += tests/circle/heap_large_blocks_ndebug_test
tests/circle/heap_large_blocks_ndebug_test.sources := tests/circle/heap_large_blocks_test.cpp
CIRCLE_HEAP_FLAGS :=
$(OUT)/tests/circle/heapallocator-ndebug.o $(OUT)/tests/circle/heap_large_blocks_ndebug_test: CIRCLE_HEAP_FLAGS := -DNDEBUG

$(OUT)/tests/circle/heapallocator.o $(OUT)/tests/circle/heapallocator-ndebug.o: $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) $(CIRCLE_HEAP_FLAGS) \
		-c -o $@ $(CIRCLE_COPY)/lib/heapallocator.cpp

$(OUT)/tests/circle/heap_large_blocks_test: $(OUT)/tests/circle/heapallocator.o
$(OUT)/tests/circle/heap_large_blocks_ndebug_test: $(OUT)/tests/circle/heapallocator-ndebug.o
$(OUT)/tests/circle/heap_large_blocks_test $(OUT)/tests/circle/heap_large_blocks_ndebug_test: \
    $(tests/circle/heap_large_blocks_ndebug_test.sources) $(CIRCLE_ASSERT_OBJECT) $(CIRCLE_DEBUG_OBJECT) \
    core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_HEAP_FLAGS) -o $@ $< $(filter %.o,$^)

# The read-ahead tests run Circle's real addon/fatfs/diskio.cpp against a card
# of the test's own, which they register with Circle's device name service.
# diskio.cpp and the test build once with the read-ahead (FATFS_READ_AHEAD)
# and once without; the devices of lib/ build with the rules of the TCP
# objects.
CUSTOM_TESTS += tests/circle/fatfs_read_ahead_off_test
CIRCLE_DISKIO_OBJECTS := $(addprefix $(OUT)/tests/circle/tcp/lib/,device.o devicenameservice.o ptrlist.o string.o) \
                         $(CIRCLE_ASSERT_OBJECT)
# The read-ahead's define, which only its build of diskio.cpp and its test
# are given, whether the board's options hold it or not.
CIRCLE_DISKIO_FLAGS :=
$(OUT)/tests/circle/fatfs/diskio_read_ahead.o $(OUT)/tests/circle/fatfs_read_ahead_test: \
    CIRCLE_DISKIO_FLAGS := -DFATFS_READ_AHEAD

$(OUT)/tests/circle/fatfs/diskio.o $(OUT)/tests/circle/fatfs/diskio_read_ahead.o: \
    $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS) $(CIRCLE_HEAP_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_HEAP_STUB_FLAGS) $(CIRCLE_TEST_FLAGS) \
		$(CIRCLE_WARNINGS) $(CIRCLE_DISKIO_FLAGS) -c -o $@ $(CIRCLE_COPY)/addon/fatfs/diskio.cpp

$(OUT)/tests/circle/fatfs_read_ahead_test: $(OUT)/tests/circle/fatfs/diskio_read_ahead.o
$(OUT)/tests/circle/fatfs_read_ahead_off_test: $(OUT)/tests/circle/fatfs/diskio.o
# Both builds of the test come from one file, which the dependency gate
# (scripts/gates/depends.py) reads here as the test's source.
tests/circle/fatfs_read_ahead_off_test.sources := tests/circle/fatfs_read_ahead_test.cpp
$(OUT)/tests/circle/fatfs_read_ahead_test $(OUT)/tests/circle/fatfs_read_ahead_off_test: \
    $(tests/circle/fatfs_read_ahead_off_test.sources) $(CIRCLE_DISKIO_OBJECTS) core/testing/check.hpp $(CIRCLE_STUB_HEADERS) \
    $(CIRCLE_HEAP_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_HEAP_STUB_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_DISKIO_FLAGS) \
		-o $@ $< $(filter %.o,$^)

$(CIRCLE_FATFS_OBJECTS): $(OUT)/tests/circle/%.o: $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CC) -O1 -g $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/addon/fatfs/$*.c

$(OUT)/tests/circle/fatfs_cluster_map_test: tests/circle/fatfs_cluster_map_test.cpp $(CIRCLE_FATFS_OBJECTS) \
                                              core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_FATFS_OBJECTS)

# The keyboard test runs Circle's real USB keyboard drivers against the
# stand-ins of tests/circle/usb_stubs/, which come before the other stubs.
CIRCLE_USB_FLAGS := -Itests/circle/usb_stubs $(CIRCLE_TEST_FLAGS)
CIRCLE_USB_OBJECTS := $(OUT)/tests/circle/usb/usbkeyboard.o $(OUT)/tests/circle/usb/usbkeyboardbolt.o $(OUT)/tests/circle/usb/usbkeyboard8bitdo.o \
                      $(CIRCLE_ASSERT_OBJECT)

$(OUT)/tests/circle/usb/%.o: $(CIRCLE_COPY)/.copied $(wildcard tests/circle/usb_stubs/circle/*.h) \
                               $(wildcard tests/circle/usb_stubs/circle/*/*.h) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_USB_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/usb/$*.cpp

$(OUT)/tests/circle/usb_bolt_rollover_test: tests/circle/usb_bolt_rollover_test.cpp $(CIRCLE_USB_OBJECTS) \
                                            core/testing/check.hpp $(wildcard tests/circle/usb_stubs/circle/*.h) \
                                            $(wildcard tests/circle/usb_stubs/circle/*/*.h) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_USB_FLAGS) -o $@ $< $(CIRCLE_USB_OBJECTS)

# The CPU throttle test runs Circle's real lib/cputhrottle.cpp, built for the
# Raspberry Pi 5, against the stand-ins of tests/circle/throttle_stubs/, which
# come before the other stubs. The test itself answers for the firmware.
CIRCLE_THROTTLE_FLAGS := -Itests/circle/throttle_stubs $(CIRCLE_TEST_FLAGS)
CIRCLE_THROTTLE_HEADERS := $(wildcard tests/circle/throttle_stubs/circle/*.h)
CIRCLE_THROTTLE_OBJECTS := $(OUT)/tests/circle/cputhrottle.o $(CIRCLE_ASSERT_OBJECT)

$(OUT)/tests/circle/cputhrottle.o: $(CIRCLE_COPY)/.copied $(CIRCLE_THROTTLE_HEADERS) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_THROTTLE_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/cputhrottle.cpp

$(OUT)/tests/circle/cputhrottle_fan_pin_test: tests/circle/cputhrottle_fan_pin_test.cpp $(CIRCLE_THROTTLE_OBJECTS) \
                                              $(CIRCLE_THROTTLE_HEADERS) core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_THROTTLE_FLAGS) -o $@ $< $(CIRCLE_THROTTLE_OBJECTS)

# The property tag test runs Circle's real lib/bcmpropertytags.cpp from
# threads that stand for cores, with the coherent page of
# tests/circle/property_stubs/, which comes before the other stubs. The test
# itself answers for the firmware. It links the stand-in of Circle's stack
# trace, which the property tags log after a call they refuse.
CIRCLE_PROPERTY_FLAGS := -Itests/circle/property_stubs $(CIRCLE_TEST_FLAGS)
CIRCLE_PROPERTY_HEADERS := $(wildcard tests/circle/property_stubs/circle/*.h)
CIRCLE_PROPERTY_OBJECTS := $(OUT)/tests/circle/bcmpropertytags.o $(CIRCLE_ASSERT_OBJECT) $(CIRCLE_DEBUG_OBJECT)

$(OUT)/tests/circle/bcmpropertytags.o: $(CIRCLE_COPY)/.copied $(CIRCLE_PROPERTY_HEADERS) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_PROPERTY_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/bcmpropertytags.cpp

$(OUT)/tests/circle/property_tags_two_cores_test: tests/circle/property_tags_two_cores_test.cpp $(CIRCLE_PROPERTY_OBJECTS) \
                                                  $(CIRCLE_PROPERTY_HEADERS) core/testing/check.hpp $(CIRCLE_STUB_HEADERS) \
                                                  tests/circle/call_site.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_PROPERTY_FLAGS) -o $@ $< $(CIRCLE_PROPERTY_OBJECTS)

# The memory size test runs Circle's real lib/memory64.cpp and its memory.h,
# built for the Raspberry Pi 5 with the boards' options, against the
# stand-ins of tests/circle/memory_stubs/, which come before the other stubs.
# memory64.cpp sets the MMU's registers with AArch64 instructions, so the
# test builds only on an AArch64 host; there it runs without the MMU, and
# nothing of that code runs.
CIRCLE_MEMORY_FLAGS := -Itests/circle/memory_stubs $(CIRCLE_TEST_FLAGS)
CIRCLE_MEMORY_HEADERS := $(wildcard tests/circle/memory_stubs/circle/*.h)
CIRCLE_MEMORY_OBJECTS := $(OUT)/tests/circle/memory64.o $(CIRCLE_ASSERT_OBJECT)
ifneq ($(filter arm64 aarch64,$(shell uname -m)),)
CUSTOM_TESTS += tests/circle/memory_sizes_test
endif

$(OUT)/tests/circle/memory64.o: $(CIRCLE_COPY)/.copied $(CIRCLE_MEMORY_HEADERS) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_MEMORY_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/memory64.cpp

$(OUT)/tests/circle/memory_sizes_test: tests/circle/memory_sizes_test.cpp $(CIRCLE_MEMORY_OBJECTS) \
                                       $(CIRCLE_MEMORY_HEADERS) core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_MEMORY_FLAGS) -o $@ $< $(CIRCLE_MEMORY_OBJECTS)

# The scheduler test runs Circle's real scheduler, events, mutex, semaphore
# and task from threads that each stand for a core, under ThreadSanitizer,
# which reports a secondary core that touches a task while core 0 switches
# them. It builds with tests/circle/sched_stubs/ before Circle's headers: that
# folder holds the stand-ins the test needs and passes the shared ones on,
# because the shared folder's stand-in for CSynchronizationEvent would take
# the place of Circle's own, which the test runs. The heap's stand-in
# (tests/circle/heap_stubs/) is for task.cpp, whose checked constructor takes
# a stack from it. Every object the test links is built for it, as
# ThreadSanitizer needs.
#
# The test builds twice from one file: with Circle's assert() checks, as
# Circle builds by default, into sched/, and with NDEBUG into sched-ndebug/,
# where a check Circle makes in every build is the only one left. The
# dependency gate (scripts/gates/depends.py) reads the file here as the second
# build's source.
CUSTOM_TESTS += tests/circle/scheduler_secondary_core_test tests/circle/scheduler_secondary_core_ndebug_test
tests/circle/scheduler_secondary_core_ndebug_test.sources := tests/circle/scheduler_secondary_core_test.cpp
CIRCLE_SCHED_FLAGS := -Itests/circle/sched_stubs $(CIRCLE_HEAP_STUB_FLAGS) -isystem $(CIRCLE_COPY)/include \
                      -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3 $(CIRCLE_OPTION_DEFINES)
CIRCLE_SCHED_HEADERS := $(wildcard tests/circle/sched_stubs/circle/*.h tests/circle/stubs/circle/*.h) \
                        $(CIRCLE_HEAP_STUB_HEADERS)
# Circle's files of lib/sched/ the test runs, and the objects of a build in
# the folder $(1).
CIRCLE_SCHED_NAMES := scheduler synchronizationevent mutex semaphore task
CIRCLE_SCHED_LIB_FOR = $(addprefix $(OUT)/tests/circle/$(1)/,$(addsuffix .o,$(CIRCLE_SCHED_NAMES)))
CIRCLE_SCHED_LIB_OBJECTS := $(call CIRCLE_SCHED_LIB_FOR,sched) $(call CIRCLE_SCHED_LIB_FOR,sched-ndebug)
CIRCLE_SCHED_STRING_OBJECTS := $(OUT)/tests/circle/sched/string.o $(OUT)/tests/circle/sched-ndebug/string.o
# The define of the build with NDEBUG, which only that build's objects and
# test are given.
CIRCLE_SCHED_NDEBUG :=
$(OUT)/tests/circle/sched-ndebug/%.o $(OUT)/tests/circle/scheduler_secondary_core_ndebug_test: \
    CIRCLE_SCHED_NDEBUG := -DNDEBUG

$(CIRCLE_SCHED_LIB_OBJECTS): $(OUT)/tests/circle/%.o: $(CIRCLE_COPY)/.copied $(CIRCLE_SCHED_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -g $(PRVSLY_CXX_STANDARD) $(THREAD_SANITIZER_FLAGS) $(CIRCLE_SCHED_FLAGS) $(CIRCLE_WARNINGS) $(CIRCLE_SCHED_NDEBUG) \
		-c -o $@ $(CIRCLE_COPY)/lib/sched/$(notdir $*).cpp

$(CIRCLE_SCHED_STRING_OBJECTS): $(CIRCLE_COPY)/.copied $(CIRCLE_SCHED_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -g $(PRVSLY_CXX_STANDARD) $(THREAD_SANITIZER_FLAGS) $(CIRCLE_SCHED_FLAGS) $(CIRCLE_WARNINGS) $(CIRCLE_SCHED_NDEBUG) \
		-c -o $@ $(CIRCLE_COPY)/lib/string.cpp

$(OUT)/tests/circle/sched/assertion_failed.o: tests/circle/stubs/assertion_failed.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(THREAD_SANITIZER_FLAGS) -c -o $@ $<

$(OUT)/tests/circle/scheduler_secondary_core_test: $(call CIRCLE_SCHED_LIB_FOR,sched) $(OUT)/tests/circle/sched/string.o
$(OUT)/tests/circle/scheduler_secondary_core_ndebug_test: $(call CIRCLE_SCHED_LIB_FOR,sched-ndebug) \
    $(OUT)/tests/circle/sched-ndebug/string.o
$(OUT)/tests/circle/scheduler_secondary_core_test $(OUT)/tests/circle/scheduler_secondary_core_ndebug_test: \
    $(tests/circle/scheduler_secondary_core_ndebug_test.sources) $(OUT)/tests/circle/sched/assertion_failed.o \
    $(CIRCLE_SCHED_HEADERS) core/testing/check.hpp tests/circle/call_site.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(THREAD_SANITIZER_FLAGS) $(CIRCLE_SCHED_FLAGS) $(CIRCLE_SCHED_NDEBUG) -o $@ $< $(filter %.o,$^)

# The Pi 5 Ethernet test runs Circle's real lib/macb.cpp against a stand-in of
# its controller in the test, which every register access reaches through
# tests/circle/macb_stubs/. Those stand-ins come first, then the GPIO pin of
# tests/circle/throttle_stubs/, which the driver resets its PHY with, then the
# other stubs. The MAC address and its string build with the rules of the TCP
# objects.
CUSTOM_TESTS += tests/circle/macb_tx_ring_test
CIRCLE_MACB_FLAGS := -Itests/circle/macb_stubs -Itests/circle/throttle_stubs $(CIRCLE_TEST_FLAGS)
CIRCLE_MACB_HEADERS := $(wildcard tests/circle/macb_stubs/circle/*.h) $(CIRCLE_THROTTLE_HEADERS)
CIRCLE_MACB_OBJECTS := $(OUT)/tests/circle/macb.o $(addprefix $(OUT)/tests/circle/tcp/lib/,macaddress.o string.o) \
                       $(CIRCLE_ASSERT_OBJECT)

$(OUT)/tests/circle/macb.o: $(CIRCLE_COPY)/.copied $(CIRCLE_MACB_HEADERS) $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_MACB_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/macb.cpp

$(OUT)/tests/circle/macb_tx_ring_test: tests/circle/macb_tx_ring_test.cpp $(CIRCLE_MACB_OBJECTS) \
                                       $(CIRCLE_MACB_HEADERS) core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_MACB_FLAGS) -o $@ $< $(CIRCLE_MACB_OBJECTS)

# socket.cpp of a Circle commit whose Accept() picks the connection with the
# lowest handle defines INT_MAX for itself, because no header of Circle's own
# build does. The host's headers define it too, to the same value, and the
# compiler reports the second definition. tests/circle/red_run.py builds such
# commits.
$(OUT)/tests/circle/socket.o: CIRCLE_WARNINGS += -Wno-macro-redefined

$(OUT)/tests/circle/socket.o: $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/net/socket.cpp

# The DHCP test runs Circle's DHCP client and network configuration against a
# fake socket in the test, and builds them with the rules of the TCP objects.
CIRCLE_DHCP_OBJECTS := $(addprefix $(OUT)/tests/circle/tcp/net/,dhcpclient.o netconfig.o ipaddress.o) \
                       $(addprefix $(OUT)/tests/circle/tcp/lib/,macaddress.o string.o) $(CIRCLE_ASSERT_OBJECT)
# dhcpclient.cpp sizes one buffer at run time, a GNU extension that Circle's
# GCC accepts under -Wall and that clang's -Wall reports.
$(OUT)/tests/circle/tcp/net/dhcpclient.o: CIRCLE_WARNINGS += -Wno-vla-cxx-extension

$(OUT)/tests/circle/dhcp_domain_name_test: tests/circle/dhcp_domain_name_test.cpp $(CIRCLE_DHCP_OBJECTS) \
                                              core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_DHCP_OBJECTS)

# The HTTP daemon test runs Circle's CHTTPDaemon against a socket and tasks of
# its own, and builds the daemon with the rules of the TCP objects.
CIRCLE_HTTPD_OBJECTS := $(addprefix $(OUT)/tests/circle/tcp/net/,httpdaemon.o ipaddress.o) \
                        $(OUT)/tests/circle/tcp/lib/string.o $(CIRCLE_ASSERT_OBJECT)

$(OUT)/tests/circle/httpd_worker_count_test: tests/circle/httpd_worker_count_test.cpp $(CIRCLE_HTTPD_OBJECTS) \
                                               core/testing/check.hpp $(CIRCLE_STUB_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_HTTPD_OBJECTS)

# The TCP tests run Circle's transport layer and TCP connections, with the
# packets of a fake network layer (stubs/circle/net/networklayer.h), which
# tests/circle/tcp_wire.hpp puts on the wire and reads back. The objects build
# twice: as Circle builds by default, with its assert() checks, and with
# NDEBUG, for the test that shows a broken rule is reported without them.
CIRCLE_TCP_NET_NAMES := transportlayer tcpconnection udpconnection netconnection netbuffer netbufferqueue netqueue \
                        reassemblyqueue retranstimeoutcalc ipaddress checksumcalculator netconfig tcprejector
CIRCLE_TCP_LIB_NAMES := ptrarray ptrlist string
# The TCP objects of one build, below one folder of $(OUT)/tests/circle/.
circle_tcp_objects = $(addprefix $(OUT)/tests/circle/$(1)/net/,$(addsuffix .o,$(CIRCLE_TCP_NET_NAMES))) \
                     $(addprefix $(OUT)/tests/circle/$(1)/lib/,$(addsuffix .o,$(CIRCLE_TCP_LIB_NAMES))) \
                     $(CIRCLE_ASSERT_OBJECT) $(CIRCLE_DEBUG_OBJECT)
CIRCLE_TCP_OBJECTS := $(call circle_tcp_objects,tcp)
CIRCLE_TCP_NDEBUG_OBJECTS := $(call circle_tcp_objects,tcp-ndebug)

# The rules of one build of the TCP objects: $(1) the folder below
# $(OUT)/tests/circle/, $(2) what the build adds to the compiler's flags. The
# sources of lib/net/ and of lib/ get one rule each, as make runs a pattern
# rule with two targets once for both.
define circle_tcp_build
$(OUT)/tests/circle/$(1)/net/%.o: $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $$(dir $$@)
	$$(CXX) -O1 -g $$(PRVSLY_CXX_STANDARD) $$(PRVSLY_SANITIZER_FLAGS) $$(CIRCLE_TEST_FLAGS) $$(CIRCLE_WARNINGS) $(2) -c -o $$@ $$(CIRCLE_COPY)/lib/net/$$*.cpp

$(OUT)/tests/circle/$(1)/lib/%.o: $(CIRCLE_COPY)/.copied $(CIRCLE_STUB_HEADERS)
	@mkdir -p $$(dir $$@)
	$$(CXX) -O1 -g $$(PRVSLY_CXX_STANDARD) $$(PRVSLY_SANITIZER_FLAGS) $$(CIRCLE_TEST_FLAGS) $$(CIRCLE_WARNINGS) $(2) -c -o $$@ $$(CIRCLE_COPY)/lib/$$*.cpp
endef
$(eval $(call circle_tcp_build,tcp,))
$(eval $(call circle_tcp_build,tcp-ndebug,-DNDEBUG))

CIRCLE_TCP_TEST_HEADERS := tests/circle/tcp_wire.hpp tests/circle/tcp_connection.hpp tests/circle/tcp_network.hpp \
                           core/testing/check.hpp $(CIRCLE_STUB_HEADERS)

$(OUT)/tests/circle/tcp_repeated_syn_test $(OUT)/tests/circle/tcp_reset_timer_test \
$(OUT)/tests/circle/tcp_handle_ownership_test $(OUT)/tests/circle/tcp_time_wait_room_test \
$(OUT)/tests/circle/tcp_half_open_test $(OUT)/tests/circle/tcp_segment_map_test \
$(OUT)/tests/circle/tcp_listen_again_test $(OUT)/tests/circle/tcp_handshake_ack_test \
$(OUT)/tests/circle/tcp_timeout_in_task_test $(OUT)/tests/circle/tcp_accept_established_test: $(OUT)/tests/circle/%: \
    tests/circle/%.cpp $(CIRCLE_TCP_OBJECTS) $(CIRCLE_TCP_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_TCP_OBJECTS)

$(OUT)/tests/circle/tcp_handle_rule_test: tests/circle/tcp_handle_rule_test.cpp $(CIRCLE_TCP_NDEBUG_OBJECTS) \
                                            $(CIRCLE_TCP_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_TCP_NDEBUG_OBJECTS)

# The socket tests run the real socket.cpp on the transport layer and TCP
# connections of the TCP tests, with the network subsystem and the scheduler
# of stubs/socket_host.cpp, which counts the yields.
CIRCLE_SOCKET_HEADERS := tests/circle/stubs/socket_host.hpp $(CIRCLE_TCP_TEST_HEADERS)
CIRCLE_SOCKET_OBJECTS := $(OUT)/tests/circle/socket_host.o $(OUT)/tests/circle/socket.o $(CIRCLE_TCP_OBJECTS)

$(OUT)/tests/circle/socket_host.o: tests/circle/stubs/socket_host.cpp $(CIRCLE_COPY)/.copied $(CIRCLE_SOCKET_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -c -o $@ $<

$(OUT)/tests/circle/socket_listen_table_test $(OUT)/tests/circle/socket_send_yield_test: $(OUT)/tests/circle/%: \
    tests/circle/%.cpp $(CIRCLE_SOCKET_OBJECTS) $(CIRCLE_SOCKET_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_SOCKET_OBJECTS)

$(OUT)/tests/circle/timer.o: $(CIRCLE_COPY)/.copied $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/timer.cpp

$(OUT)/tests/circle/ntpclient.o: $(CIRCLE_COPY)/.copied $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/net/ntpclient.cpp

$(OUT)/tests/circle/ptrlist.o: $(CIRCLE_COPY)/.copied $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/ptrlist.cpp

$(OUT)/tests/circle/timer_2038_ntp_era_test: tests/circle/timer_2038_ntp_era_test.cpp \
    $(OUT)/tests/circle/timer.o $(OUT)/tests/circle/ntpclient.o $(OUT)/tests/circle/ptrlist.o $(CIRCLE_ASSERT_OBJECT) \
    $(CIRCLE_CLOCK_TEST_HEADERS) core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_LDFLAGS) -o $@ $< \
		$(OUT)/tests/circle/timer.o $(OUT)/tests/circle/ntpclient.o $(OUT)/tests/circle/ptrlist.o $(CIRCLE_ASSERT_OBJECT)

# The counter tests build Circle's timer as a 64-bit build for the Raspberry
# Pi 5 makes it, with the physical counter, which RASPPI=5 turns on
# (include/circle/sysconfig.h). The conversion test needs only the timer's
# header. The clock ticks test runs the real lib/timer.cpp, whose
# GetClockTicks() and GetClockTicks64() read the counter registers of the
# host. macOS lets a program read them on an AArch64 Mac, so the test is one
# of the tests there only. The functions it does not call are left out of the
# link, as for the clock tests.
CIRCLE_COUNTER_TEST_FLAGS := $(call circle_clock_test_flags,5)
ifeq ($(shell uname -sm),Darwin arm64)
CUSTOM_TESTS += tests/circle/timer_clock_ticks_test
endif

$(OUT)/tests/circle/timer-pi5.o: $(CIRCLE_COPY)/.copied $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_COUNTER_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/timer.cpp

$(OUT)/tests/circle/timer_counter_wrap_test: tests/circle/timer_counter_wrap_test.cpp $(CIRCLE_COPY)/.copied \
    $(CIRCLE_CLOCK_TEST_HEADERS) tests/circle/exact_clock_ticks.hpp core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_COUNTER_TEST_FLAGS) -o $@ $<

$(OUT)/tests/circle/timer_clock_ticks_test: tests/circle/timer_clock_ticks_test.cpp $(OUT)/tests/circle/timer-pi5.o \
    $(CIRCLE_ASSERT_OBJECT) $(CIRCLE_CLOCK_TEST_HEADERS) tests/circle/exact_clock_ticks.hpp core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_COUNTER_TEST_FLAGS) $(CIRCLE_CLOCK_LDFLAGS) -o $@ $< \
		$(OUT)/tests/circle/timer-pi5.o $(CIRCLE_ASSERT_OBJECT)

# The task test runs Circle's real lib/sched/task.cpp as Circle builds it
# where an application uses no C++ standard library (STDLIB_SUPPORT 1,
# Circle's default), which is without the library's headers (-nostdinc++).
# The scheduler, its event and the logger are the stand-ins of
# tests/circle/task_stubs/, and the test itself is the heap that
# tests/circle/heap_stubs/ declares.
CUSTOM_TESTS += tests/circle/task_without_stdlib_test
CIRCLE_TASK_FLAGS := -Itests/circle/task_stubs $(CIRCLE_HEAP_STUB_FLAGS) -isystem $(CIRCLE_COPY)/include \
                     -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=1 $(CIRCLE_OPTION_DEFINES)
CIRCLE_TASK_HEADERS := $(wildcard tests/circle/task_stubs/circle/*.h tests/circle/task_stubs/circle/*/*.h) \
                       $(CIRCLE_HEAP_STUB_HEADERS)

$(OUT)/tests/circle/task_without_stdlib.o: $(CIRCLE_COPY)/.copied $(CIRCLE_TASK_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TASK_FLAGS) $(CIRCLE_WARNINGS) -nostdinc++ \
		-c -o $@ $(CIRCLE_COPY)/lib/sched/task.cpp

$(OUT)/tests/circle/task_without_stdlib_test: tests/circle/task_without_stdlib_test.cpp tests/circle/task_stubs/logger.cpp \
    $(OUT)/tests/circle/task_without_stdlib.o $(OUT)/tests/circle/tcp/lib/string.o $(CIRCLE_ASSERT_OBJECT) \
    $(CIRCLE_TASK_HEADERS) core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TASK_FLAGS) -o $@ $< tests/circle/task_stubs/logger.cpp \
		$(OUT)/tests/circle/task_without_stdlib.o $(OUT)/tests/circle/tcp/lib/string.o $(CIRCLE_ASSERT_OBJECT)
endif

.PHONY: FORCE
FORCE:
