# boards/raspberry-pi/network: The name the Pi is known by on the network, and its mDNS responder.

MODULES += boards/raspberry-pi/network
boards/raspberry-pi/network.interface := boards/raspberry-pi/network/clock.hpp boards/raspberry-pi/network/link.hpp boards/raspberry-pi/network/log_source.hpp boards/raspberry-pi/network/name.hpp
boards/raspberry-pi/network.sources := boards/raspberry-pi/network/clock.cpp boards/raspberry-pi/network/link.cpp boards/raspberry-pi/network/name.cpp boards/raspberry-pi/network/responder.cpp boards/raspberry-pi/network/sockets.cpp
boards/raspberry-pi/network.depends := boards/raspberry-pi/circle boards/raspberry-pi/log boards/raspberry-pi/settings boards/raspberry-pi/storage core/mdns core/memory core/network core/settings core/text host
boards/raspberry-pi/network.tests :=
