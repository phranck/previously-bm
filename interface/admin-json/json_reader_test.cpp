//
// json_reader_test.cpp
//
// Tests the strict JSON reader the admin's request bodies go through
// (interface/admin-json/json_reader.hpp): what it reads, what it hands out,
// and each thing it refuses.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-json/json_reader.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::json::Document;
using prvsly::json::Kind;
using prvsly::json::Value;
using prvsly::test::Check;

constexpr const char *kName = "json reader";

/// Whether a body parses.
bool Parses(std::string_view text) {
  Document document;
  return document.Parse(text);
}

/// An array of zeros that takes `count` values, the array counted.
std::string Numbers(std::size_t count) {
  std::string text = "[";
  for (std::size_t index = 1; index < count; ++index) {
    text += index == 1 ? "0" : ",0";
  }
  return text + "]";
}

/// The text of a string value, or `"<none>"`.
std::string TextOf(const Value &value) {
  std::array<char, 64> buffer{};
  const auto length = value.Text(buffer);
  return length ? std::string(buffer.data(), *length) : std::string("<none>");
}

void TestValues() {
  Document document;
  Check(document.Parse(R"({"password": "hunter22", "n": 42, "ok": true, "no": false, "nothing": null, "list": [1, "a"]})"),
        kName, "an object of every kind parses");
  const Value root = document.Root();
  Check(root.GetKind() == Kind::kObject && root.Size() == 6, kName, "the root is an object of six members");
  Check(root.Member("password") && TextOf(*root.Member("password")) == "hunter22", kName, "a string member reads");
  Check(root.Member("n") && root.Member("n")->Integer() == 42, kName, "a number member reads");
  Check(root.Member("ok")->GetKind() == Kind::kTrue && root.Member("no")->GetKind() == Kind::kFalse &&
            root.Member("nothing")->GetKind() == Kind::kNull,
        kName, "the three words read");
  const std::optional<Value> list = root.Member("list");
  Check(list && list->GetKind() == Kind::kArray && list->Size() == 2 && list->At(0)->Integer() == 1 &&
            TextOf(*list->At(1)) == "a" && !list->At(2),
        kName, "an array's elements read, and one past the end is none");
  Check(!root.Member("absent") && !list->Member("n") && !root.Member("n")->Member("x"), kName,
        "no member of a missing key or of a value that is no object");
  Check(root.Member("list")->Size() == 2 && root.Member("n")->Size() == 0, kName, "a value that is no container has no size");
}

void TestWhitespaceAndTopLevel() {
  Check(Parses(" \t\r\n{ }\n ") && Parses("[]") && Parses("0") && Parses("\"x\"") && Parses("null"), kName,
        "blanks around a value, and a value that is no object, parse");
  Check(!Parses("") && !Parses("   ") && !Parses("\f{}") && !Parses("{} x") && !Parses("{}{}") && !Parses("1 2"), kName,
        "nothing, a form feed, and anything after the value are refused");
  Document document;
  Check(!document.Parse("{") && document.Root().GetKind() == Kind::kNull, kName, "a body that failed holds nothing");
}

