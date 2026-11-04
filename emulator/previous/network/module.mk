# emulator/previous/network: The NeXT's network kept going on the emulator's thread: SLiRP, the routing table's family, and Previous's servers' sockets.

MODULES += emulator/previous/network
emulator/previous/network.interface := emulator/previous/network/next_network.h
emulator/previous/network.sources := emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp emulator/previous/network/server_sockets.cpp emulator/previous/network/slirp_calls.cpp
emulator/previous/network.depends := core/memory core/network core/text emulator/previous/host emulator/previous/sockets host
emulator/previous/network.test_depends := core/testing
emulator/previous/network.tests := emulator/previous/network/network_test
emulator/previous/network/network_test.sources := emulator/previous/network/network_test.cpp emulator/previous/network/rip_family.cpp emulator/previous/network/rpc_record.cpp
