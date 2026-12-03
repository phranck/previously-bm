# emulator/previous/network: The NeXT's network kept going on the emulator's thread: SLiRP, the routing table's family, the first frames each way named in the log, Previous's servers' sockets, and the admin's Terminal's connection to the NeXT's Telnet; its tests also run Previous's Ethernet chip.

MODULES += emulator/previous/network
emulator/previous/network.interface := emulator/previous/network/next_network.h emulator/previous/network/terminal_link.hpp
emulator/previous/network.sources := emulator/previous/network/frame_summary.cpp emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp emulator/previous/network/server_sockets.cpp emulator/previous/network/slirp_calls.cpp emulator/previous/network/terminal_link.cpp
emulator/previous/network.depends := core/concurrency core/memory core/text emulator/previous/sockets host
emulator/previous/network.test_depends := core/testing emulator/previous/host
emulator/previous/network.tests := emulator/previous/network/network_test
emulator/previous/network/network_test.sources := emulator/previous/network/network_test.cpp emulator/previous/network/frame_summary.cpp emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp core/text/text_line.cpp
emulator/previous/network.tests += emulator/previous/network/server_sockets_test
emulator/previous/network/server_sockets_test.sources := emulator/previous/network/server_sockets_test.cpp emulator/previous/network/server_sockets.cpp emulator/previous/network/rpc_record.cpp core/text/text_line.cpp core/testing/allocation_failure.cpp $(OUT)/emulator/previous/network/xdr_test.o
emulator/previous/network/server_sockets_test.flags := -Ithird_party/previous/src -Ithird_party/previous/src/slirp -Ithird_party/previous/src/slirp/rpc -Ithird_party/previous/src/includes -Ithird_party/previous/src/debug -Ithird_party/previous/src/dsp -Ithird_party/previous/src/softfloat -Ithird_party/previous/src/dimension -Ithird_party/previous/src/cpu -Iemulator/previous/host/include -ffunction-sections -fdata-sections -Wno-unused-private-field
emulator/previous/network.tests += emulator/previous/network/terminal_link_test
emulator/previous/network/terminal_link_test.sources := emulator/previous/network/terminal_link_test.cpp emulator/previous/network/terminal_link.cpp emulator/previous/sockets/byte_ring.cpp emulator/previous/sockets/socket_calls.cpp emulator/previous/sockets/socket_table.cpp core/text/copy_text.cpp core/text/text_line.cpp emulator/previous/sockets/stubs/no_outside_network.cpp
ifdef HOST_TESTS
# server_sockets_test runs SLiRP's xdr.c from a copy that has the patches
# that change it applied, as the build applies them
# (scripts/build/previous_patches.mk).
XDR_TEST_PATCHES := $(call prvsly_patches_changing,slirp/rpc/xdr.c)
XDR_TEST_COPY := $(OUT)/emulator/previous/network/xdr
XDR_TEST_XDR_C := $(XDR_TEST_COPY)/src/slirp/rpc/xdr.c

$(XDR_TEST_XDR_C): $(call prvsly_patched_copy_inputs,$(XDR_TEST_COPY),slirp/rpc/xdr.c,$(XDR_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(XDR_TEST_COPY),slirp/rpc/xdr.c,$(XDR_TEST_PATCHES))

$(OUT)/emulator/previous/network/xdr_test.o: $(XDR_TEST_XDR_C)
	@mkdir -p $(dir $@)
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -Werror $(PRVSLY_SANITIZER_FLAGS) $(emulator/previous/network/server_sockets_test.flags) -c -o $@ $<

# ethernet_test runs Previous's ethernet.c from a copy that has the patches
# that change it applied, as the build applies them, compiled with Previous's
# own flags (scripts/build/previous_flags.mk), with the stand-ins of
# ethernet_test_stubs.c for what it calls in the rest of Previous and SLiRP.
# The stand-ins see Previous's headers as system headers, so the bar's
# warnings hold for their own lines alone.
ETHERNET_TEST_PATCHES := $(call prvsly_patches_changing,ethernet.c)
ETHERNET_TEST_COPY := $(OUT)/emulator/previous/network/ethernet
ETHERNET_TEST_C := $(ETHERNET_TEST_COPY)/src/ethernet.c
ETHERNET_TEST_INCLUDES := -include $(PRVSLY_PREVIOUS_PREFIX) $(PREVIOUS_SOURCE_INCLUDES) -iquote .
ETHERNET_TEST_OBJECTS := $(OUT)/emulator/previous/network/ethernet.o $(OUT)/emulator/previous/network/ethernet_test_stubs.o
CUSTOM_TESTS += emulator/previous/network/ethernet_test

$(ETHERNET_TEST_C): $(call prvsly_patched_copy_inputs,$(ETHERNET_TEST_COPY),ethernet.c,$(ETHERNET_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(ETHERNET_TEST_COPY),ethernet.c,$(ETHERNET_TEST_PATCHES))

$(OUT)/emulator/previous/network/ethernet.o: $(ETHERNET_TEST_C) $(PRVSLY_PREVIOUS_PREFIX) emulator/previous/network/module.mk
	@mkdir -p $(dir $@)
	$(CC) $(PREVIOUS_CFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(ETHERNET_TEST_INCLUDES) -c -o $@ $(ETHERNET_TEST_C)

$(OUT)/emulator/previous/network/ethernet_test_stubs.o: emulator/previous/network/ethernet_test_stubs.c $(PRVSLY_PREVIOUS_PREFIX)
	@mkdir -p $(dir $@)
	$(CC) -std=gnu11 -Wall -Wextra -Werror $(PRVSLY_SANITIZER_FLAGS) -include $(PRVSLY_PREVIOUS_PREFIX) $(patsubst -I,-isystem,$(PREVIOUS_SOURCE_INCLUDES)) -iquote . -c -o $@ $<

$(OUT)/emulator/previous/network/ethernet_test: emulator/previous/network/ethernet_test.cpp $(ETHERNET_TEST_OBJECTS) \
                                               core/testing/check.hpp emulator/previous/host/ethernet_reading.h
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) -isystem third_party/previous/src/includes -o $@ $< $(ETHERNET_TEST_OBJECTS)
endif
