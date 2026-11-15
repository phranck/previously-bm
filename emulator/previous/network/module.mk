# emulator/previous/network: The NeXT's network kept going on the emulator's thread: SLiRP, the routing table's family, the first frames each way named in the log, and Previous's servers' sockets.

MODULES += emulator/previous/network
emulator/previous/network.interface := emulator/previous/network/next_network.h
emulator/previous/network.sources := emulator/previous/network/frame_summary.cpp emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp emulator/previous/network/server_sockets.cpp emulator/previous/network/slirp_calls.cpp
emulator/previous/network.depends := core/memory core/network core/text emulator/previous/host emulator/previous/sockets host
emulator/previous/network.test_depends := core/testing
emulator/previous/network.tests := emulator/previous/network/network_test
emulator/previous/network/network_test.sources := emulator/previous/network/network_test.cpp emulator/previous/network/frame_summary.cpp emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp core/text/text_line.cpp
emulator/previous/network.tests += emulator/previous/network/server_sockets_test
emulator/previous/network/server_sockets_test.sources := emulator/previous/network/server_sockets_test.cpp emulator/previous/network/server_sockets.cpp emulator/previous/network/rpc_record.cpp core/text/text_line.cpp core/testing/allocation_failure.cpp $(OUT)/emulator/previous/network/xdr_test.o
emulator/previous/network/server_sockets_test.flags := -Ithird_party/previous/src -Ithird_party/previous/src/slirp -Ithird_party/previous/src/slirp/rpc -Ithird_party/previous/src/includes -Ithird_party/previous/src/debug -Ithird_party/previous/src/dsp -Ithird_party/previous/src/softfloat -Ithird_party/previous/src/dimension -Ithird_party/previous/src/cpu -Iemulator/previous/host/include -ffunction-sections -fdata-sections -Wno-unused-private-field
$(OUT)/previous-patched/src/slirp/rpc/xdr.c: third_party/previous/src/slirp/rpc/xdr.c patches/previous/xdr_allocation.diff
	@mkdir -p $(dir $@)
	@cp $< $@
	@patch -s -p1 -d $(OUT)/previous-patched < patches/previous/xdr_allocation.diff
$(OUT)/emulator/previous/network/xdr_test.o: $(OUT)/previous-patched/src/slirp/rpc/xdr.c
	@mkdir -p $(dir $@)
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -Werror $(PRVSLY_SANITIZER_FLAGS) $(emulator/previous/network/server_sockets_test.flags) -Dmalloc=TestMalloc -Dfree=TestFree -c -o $@ $<
