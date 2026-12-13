# core/network: The time zones the Cockpit offers and the setting that names one, as the C library takes it, the Wi-Fi networks in the chip's scan results, the Wi-Fi file's text, the Wi-Fi network Raspberry Pi Imager wrote onto the card, the network a card's first start uses and the hostname it takes, whether a text is an IP address, the hostname under the domain the router gave it, and the web UI's address as the screen shows it.

MODULES += core/network
core/network.interface := core/network/first_start_hostname.hpp core/network/first_start_network.hpp core/network/imager_network.hpp core/network/ip_text.hpp core/network/named_zone.hpp core/network/qualified_name.hpp core/network/time_zone.hpp core/network/time_zone_table.hpp core/network/web_address.hpp core/network/wifi_config.hpp core/network/wifi_scan.hpp
core/network.sources := core/network/first_start_hostname.cpp core/network/first_start_network.cpp core/network/imager_network.cpp core/network/ip_text.cpp core/network/qualified_name.cpp core/network/time_zone.cpp core/network/web_address.cpp core/network/wifi_config.cpp core/network/wifi_scan.cpp
core/network.depends := core/memory core/numbers core/settings core/text
core/network.test_depends := core/testing
core/network.tests := core/network/first_start_hostname_test core/network/first_start_network_test core/network/imager_network_test core/network/ip_text_test core/network/qualified_name_test core/network/time_zone_test core/network/web_address_test core/network/wifi_config_test core/network/wifi_scan_test
core/network/web_address_test.sources := core/network/web_address_test.cpp core/network/web_address.cpp core/text/span_writer.cpp
core/network/ip_text_test.sources := core/network/ip_text_test.cpp core/network/ip_text.cpp core/text/span_writer.cpp
core/network/qualified_name_test.sources := core/network/qualified_name_test.cpp core/network/qualified_name.cpp core/text/span_writer.cpp
core/network/time_zone_test.sources := core/network/time_zone_test.cpp core/network/time_zone.cpp core/text/text_line.cpp
core/network/wifi_config_test.sources := core/network/wifi_config_test.cpp core/network/wifi_config.cpp core/text/span_writer.cpp
core/network/wifi_scan_test.sources := core/network/wifi_scan_test.cpp core/network/wifi_scan.cpp
core/network/imager_network_test.sources := core/network/imager_network_test.cpp core/network/imager_network.cpp core/network/wifi_config.cpp core/text/utf8.cpp core/text/span_writer.cpp core/text/yaml_line.cpp
core/network/first_start_network_test.sources := core/network/first_start_network_test.cpp core/network/first_start_network.cpp core/network/imager_network.cpp core/network/wifi_config.cpp core/text/utf8.cpp core/text/span_writer.cpp core/text/yaml_line.cpp
core/network/first_start_hostname_test.sources := core/network/first_start_hostname_test.cpp core/network/first_start_hostname.cpp core/text/utf8.cpp core/text/yaml_line.cpp
