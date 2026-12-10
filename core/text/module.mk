# core/text: Lines of text built from typed parts, for the log, text copied into a C string's buffer, and texts compared in any case, and the YAML Raspberry Pi Imager writes, read a line at a time.

MODULES += core/text
core/text.interface := core/text/any_case.hpp core/text/base64.hpp core/text/copy_text.hpp core/text/hex_text.hpp core/text/secure_text.hpp core/text/span_writer.hpp core/text/text_bytes.hpp core/text/text_line.hpp core/text/trim.hpp core/text/utf8.hpp core/text/yaml_line.hpp
core/text.sources := core/text/any_case.cpp core/text/base64.cpp core/text/copy_text.cpp core/text/hex_text.cpp core/text/span_writer.cpp core/text/text_line.cpp core/text/utf8.cpp core/text/yaml_line.cpp
core/text.depends := core/memory
core/text.test_depends := core/testing
core/text.tests := core/text/any_case_test core/text/base64_test core/text/hex_text_test core/text/span_writer_test core/text/text_bytes_test core/text/text_line_test core/text/trim_test core/text/utf8_test
core/text/any_case_test.sources := core/text/any_case_test.cpp core/text/any_case.cpp
core/text/base64_test.sources := core/text/base64_test.cpp core/text/base64.cpp
core/text/text_line_test.sources := core/text/text_line_test.cpp core/text/text_line.cpp core/text/copy_text.cpp
core/text/utf8_test.sources := core/text/utf8_test.cpp core/text/utf8.cpp
core/text/span_writer_test.sources := core/text/span_writer_test.cpp core/text/span_writer.cpp
core/text/trim_test.sources := core/text/trim_test.cpp
core/text/hex_text_test.sources := core/text/hex_text_test.cpp core/text/hex_text.cpp
core/text/text_bytes_test.sources := core/text/text_bytes_test.cpp
