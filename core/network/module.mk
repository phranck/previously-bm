# core/network: The time zone as the C library takes it, whether the clock was ever set, the Wi-Fi networks in the chip's scan results, whether a text is an IP address, and the hostname under the domain the router gave it.

MODULES += core/network
core/network.interface := core/network/clock_set.hpp core/network/ip_text.hpp core/network/qualified_name.hpp core/network/time_zone.hpp core/network/wifi_scan.hpp
core/network.sources := core/network/ip_text.cpp core/network/qualified_name.cpp core/network/time_zone.cpp core/network/wifi_scan.cpp
core/network.depends := core/memory core/numbers core/text
core/network.test_depends := core/testing
core/network.tests := core/network/clock_set_test core/network/ip_text_test core/network/qualified_name_test core/network/time_zone_test core/network/wifi_scan_test
core/network/clock_set_test.sources := core/network/clock_set_test.cpp
core/network/ip_text_test.sources := core/network/ip_text_test.cpp core/network/ip_text.cpp core/text/span_writer.cpp
core/network/qualified_name_test.sources := core/network/qualified_name_test.cpp core/network/qualified_name.cpp core/text/span_writer.cpp
core/network/time_zone_test.sources := core/network/time_zone_test.cpp core/network/time_zone.cpp core/text/text_line.cpp
core/network/wifi_scan_test.sources := core/network/wifi_scan_test.cpp core/network/wifi_scan.cpp
