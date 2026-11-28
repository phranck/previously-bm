# boards/raspberry-pi/network: The name the Pi is known by on the network, its mDNS responder, and its clock from NTP with the pauses between attempts.

MODULES += boards/raspberry-pi/network
boards/raspberry-pi/network.interface := boards/raspberry-pi/network/clock.hpp boards/raspberry-pi/network/clock_pauses.hpp boards/raspberry-pi/network/link.hpp boards/raspberry-pi/network/log_source.hpp boards/raspberry-pi/network/name.hpp
boards/raspberry-pi/network.sources := boards/raspberry-pi/network/clock.cpp boards/raspberry-pi/network/link.cpp boards/raspberry-pi/network/name.cpp boards/raspberry-pi/network/responder.cpp boards/raspberry-pi/network/sockets.cpp
boards/raspberry-pi/network.depends := boards/raspberry-pi/circle boards/raspberry-pi/log boards/raspberry-pi/settings boards/raspberry-pi/storage core/mdns core/memory core/network core/settings core/text host
boards/raspberry-pi/network.test_depends := core/testing
boards/raspberry-pi/network.tests := boards/raspberry-pi/network/clock_pauses_test
boards/raspberry-pi/network/clock_pauses_test.sources := boards/raspberry-pi/network/clock_pauses_test.cpp
