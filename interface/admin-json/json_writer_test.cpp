//
// json_writer_test.cpp
//
// Tests the JSON writer the admin's answers are made with
// (interface/admin-json/json_writer.hpp): the layout, each escape, the
// replacement of invalid UTF-8, the limits, and that what it writes the reader
// reads back.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

namespace {

using prvsly::json::Document;
using prvsly::json::Writer;
using prvsly::test::Check;

constexpr const char *kName = "json writer";

/// The text a string is written as, quotes included.
std::string Written(std::string_view text) {
  std::array<char, 256> buffer{};
  Writer writer(buffer);
  writer.String(text);
  return std::string(writer.Written());
}

void TestLayout() {
  std::array<char, 256> buffer{};
  Writer writer(buffer);
  writer.BeginObject();
  writer.Key("a");
  writer.Integer(1);
  writer.Key("b");
  writer.BeginArray();
  writer.Bool(true);
  writer.Null();
  writer.String("x");
  writer.BeginObject();
  writer.EndObject();
  writer.EndArray();
  writer.Key("c");
  writer.BeginObject();
  writer.Key("d");
  writer.Integer(-5);
  writer.Key("e");
  writer.Bool(false);
  writer.EndObject();
  writer.EndObject();
  Check(!writer.Failed() && writer.Written() == R"({"a":1,"b":[true,null,"x",{}],"c":{"d":-5,"e":false}})", kName,
        "objects and arrays are written on one line, commas where they belong");
}

void TestIndented() {
  constexpr std::size_t kIndent = 2;
  std::array<char, 256> buffer{};
  Writer writer(buffer, kIndent);
  writer.BeginObject();
  writer.Key("a");
  writer.Integer(1);
  writer.Key("b");
  writer.BeginArray();
  writer.Bool(true);
  writer.Null();
  writer.String("x");
  writer.BeginObject();
  writer.EndObject();
  writer.EndArray();
  writer.Key("c");
  writer.BeginObject();
  writer.Key("d");
  writer.Integer(-5);
  writer.Key("e");
  writer.Bool(false);
  writer.EndObject();
  writer.Key("f");
  writer.BeginArray();
  writer.EndArray();
  writer.EndObject();
  // Python's json.dumps(..., indent=2) of the same value, byte for byte.
  Check(!writer.Failed() && writer.Written() == "{\n  \"a\": 1,\n  \"b\": [\n    true,\n    null,\n    \"x\",\n    {}\n  ],\n"
                                                "  \"c\": {\n    \"d\": -5,\n    \"e\": false\n  },\n  \"f\": []\n}",
        kName, "an indented writer puts each member and element on a line of its own, as Python's indent=2 does");
}

void TestNumbers() {
  std::array<char, 64> buffer{};
  Writer writer(buffer);
  writer.BeginArray();
  writer.Integer(0);
  writer.Integer(INT64_MAX);
  writer.Integer(INT64_MIN);
  writer.EndArray();
  Check(writer.Written() == "[0,9223372036854775807,-9223372036854775808]", kName, "whole numbers, to the 64-bit limits");
}

/// The text a number is written as by `Decimal()`.
std::string Decimal(double value, unsigned places) {
  std::array<char, 64> buffer{};
  Writer writer(buffer);
  writer.Decimal(value, places);
  return writer.Failed() ? std::string("failed") : std::string(writer.Written());
}

void TestDecimals() {
  Check(Decimal(52.1, 1) == "52.1" && Decimal(0.5, 2) == "0.50" && Decimal(2.0, 2) == "2.00", kName, "a number is written with exactly the places asked");
  Check(Decimal(135.04, 1) == "135.0" && Decimal(0.049, 1) == "0.0", kName, "a place that rounds to zero is still written");
  Check(Decimal(0.25, 1) == "0.3" && Decimal(0.35, 1) == "0.4" && Decimal(2.5, 0) == "3", kName, "a half rounds away from zero");
  Check(Decimal(-1.25, 2) == "-1.25" && Decimal(-0.04, 1) == "0.0" && Decimal(-0.06, 1) == "-0.1", kName, "a negative number keeps its sign unless it rounds to zero");
  Check(Decimal(7.0, 0) == "7" && Decimal(0.0, 3) == "0.000", kName, "no places writes no point");
  Check(Decimal(1.0, prvsly::json::kDecimalPlacesMax) == "1.000000" && Decimal(prvsly::json::kDecimalValueMax, 0) == "1000000000000", kName,
        "the most places and the largest number are written");
  Check(Decimal(1.0, prvsly::json::kDecimalPlacesMax + 1) == "failed", kName, "more places than the limit fail");
  Check(Decimal(prvsly::json::kDecimalValueMax * 2, 0) == "failed" && Decimal(-prvsly::json::kDecimalValueMax * 2, 0) == "failed", kName,
        "a number beyond the limit fails");
  Check(Decimal(std::numeric_limits<double>::quiet_NaN(), 1) == "failed" && Decimal(std::numeric_limits<double>::infinity(), 1) == "failed", kName,
        "a number JSON cannot hold fails");
  std::array<char, 64> buffer{};
  Writer writer(buffer);
  writer.BeginObject();
  writer.Key("a");
  writer.Decimal(1.5, 1);
  writer.Key("b");
  writer.Decimal(2.0, 2);
  writer.EndObject();
  Document document;
  Check(!writer.Failed() && writer.Written() == R"({"a":1.5,"b":2.00})" && document.Parse(writer.Written()), kName, "numbers join members with commas and the reader takes them");
}

void TestEscapes() {
  Check(Written("plain") == R"("plain")", kName, "plain text is written as it is");
  Check(Written("a\"b\\c") == R"("a\"b\\c")", kName, "a quote and a backslash are escaped");
  Check(Written("\n\r\t\b\f") == R"("\n\r\t\b\f")", kName, "the five named controls");
  Check(Written(std::string("\x01\x1f\x0b", 3)) == R"("\u0001\u001f\u000b")", kName, "any other control is \\u00xx in lower case");
  Check(Written(std::string("\0", 1)) == R"("\u0000")", kName, "a NUL is written as \\u0000");
  Check(Written("a/b\x7f") == "\"a/b\x7f\"", kName, "a slash and DEL stay as they are");
  Check(Written("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80") == "\"caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80\"", kName,
        "valid UTF-8 is written raw");
}

void TestInvalidUtf8() {
  Check(Written("a\xFF" "b") == "\"a\xEF\xBF\xBD" "b\"", kName, "a stray byte is written as U+FFFD");
  Check(Written("\xC3") == "\"\xEF\xBF\xBD\"" && Written("\xE2\x82") == "\"\xEF\xBF\xBD\xEF\xBF\xBD\"", kName,
        "a cut sequence is one U+FFFD a byte");
  Check(Written("\xED\xA0\x80") == "\"\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD\"", kName, "a surrogate is not written");
  Check(Written("\xEF\xBF\xBD") == "\"\xEF\xBF\xBD\"", kName, "a well-formed U+FFFD stays one");
}

void TestLimits() {
  std::array<char, 8> small{};
  Writer exact(small);
  exact.String("123456");
  Check(!exact.Failed() && exact.Written() == "\"123456\"", kName, "an answer that fills the buffer fits");
  Writer over(small);
  over.String("1234567");
  Check(over.Failed(), kName, "an answer one byte past the buffer fails");
  over.Integer(1);
  Check(over.Failed(), kName, "a writer that failed stays failed");
  std::array<char, 16> none{};
  Writer empty(std::span<char>{none}.first(0));
  empty.Null();
  Check(empty.Failed(), kName, "an empty buffer fails");
}

void TestMisuse() {
  const auto fails = [](auto &&use) {
    std::array<char, 64> buffer{};
    Writer writer(buffer);
    use(writer);
    return writer.Failed();
  };
  Check(fails([](Writer &w) { w.Key("a"); }), kName, "a key outside an object fails");
  Check(fails([](Writer &w) { w.BeginArray(); w.Key("a"); }), kName, "a key in an array fails");
  Check(fails([](Writer &w) { w.BeginObject(); w.Integer(1); }), kName, "a value in an object without a key fails");
  Check(fails([](Writer &w) { w.BeginObject(); w.Key("a"); w.Key("b"); }), kName, "two keys in a row fail");
  Check(fails([](Writer &w) { w.BeginObject(); w.Key("a"); w.EndObject(); }), kName, "an object closed after a key fails");
  Check(fails([](Writer &w) { w.EndObject(); }), kName, "a close without an open fails");
  Check(fails([](Writer &w) { w.BeginArray(); w.EndObject(); }), kName, "a close of the other kind fails");
  Check(fails([](Writer &w) { w.Null(); w.Null(); }), kName, "a second value at the top fails");
  Check(fails([](Writer &w) {
          for (std::size_t level = 0; level <= prvsly::json::kWriteDepthMax; ++level) {
            w.BeginArray();
          }
        }),
        kName, "more levels than the writer takes fail");
  Check(!fails([](Writer &w) {
          for (std::size_t level = 0; level < prvsly::json::kWriteDepthMax; ++level) {
            w.BeginArray();
          }
        }),
        kName, "but as many as the File Viewer's tree has write, more than the reader takes");
}

void TestRoundTrip() {
  const std::array<std::string, 5> texts = {"plain", "a\"b\\c/d\n\t\x01", "caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80", std::string("nul\0in", 6),
                                            "\xEF\xBF\xBD"};
  bool all = true;
  for (const std::string &text : texts) {
    std::array<char, 128> buffer{};
    Writer writer(buffer);
    writer.BeginObject();
    writer.Key(text);
    writer.String(text);
    writer.EndObject();
    Document document;
    std::array<char, 64> back{};
    const auto member = document.Parse(writer.Written()) ? document.Root().Member(text) : std::nullopt;
    const auto length = member ? member->Text(back) : std::nullopt;
    all = all && length && std::string_view(back.data(), *length) == text;
  }
  Check(all, kName, "what the writer writes, the reader reads back, as key and as value");
}

}  // namespace

int main() {
  TestLayout();
  TestIndented();
  TestNumbers();
  TestDecimals();
  TestEscapes();
  TestInvalidUtf8();
  TestLimits();
  TestMisuse();
  TestRoundTrip();
  return prvsly::test::Finish();
}
