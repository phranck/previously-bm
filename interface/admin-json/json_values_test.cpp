//
// json_values_test.cpp
//
// Tests how the admin's routes read a request's strings and hand a value back
// (interface/admin-json/json_values.hpp): the text of a string member, and each
// kind of value echoed as the Python admin echoes it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::json::Document;
using prvsly::json::TextOf;
using prvsly::json::Value;
using prvsly::json::WriteEchoed;
using prvsly::json::Writer;
using prvsly::test::Check;

/// The name the checks of this test report under.
constexpr const char *kName = "json values";

/// The room an echoed value is written into, in bytes: `64`, more than any value of these tests takes.
constexpr std::size_t kEchoBytes = 64;

/**
 * @brief The member `value` of a document, echoed as `WriteEchoed()` writes it.
 * @param text A JSON object; `{}` for a member that is not there.
 * @return What the writer wrote, or `failed` where the document did not parse or the writer failed.
 */
std::string Echoed(std::string_view text) {
  Document document;
  if (!document.Parse(text)) {
    return "failed";
  }
  std::array<char, kEchoBytes> buffer{};
  Writer writer(buffer);
  WriteEchoed(writer, document.Root().Member("value"));
  return writer.Failed() ? std::string("failed") : std::string(writer.Written());
}

/**
 * @brief The text of the member `value` of a document, as `TextOf()` reads it.
 * @param text A JSON object; `{}` for a member that is not there.
 * @return The text, or `std::nullopt` where the member is not there, is no string, or the document did not parse.
 */
std::optional<std::string> TextOfValue(std::string_view text) {
  Document document;
  if (!document.Parse(text)) {
    return std::nullopt;
  }
  return TextOf(document.Root().Member("value"));
}

void TestTextOf() {
  Check(TextOfValue(R"({"value":"a\"bé"})") == std::optional<std::string>("a\"b\xC3\xA9"), kName, "a string's text comes back with its escapes resolved");
  Check(TextOfValue(R"({"value":""})") == std::optional<std::string>(""), kName, "an empty string is a text, not none");
  Check(!TextOfValue("{}") && !TextOfValue(R"({"value":1})") && !TextOfValue(R"({"value":null})") && !TextOfValue(R"({"value":["a"]})"), kName,
        "a member that is not there, or is no string, has no text");
  Check(!TextOf(std::optional<Value>{}), kName, "and neither has no value at all");
}

void TestWriteEchoed() {
  Check(Echoed("{}") == "null" && Echoed(R"({"value":null})") == "null", kName, "nothing sent and null come back as null");
  Check(Echoed(R"({"value":true})") == "true" && Echoed(R"({"value":false})") == "false", kName, "true and false come back as they were sent");
  Check(Echoed(R"({"value":-12})") == "-12", kName, "a whole number comes back as it was sent");
  Check(Echoed(R"({"value":"name"})") == R"("name")", kName, "a string comes back as it was sent");
  Check(Echoed(R"({"value":[1]})") == "null" && Echoed(R"({"value":{"a":1}})") == "null" && Echoed(R"({"value":1.5})") == "null", kName,
        "an array, an object and a number with a fraction come back as null, since no name or identifier is one");
}

}  // namespace

int main() {
  TestTextOf();
  TestWriteEchoed();
  return prvsly::test::Finish();
}
