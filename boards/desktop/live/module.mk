# boards/desktop/live: The desktop simulator's live mode, the NeXT's screen, keys, mouse and sound in a page served on the loopback, and that page.

MODULES += boards/desktop/live
boards/desktop/live.desktop := 1
boards/desktop/live.interface := boards/desktop/live/live_server.hpp
boards/desktop/live.sources := boards/desktop/live/live_server.cpp
boards/desktop/live.depends := boards/desktop/input boards/desktop/network boards/desktop/picture core/input core/memory interface/admin-http
boards/desktop/live.test_depends := core/testing
boards/desktop/live.tests := boards/desktop/live/live_server_test
# The page's path, absolute, as the simulator runs in the card's folder: the test gives it to the server, and scripts/build/desktop.mk passes it to the simulator's object, which does.
boards/desktop/live.page_flag := -DPRVSLY_LIVE_PAGE=\"$(abspath boards/desktop/live/live_page.html)\"
boards/desktop/live/live_server_test.sources := boards/desktop/live/live_server_test.cpp boards/desktop/live/live_server.cpp boards/desktop/input/sim_input.cpp boards/desktop/network/host_network.cpp boards/desktop/picture/sim_picture.cpp interface/admin-http/query.cpp interface/admin-http/query_number.cpp interface/admin-http/request_head.cpp interface/admin-http/response_head.cpp core/text/any_case.cpp core/text/span_writer.cpp
boards/desktop/live/live_server_test.flags := $(boards/desktop/live.page_flag)
