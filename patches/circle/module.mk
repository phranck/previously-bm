# patches/circle: Changes to Circle, applied to each board's copy by scripts/build/libraries.mk, and the host tests of the heap, FatFs read-ahead, FatFs cluster map, USB key bitmap, socket listening table, DHCP domain name, TCP repeated SYN, TCP reset timer and 2038/NTP patches.

MODULES += patches/circle
patches/circle.interface :=
patches/circle.sources :=
patches/circle.depends :=
patches/circle.test_depends := core/testing
patches/circle.tests :=

# The tests build Circle's code as the boards do: Circle's committed
# include/, lib/ and addon/fatfs/, which are all the patches change, go
# into a copy of their own, which gets every patch in the order the boards
# apply them, so the tests never depend on a board's build, and with
# Circle's options (scripts/build/circle_options.mk). Stand-ins for
# Circle's spin lock, logger and cache line length (stubs/circle/) come
# before Circle's headers, which count as a system's so that the bar holds
# the tests and not Circle. Circle's own files build with Circle's warnings
# (-Wall), and every warning stops the build (-Werror), so a warning in
# Circle's code or in a patch fails the host tests and the coverage gate
# (CIRCLE_WARNINGS); FatFs's are C. Only the host tests
# (scripts/build/host_tests.mk) define the rules.
ifdef HOST_TESTS
include scripts/build/circle_options.mk
CIRCLE_SOURCES := third_party/circle-stdlib/libs/circle
CIRCLE_COPY := $(OUT)/patches/circle/circle
CIRCLE_PATCHES := $(sort $(wildcard patches/circle/*.diff))
CIRCLE_TEST_FLAGS := -Ipatches/circle/stubs -isystem $(CIRCLE_COPY)/include -isystem $(CIRCLE_COPY)/addon/fatfs \
                     -DAARCH=64 -DRASPPI=5 -DSTDLIB_SUPPORT=3 $(addprefix -D,$(PRVSLY_CIRCLE_OPTIONS))
CIRCLE_FATFS_OBJECTS := $(OUT)/patches/circle/ff.o $(OUT)/patches/circle/ffunicode.o
# The warnings Circle's own files build with: Circle's -Wall, each one an error.
CIRCLE_WARNINGS := -Wall -Werror
CUSTOM_TESTS += patches/circle/timer_2038_ntp_era_test patches/circle/heap_large_blocks_test patches/circle/fatfs_read_ahead_test patches/circle/fatfs_cluster_map_test patches/circle/usb_key_bitmap_test patches/circle/socket_listen_table_test patches/circle/dhcp_domain_name_test patches/circle/tcp_repeated_syn_test patches/circle/tcp_reset_timer_test

# The clock tests use Circle's real timer.h, not the monotonic timer stub
# used by the TCP tests. The other stand-ins provide only what timer.cpp
# and ntpclient.cpp need on the host. RASPPI=1 keeps Arm-specific timer
# instructions out of the host build without changing the calendar code.
CIRCLE_CLOCK_TEST_FLAGS := -Ipatches/circle/clock_stubs -isystem $(CIRCLE_COPY)/include -isystem $(CIRCLE_COPY)/addon/fatfs \
                           -DAARCH=64 -DRASPPI=1 -DSTDLIB_SUPPORT=3 $(addprefix -D,$(PRVSLY_CIRCLE_OPTIONS))
CIRCLE_CLOCK_TEST_HEADERS := $(wildcard patches/circle/clock_stubs/circle/*.h patches/circle/clock_stubs/circle/*/*.h \
                                        patches/circle/clock_stubs/circle/*/*/*.h)
CIRCLE_CLOCK_LDFLAGS := -Wl,--gc-sections
ifeq ($(shell uname),Darwin)
CIRCLE_CLOCK_LDFLAGS := -Wl,-dead_strip
endif
# timer.cpp increments volatile counters in its IRQ path, which C++20
# deprecates. That existing code is outside this patch.
CIRCLE_CLOCK_WARNINGS := $(CIRCLE_WARNINGS) -Wno-deprecated-volatile

# The copy depends on this file too, so a change to the flags below builds Circle's files again.
$(CIRCLE_COPY)/.patched: $(CIRCLE_PATCHES) patches/circle/module.mk
	@rm -rf $(CIRCLE_COPY) && mkdir -p $(CIRCLE_COPY)
	@git -C $(CIRCLE_SOURCES) archive HEAD include lib addon/fatfs | tar -x -C $(CIRCLE_COPY)
	@for patch in $(CIRCLE_PATCHES); do patch -s -p1 -d $(CIRCLE_COPY) < $$patch || exit 1; done
	@touch $@

$(OUT)/patches/circle/heapallocator.o: $(CIRCLE_COPY)/.patched $(wildcard patches/circle/stubs/circle/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/heapallocator.cpp

$(OUT)/patches/circle/heap_large_blocks_test: patches/circle/heap_large_blocks_test.cpp \
                                              $(OUT)/patches/circle/heapallocator.o core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(OUT)/patches/circle/heapallocator.o

$(OUT)/patches/circle/fatfs_read_ahead_test: patches/circle/fatfs_read_ahead_test.cpp $(CIRCLE_COPY)/.patched \
                                             core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $<

$(CIRCLE_FATFS_OBJECTS): $(OUT)/patches/circle/%.o: $(CIRCLE_COPY)/.patched
	@mkdir -p $(dir $@)
	$(CC) -O1 -g $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/addon/fatfs/$*.c

$(OUT)/patches/circle/fatfs_cluster_map_test: patches/circle/fatfs_cluster_map_test.cpp $(CIRCLE_FATFS_OBJECTS) \
                                              core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_FATFS_OBJECTS)

$(OUT)/patches/circle/usb_key_bitmap_test: patches/circle/usb_key_bitmap_test.cpp $(CIRCLE_COPY)/.patched \
                                           core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $<

$(OUT)/patches/circle/socket.o: $(CIRCLE_COPY)/.patched $(wildcard patches/circle/stubs/circle/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/net/socket.cpp

$(OUT)/patches/circle/socket_listen_table_test: patches/circle/socket_listen_table_test.cpp $(OUT)/patches/circle/socket.o \
                                                core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(OUT)/patches/circle/socket.o

$(OUT)/patches/circle/dhcp_domain_name_test: patches/circle/dhcp_domain_name_test.cpp $(CIRCLE_COPY)/.patched \
                                              core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $<

# The TCP tests run Circle's transport layer and TCP connections, with the
# packets of a fake network layer (stubs/circle/net/networklayer.h), which
# patches/circle/tcp_wire.hpp puts on the wire and reads back.
CIRCLE_TCP_NET_NAMES := transportlayer tcpconnection udpconnection netconnection netbuffer netbufferqueue netqueue \
                        reassemblyqueue retranstimeoutcalc ipaddress checksumcalculator netconfig tcprejector
CIRCLE_TCP_LIB_NAMES := ptrarray ptrlist string
CIRCLE_TCP_OBJECTS := $(addprefix $(OUT)/patches/circle/tcp/net/,$(addsuffix .o,$(CIRCLE_TCP_NET_NAMES))) \
                      $(addprefix $(OUT)/patches/circle/tcp/lib/,$(addsuffix .o,$(CIRCLE_TCP_LIB_NAMES)))

$(OUT)/patches/circle/tcp/net/%.o: $(CIRCLE_COPY)/.patched $(wildcard patches/circle/stubs/circle/*.h) \
                                   $(wildcard patches/circle/stubs/circle/*/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/net/$*.cpp

$(OUT)/patches/circle/tcp/lib/%.o: $(CIRCLE_COPY)/.patched $(wildcard patches/circle/stubs/circle/*.h) \
                                   $(wildcard patches/circle/stubs/circle/*/*.h)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) $(CIRCLE_WARNINGS) -c -o $@ $(CIRCLE_COPY)/lib/$*.cpp

CIRCLE_TCP_TEST_HEADERS := patches/circle/tcp_wire.hpp core/testing/check.hpp $(wildcard patches/circle/stubs/circle/*.h) \
                           $(wildcard patches/circle/stubs/circle/*/*.h)

$(OUT)/patches/circle/tcp_repeated_syn_test $(OUT)/patches/circle/tcp_reset_timer_test: $(OUT)/patches/circle/%: \
    patches/circle/%.cpp $(CIRCLE_TCP_OBJECTS) $(CIRCLE_TCP_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_TEST_FLAGS) -o $@ $< $(CIRCLE_TCP_OBJECTS)

$(OUT)/patches/circle/timer.o: $(CIRCLE_COPY)/.patched $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/timer.cpp

$(OUT)/patches/circle/ntpclient.o: $(CIRCLE_COPY)/.patched $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/net/ntpclient.cpp

$(OUT)/patches/circle/ptrlist.o: $(CIRCLE_COPY)/.patched $(CIRCLE_CLOCK_TEST_HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) -O1 -g $(PRVSLY_CXX_STANDARD) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_WARNINGS) \
		-ffunction-sections -fdata-sections -c -o $@ $(CIRCLE_COPY)/lib/ptrlist.cpp

$(OUT)/patches/circle/timer_2038_ntp_era_test: patches/circle/timer_2038_ntp_era_test.cpp \
    $(OUT)/patches/circle/timer.o $(OUT)/patches/circle/ntpclient.o $(OUT)/patches/circle/ptrlist.o $(CIRCLE_CLOCK_TEST_HEADERS) core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(CIRCLE_CLOCK_TEST_FLAGS) $(CIRCLE_CLOCK_LDFLAGS) -o $@ $< \
		$(OUT)/patches/circle/timer.o $(OUT)/patches/circle/ntpclient.o $(OUT)/patches/circle/ptrlist.o
endif
