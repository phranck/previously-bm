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
ifdef HOST_TESTS
# server_sockets_test runs SLiRP's xdr.c with the test's malloc() and free(),
# from a copy that has the patches that change it applied, as the build
# applies them (scripts/build/previous_patches.mk).
XDR_TEST_PATCHES := $(call prvsly_patches_changing,slirp/rpc/xdr.c)
XDR_TEST_COPY := $(OUT)/emulator/previous/network/xdr
XDR_TEST_XDR_C := $(XDR_TEST_COPY)/src/slirp/rpc/xdr.c

$(XDR_TEST_XDR_C): $(call prvsly_patched_copy_inputs,$(XDR_TEST_COPY),slirp/rpc/xdr.c,$(XDR_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(XDR_TEST_COPY),slirp/rpc/xdr.c,$(XDR_TEST_PATCHES))

$(OUT)/emulator/previous/network/xdr_test.o: $(XDR_TEST_XDR_C)
	@mkdir -p $(dir $@)
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -Werror $(PRVSLY_SANITIZER_FLAGS) $(emulator/previous/network/server_sockets_test.flags) -Dmalloc=TestMalloc -Dfree=TestFree -c -o $@ $<

# slirp.c is C, so its test is a custom rule, as scsi.c's is
# (emulator/previous/host/module.mk). The copy of slirp.c has the patches
# that change it applied, as the build applies them
# (scripts/build/previous_patches.mk), and is compiled with SLiRP's flags
# (scripts/build/previous_flags.mk). Its gettimeofday() is the test's
# PrvslyTestGettimeofday(), so the test moves the wall clock apart from the
# time since start. Function sections and dead stripping leave out what
# slirp.c calls beyond its poll; slirp_test_stubs.c stands in for the rest.
SLIRP_TEST_PATCHES := $(call prvsly_patches_changing,slirp/slirp.c)
SLIRP_TEST_COPY := $(OUT)/emulator/previous/network/previous
SLIRP_TEST_SLIRP_C := $(SLIRP_TEST_COPY)/src/slirp/slirp.c
SLIRP_TEST_INCLUDES := -include $(PRVSLY_PREVIOUS_PREFIX) $(PREVIOUS_SOURCE_INCLUDES) $(PREVIOUS_SLIRP_INCLUDES) \
                       $(PREVIOUS_SLIRP_CFLAGS) -iquote . -include $(SOCKET_REDIRECT)
SLIRP_TEST_OBJECTS := $(OUT)/emulator/previous/network/slirp.o $(OUT)/emulator/previous/network/slirp_test_stubs.o
CUSTOM_TESTS += emulator/previous/network/slirp_expiry_test

$(SLIRP_TEST_SLIRP_C): $(call prvsly_patched_copy_inputs,$(SLIRP_TEST_COPY),slirp/slirp.c,$(SLIRP_TEST_PATCHES))
	@$(call prvsly_patched_copy,$(SLIRP_TEST_COPY),slirp/slirp.c,$(SLIRP_TEST_PATCHES))

$(OUT)/emulator/previous/network/slirp.o: $(SLIRP_TEST_SLIRP_C) $(PRVSLY_PREVIOUS_PREFIX) $(SOCKET_REDIRECT) emulator/previous/network/module.mk
	@mkdir -p $(dir $@)
	$(CC) -O1 -g $(PREVIOUS_CFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(SLIRP_TEST_INCLUDES) -ffunction-sections -fdata-sections \
	      -Dgettimeofday=PrvslyTestGettimeofday -c -o $@ $<

$(OUT)/emulator/previous/network/slirp_test_stubs.o: emulator/previous/network/slirp_test_stubs.c $(PRVSLY_PREVIOUS_PREFIX) \
                                                     $(SOCKET_REDIRECT) emulator/previous/network/module.mk
	@mkdir -p $(dir $@)
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -Werror $(PRVSLY_SANITIZER_FLAGS) $(SLIRP_TEST_INCLUDES) -c -o $@ $<

$(OUT)/emulator/previous/network/slirp_expiry_test: emulator/previous/network/slirp_expiry_test.cpp $(SLIRP_TEST_OBJECTS) \
                                                    core/testing/check.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(PRVSLY_SANITIZER_FLAGS) $(PRVSLY_DEAD_STRIP) -o $@ $< $(SLIRP_TEST_OBJECTS)
endif
