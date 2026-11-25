# interface/admin-json: The strict JSON reader the admin's request bodies go through, and the writer its answers are made with.

MODULES += interface/admin-json
interface/admin-json.interface := interface/admin-json/json_reader.hpp interface/admin-json/json_text.hpp interface/admin-json/json_values.hpp interface/admin-json/json_writer.hpp
interface/admin-json.sources := interface/admin-json/json_reader.cpp interface/admin-json/json_writer.cpp
interface/admin-json.depends := core/memory core/numbers core/text
interface/admin-json.test_depends := core/testing
interface/admin-json.tests := interface/admin-json/json_reader_test interface/admin-json/json_writer_test interface/admin-json/json_values_test interface/admin-json/json_text_test
interface/admin-json/json_reader_test.sources := interface/admin-json/json_reader_test.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp
interface/admin-json/json_writer_test.sources := interface/admin-json/json_writer_test.cpp interface/admin-json/json_writer.cpp core/text/span_writer.cpp core/text/hex_text.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp
interface/admin-json/json_values_test.sources := interface/admin-json/json_values_test.cpp interface/admin-json/json_writer.cpp core/text/span_writer.cpp core/text/hex_text.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp
interface/admin-json/json_text_test.sources := interface/admin-json/json_text_test.cpp interface/admin-json/json_writer.cpp core/text/span_writer.cpp core/text/hex_text.cpp interface/admin-json/json_reader.cpp core/text/utf8.cpp
