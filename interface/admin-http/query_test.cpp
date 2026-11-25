/**
 * @file query_test.cpp
 * @brief Tests how a request's query is read (`query.hpp`): the value of a key as it is written, and a value as a browser encoded it, decoded into a text or into a buffer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-http/query.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::http::FormDecoded;
using prvsly::http::QueryValue;
using prvsly::test::Check;

constexpr const char *kName = "query";
constexpr std::size_t kTextRoom = 16;  ///< The bytes `QueryText()` is given to write into: `16`, so the last check of `TestTexts()` finds a text that fills it.

void TestKeys() {
  Check(QueryValue("usage=4&id=7", "id") == "7" && QueryValue("id=7&usage=4", "id") == "7", kName, "a key with a value, anywhere");
  Check(QueryValue("usage=4&id", "id") == "" && QueryValue("id=", "id") == "", kName, "a key without a value, or an empty one, has an empty value");
  Check(!QueryValue("usage=4", "id") && !QueryValue("idx=7", "id") && !QueryValue("xid=7", "id") && !QueryValue("", "id") && !QueryValue("usage=id", "id"), kName,
        "no other key, and no value, names it");
  Check(QueryValue("id=1&id=2", "id") == "1", kName, "the first of a key sent twice counts");
  Check(QueryValue("banks=16%2C16%2C0%2C0", "banks") == "16%2C16%2C0%2C0", kName, "the value is given as it is written, not decoded");
}

void TestDecoding() {
  Check(FormDecoded("16%2C16%2C0%2C0") == "16,16,0,0", kName, "an escape is the byte its two hex digits name");
  Check(FormDecoded("%2c") == "," && FormDecoded("%e2%82%ac") == "\xe2\x82\xac", kName, "in either case, and byte by byte");
  Check(FormDecoded("with-rom") == "with-rom" && FormDecoded("").empty(), kName, "text without an escape stays as it is");
  Check(FormDecoded("a+b") == "a b", kName, "a plus is a space, as a form writes it");
  Check(FormDecoded("100%") == "100%" && FormDecoded("%G1") == "%G1" && FormDecoded("%4") == "%4" && FormDecoded("%%41") == "%A", kName,
        "a percent sign without two hex digits after it stays as it is");
  Check(FormDecoded("%00") == std::string(1, '\0'), kName, "and an escaped nul is a byte like any other");
}

/** @brief A path's escapes, read and written as Python's `unquote()` and `quote()` read and write them. */
void TestPathEscapes() {
  using prvsly::http::PercentDecoded;
  using prvsly::http::PercentEncoded;
  Check(PercentDecoded("a+b%28c%29") == "a+b(c)" && PercentDecoded("%e2%82%ac") == "\xe2\x82\xac", kName,
        "a path's plus stays a plus, and its escapes are their bytes");
  Check(PercentDecoded("100%") == "100%" && PercentDecoded("%G1") == "%G1", kName, "a path's lone percent sign stays as it is");
  Check(PercentEncoded("NeXTSTEP CD Folio_thumb.jpg") == "NeXTSTEP%20CD%20Folio_thumb.jpg" &&
            PercentEncoded("1neb  front_thumb.jpg") == "1neb%20%20front_thumb.jpg",
        kName, "a space is written %20");
  Check(PercentEncoded("a/b~c+d(e)\xC3\xA9") == "a/b~c%2Bd%28e%29%C3%A9", kName,
        "a slash and a tilde stay, every other mark and every byte past ASCII is escaped in upper case");
  Check(PercentDecoded(PercentEncoded("x y%z")) == "x y%z", kName, "what is written reads back");
}

void TestTexts() {
  std::array<char, kTextRoom> out{};
  const auto text = [&out](std::string_view query, std::string_view key) -> std::optional<std::string_view> {
    const std::optional<std::size_t> length = prvsly::http::QueryText(query, key, out);
    return length ? std::optional<std::string_view>(std::string_view(out.data(), *length)) : std::nullopt;
  };
  Check(text("name=Screen%2011.png", "name") == "Screen 11.png" && text("name=a+b", "name") == "a b", kName, "a text's escapes and its plus signs are what they stand for");
  Check(text("name=%2e%2E%2f", "name") == "../" && text("name=%41", "name") == "A", kName, "an escape's digits in either case");
  Check(text("name=", "name") == "" && text("other=1&name=x", "name") == "x", kName, "an empty value, and a key after another");
  Check(!text("other=1", "name"), kName, "no text for a missing key");
  Check(text("name=%4", "name") == "%4" && text("name=%zz", "name") == "%zz" && text("name=%", "name") == "%", kName, "a percent sign without two hex digits after it stays as it is");
  Check(text("name=0123456789abcdef", "name") == "0123456789abcdef" && !text("name=0123456789abcdefg", "name"), kName, "a text that fills its room, and none for one that does not fit");
}

}  // namespace

int main() {
  TestKeys();
  TestDecoding();
  TestPathEscapes();
  TestTexts();
  return prvsly::test::Finish();
}
