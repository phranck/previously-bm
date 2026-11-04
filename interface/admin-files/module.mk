# interface/admin-files: The files of the admin's interface, built into the program, and the routes that serve them with their tags and the protections of a document.

MODULES += interface/admin-files
interface/admin-files.interface := interface/admin-files/built_file.hpp interface/admin-files/built_files.hpp interface/admin-files/file_routes.hpp
interface/admin-files.sources := interface/admin-files/file_routes.cpp
interface/admin-files.depends := core/text interface/admin-frame
interface/admin-files.test_depends := core/testing
interface/admin-files.tests := interface/admin-files/file_routes_test
interface/admin-files/file_routes_test.sources := interface/admin-files/file_routes_test.cpp interface/admin-files/file_routes.cpp interface/admin-frame/answer.cpp interface/admin-http/request_head.cpp interface/admin-http/response_head.cpp interface/admin-http/server_events.cpp interface/admin-json/json_writer.cpp interface/admin-json/json_reader.cpp core/text/span_writer.cpp core/text/hex_text.cpp core/text/utf8.cpp core/text/any_case.cpp
