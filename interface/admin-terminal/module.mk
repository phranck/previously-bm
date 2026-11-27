# interface/admin-terminal: The admin's Terminal: the route that opens a WebSocket to the NeXT's Telnet, the channel that carries one session, and the filter that takes Telnet's commands out and answers them.

MODULES += interface/admin-terminal
interface/admin-terminal.interface := interface/admin-terminal/telnet_filter.hpp interface/admin-terminal/terminal_channel.hpp interface/admin-terminal/terminal_link_port.hpp interface/admin-terminal/terminal_routes.hpp
interface/admin-terminal.sources := interface/admin-terminal/telnet_filter.cpp interface/admin-terminal/terminal_channel.cpp interface/admin-terminal/terminal_routes.cpp
interface/admin-terminal.depends := core/network core/text emulator/previous/network interface/admin-access interface/admin-frame interface/admin-http interface/admin-json
interface/admin-terminal.test_depends := core/testing emulator/previous/sockets
interface/admin-terminal.tests := interface/admin-terminal/telnet_filter_test interface/admin-terminal/terminal_routes_test
interface/admin-terminal/telnet_filter_test.sources := interface/admin-terminal/telnet_filter_test.cpp interface/admin-terminal/telnet_filter.cpp
interface/admin-terminal/terminal_routes_test.sources := interface/admin-terminal/terminal_routes_test.cpp $(interface/admin-terminal.sources) $(interface/admin-frame/stack_sources) interface/admin-http/websocket_handshake.cpp interface/admin-crypto/sha1.cpp core/text/base64.cpp emulator/previous/network/terminal_link.cpp emulator/previous/sockets/byte_ring.cpp emulator/previous/sockets/socket_calls.cpp emulator/previous/sockets/socket_table.cpp core/text/copy_text.cpp core/text/text_line.cpp emulator/previous/sockets/stubs/no_outside_network.cpp
