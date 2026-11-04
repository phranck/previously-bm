# emulator/previous/sockets: The NeXT network's sockets, BSD's calls for SLiRP and Previous's servers: 127.0.0.1 in memory, the rest through the machine's TCP and UDP, and nothing waits.

MODULES += emulator/previous/sockets
emulator/previous/sockets.interface := emulator/previous/sockets/socket_calls.h emulator/previous/sockets/socket_redirect.h
emulator/previous/sockets.sources := emulator/previous/sockets/byte_ring.cpp emulator/previous/sockets/socket_calls.cpp emulator/previous/sockets/socket_table.cpp
emulator/previous/sockets.depends := core/memory core/text host
emulator/previous/sockets.test_depends := core/testing
emulator/previous/sockets.tests := emulator/previous/sockets/sockets_test
emulator/previous/sockets/sockets_test.sources := emulator/previous/sockets/sockets_test.cpp emulator/previous/sockets/byte_ring.cpp emulator/previous/sockets/socket_calls.cpp emulator/previous/sockets/socket_table.cpp core/text/copy_text.cpp core/text/text_line.cpp