void TestStrings() {
  Document document;
  Check(document.Parse(R"("a\"b\\c\/d\b\f\n\r\teé€😀")"), kName, "every escape parses");
  Check(TextOf(document.Root()) == "a\"b\\c/d\b\f\n\r\te\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80", kName,
        "escapes resolve, a surrogate pair is one 4-byte character");
  std::array<char, 1> one{};
  Check(document.Parse(R"("\u0000")") && document.Root().Text(one) == 1, kName, "\\u0000 is a byte of the text");
  Check(document.Parse("\"caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80\"") && TextOf(document.Root()) == "caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80",
        kName, "valid UTF-8 is read as it is");
  Check(!Parses(R"("\x41")") && !Parses(R"("\u12")") && !Parses(R"("\u12G4")") && !Parses(R"("\)") && !Parses(R"("abc)") &&
            !Parses("'a'"),
        kName, "an unknown escape, a short one, a bad hex digit, an open string and single quotes are refused");
  Check(!Parses(R"("\ud800")") && !Parses(R"("\udc00")") && !Parses(R"("\ud800A")") && !Parses(R"("\ud800x")"), kName,
        "a lone surrogate is refused, high or low");
  Check(!Parses("\"a\nb\"") && !Parses(std::string("\"a") + '\x1f' + "b\"") && !Parses(std::string("\"a") + '\0' + "b\""), kName,
        "a raw control character in a string is refused");
  Check(!Parses("\"\xFF\"") && !Parses("\"\xC0\x80\"") && !Parses("\"\xED\xA0\x80\"") && !Parses("\"\xE2\x82\"") &&
            !Parses("\"\xF4\x90\x80\x80\""),
        kName, "invalid UTF-8 is refused: a stray byte, overlong, a surrogate, a cut and past U+10FFFF");
  Check(!Parses("\xEF\xBB\xBF{}") && !Parses(std::string("\xFF\xFE{\0}\0", 6)), kName, "a byte order mark is refused");
}

void TestNumbers() {
  Document document;
  const auto integer = [&document](std::string_view text) {
    return document.Parse(text) ? document.Root().Integer() : std::optional<std::int64_t>{};
  };
  Check(integer("0") == 0 && integer("-0") == 0 && integer("7") == 7 && integer("-12") == -12, kName, "whole numbers read");
  Check(integer("9223372036854775807") == INT64_MAX && integer("-9223372036854775808") == INT64_MIN, kName,
        "the 64-bit limits read");
  Check(Parses("9223372036854775808") && !integer("9223372036854775808") && Parses("-9223372036854775809") &&
            !integer("-9223372036854775809"),
        kName, "a number past 64 bits is valid JSON and has no Integer()");
  Check(Parses("1.5") && !integer("1.5") && Parses("1e2") && !integer("1e2") && Parses("-0.0E-3") && !integer("-0.0E-3") &&
            Parses("1E+2") && Parses("100000000000000000000000000000.5e999"),
        kName, "a fraction or an exponent is valid and has no Integer()");
  Check(!Parses("01") && !Parses("-01") && !Parses("+1") && !Parses("1.") && !Parses(".5") && !Parses("-") && !Parses("1e") &&
            !Parses("1e+") && !Parses("0x10") && !Parses("1_000") && !Parses("NaN") && !Parses("Infinity") && !Parses("-Infinity"),
        kName, "a number outside the grammar is refused, NaN and Infinity too");
  Check(!Parses("tru") && !Parses("nul") && !Parses("True") && !Parses("falsey") && !Parses("nulll"), kName,
        "a word that is not true, false or null is refused");
  Check(!document.Parse("\"1\"") || !document.Root().Integer(), kName, "a string is no integer");
}

void TestStructure() {
  Check(!Parses(R"({"a":1,})") && !Parses("[1,]") && !Parses("[,1]") && !Parses("[1 2]") && !Parses(R"({"a" 1})") &&
            !Parses(R"({"a":})") && !Parses(R"({1:2})") && !Parses(R"({"a":1 "b":2})") && !Parses("[") && !Parses("]") &&
            !Parses("{]"),
        kName, "a trailing comma, a missing comma or colon or value, a number as key and a mismatched bracket are refused");
  Check(!Parses(R"({"a":1,"a":2})") && !Parses(R"({"a":1,"\u0061":2})") && !Parses(R"({"a":{"b":1,"b":2}})"), kName,
        "a duplicate key in an object is refused, also one written with an escape");
  Check(Parses(R"({"a":{"a":1},"b":{"a":2}})"), kName, "the same key in two objects is fine");
}

void TestLimits() {
  const auto nested = [](std::size_t levels) { return std::string(levels, '[') + std::string(levels, ']'); };
  Check(Parses(nested(prvsly::json::kDepthMax)) && !Parses(nested(prvsly::json::kDepthMax + 1)), kName,
        "8 levels parse, 9 are refused");
  Check(!Parses(nested(100000)), kName, "a hundred thousand levels are refused without running out of stack");
  Check(Parses(Numbers(prvsly::json::kNodesMax)) && !Parses(Numbers(prvsly::json::kNodesMax + 1)), kName,
        "256 values parse, 257 are refused");
  const auto string_of = [](std::size_t bytes) { return "\"" + std::string(bytes, 'a') + "\""; };
  Check(Parses(string_of(prvsly::json::kStringBytesMax)) && !Parses(string_of(prvsly::json::kStringBytesMax + 1)), kName,
        "a string of 4096 bytes parses, 4097 are refused");
  const auto keyed = [](std::size_t bytes) { return "{\"" + std::string(bytes, 'k') + "\":1}"; };
  Check(Parses(keyed(prvsly::json::kKeyBytesMax)) && !Parses(keyed(prvsly::json::kKeyBytesMax + 1)), kName,
        "a key of 128 bytes parses, 129 are refused");
  constexpr std::size_t kLongerStrings = prvsly::json::kStringBytesMax * 4;
  Document document;
  Check(document.Parse(string_of(kLongerStrings), kLongerStrings) && !document.Parse(string_of(kLongerStrings + 1), kLongerStrings),
        kName, "a document given a longer string limit takes strings up to it and refuses one past it");
  Check(!document.Parse(keyed(prvsly::json::kKeyBytesMax + 1), kLongerStrings), kName, "a longer string limit leaves the key limit");
  Check(document.Parse(R"("a\nb")") && document.Root().WrittenBytes() == 4 && Document{}.Root().WrittenBytes() == 0, kName,
        "a string's written bytes count its escapes as written, and a value that is no string has none");
}

void TestCapacity() {
  constexpr std::size_t kLarger = prvsly::json::kNodesMax * 2;
  prvsly::json::DocumentOf<kLarger> larger;
  Check(larger.Parse(Numbers(kLarger)) && larger.Root().Size() == kLarger - 1, kName,
        "a document with a larger table takes as many values as it holds");
  Check(!larger.Parse(Numbers(kLarger + 1)) && larger.Root().GetKind() == Kind::kNull, kName,
        "and refuses one more, holding nothing after");
  Check(larger.Capacity() == kLarger && Document{}.Capacity() == prvsly::json::kNodesMax, kName,
        "each document says how many values it holds, a request's 256");
}

void TestText() {
  Document document;
  Check(document.Parse(R"("abcd")"), kName, "a string to read");
  std::array<char, 4> exact{};
  std::array<char, 3> small{};
  Check(document.Root().Text(exact) == 4 && std::string_view(exact.data(), 4) == "abcd", kName, "a buffer of the text's size holds it");
  Check(!document.Root().Text(small), kName, "a smaller buffer is none");
  Check(document.Parse("5") && !document.Root().Text(exact), kName, "a number has no text");
}

void TestOnlyMembers() {
  Document document;
  const std::array<std::string_view, 1> allowed{"password"};
  Check(document.Parse(R"({"password":"x"})") && document.Root().OnlyMembers(allowed), kName, "an object with only a permitted key");
  Check(document.Parse("{}") && document.Root().OnlyMembers(allowed), kName, "an empty object has no other key");
  Check(document.Parse(R"({"password":"x","extra":1})") && !document.Root().OnlyMembers(allowed), kName, "another key is found");
  Check(document.Parse(R"({"pass\u0077ord":"x"})") && document.Root().OnlyMembers(allowed) && document.Root().Member("password"),
        kName, "a key is compared as it reads, not as it is written");
  Check(document.Parse("[]") && !document.Root().OnlyMembers(allowed), kName, "an array is no object");
}

}  // namespace

int main() {
  TestValues();
  TestWhitespaceAndTopLevel();
  TestStrings();
  TestNumbers();
  TestStructure();
  TestLimits();
  TestCapacity();
  TestText();
  TestOnlyMembers();
  return prvsly::test::Finish();
}
