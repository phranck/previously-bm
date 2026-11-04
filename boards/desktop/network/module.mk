# boards/desktop/network: The desktop simulator's network, the host's own sockets, its DNS server, and work on a thread of its own.

MODULES += boards/desktop/network
boards/desktop/network.desktop := 1
boards/desktop/network.interface := boards/desktop/network/host_network.hpp
boards/desktop/network.sources := boards/desktop/network/host_network.cpp
boards/desktop/network.depends := core/text host
boards/desktop/network.test_depends := core/testing
boards/desktop/network.tests := boards/desktop/network/host_network_test
boards/desktop/network/host_network_test.sources := boards/desktop/network/host_network_test.cpp boards/desktop/network/host_network.cpp
