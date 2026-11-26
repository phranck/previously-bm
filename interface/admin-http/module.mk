# interface/admin-http: The head of an HTTP request read by one strict parser, its query read, the head of the answer written, the cookie found, the bytes of an event stream, and a WebSocket's handshake and frames.

MODULES += interface/admin-http
interface/admin-http.interface := interface/admin-http/cookie.hpp interface/admin-http/query.hpp interface/admin-http/query_number.hpp interface/admin-http/request_head.hpp interface/admin-http/response_head.hpp interface/admin-http/server_events.hpp interface/admin-http/websocket_frame.hpp interface/admin-http/websocket_handshake.hpp
interface/admin-http.sources := interface/admin-http/cookie.cpp interface/admin-http/query.cpp interface/admin-http/query_number.cpp interface/admin-http/request_head.cpp interface/admin-http/response_head.cpp interface/admin-http/server_events.cpp interface/admin-http/websocket_frame.cpp interface/admin-http/websocket_handshake.cpp
interface/admin-http.depends := core/memory core/numbers core/text interface/admin-crypto
interface/admin-http.test_depends := core/testing
interface/admin-http.tests := interface/admin-http/cookie_test interface/admin-http/query_number_test interface/admin-http/query_test interface/admin-http/request_head_test interface/admin-http/response_head_test interface/admin-http/server_events_test interface/admin-http/websocket_frame_test interface/admin-http/websocket_handshake_test
interface/admin-http/cookie_test.sources := interface/admin-http/cookie_test.cpp interface/admin-http/cookie.cpp
interface/admin-http/query_number_test.sources := interface/admin-http/query_number_test.cpp interface/admin-http/query_number.cpp interface/admin-http/query.cpp
interface/admin-http/query_test.sources := interface/admin-http/query_test.cpp interface/admin-http/query.cpp
interface/admin-http/request_head_test.sources := interface/admin-http/request_head_test.cpp interface/admin-http/request_head.cpp core/text/any_case.cpp
interface/admin-http/response_head_test.sources := interface/admin-http/response_head_test.cpp interface/admin-http/response_head.cpp core/text/span_writer.cpp
interface/admin-http/server_events_test.sources := interface/admin-http/server_events_test.cpp interface/admin-http/server_events.cpp core/text/span_writer.cpp
interface/admin-http/websocket_frame_test.sources := interface/admin-http/websocket_frame_test.cpp interface/admin-http/websocket_frame.cpp core/text/utf8.cpp
interface/admin-http/websocket_handshake_test.sources := interface/admin-http/websocket_handshake_test.cpp interface/admin-http/websocket_handshake.cpp interface/admin-http/request_head.cpp interface/admin-crypto/sha1.cpp core/text/any_case.cpp core/text/base64.cpp
