//
// utf8_test.cpp
//
// Tests reading UTF-8 a code point at a time (core/text/utf8.hpp): ASCII,
// two, three and four byte sequences, and every malformed one, which reads
// as U+FFFD and takes one byte, as a browser shows it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/utf8.hpp"

#include <array>
#include <string>
#include <string_view>

namespace {

using prvsly::CountCodePoints;
using prvsly::EncodeUtf8;
using prvsly::IsContinuationByte;
using prvsly::IsMalformed;
using prvsly::IsScalarValue;
using prvsly::NextCodePoint;
using prvsly::test::Check;

constexpr const char *kName = "utf-8";

/**
 * @brief Whether a text's first code point reads as expected.
 * @param text The text.
 * @param code_point The code point expected.
 * @param bytes The bytes it should take.
 * @return True if both are so.
 */
bool Reads(std::string_view text, char32_t code_point, std::size_t bytes) {
  const prvsly::Utf8Step step = NextCodePoint(text);
  return step.code_point == code_point && step.bytes == bytes;
}

void TestWellFormed() {
  Check(Reads("A", U'A', 1), kName, "ASCII is one byte");
  Check(Reads("\xC3\xA4" "b", U'ä', 2), kName, "a two byte sequence, an umlaut");
  Check(Reads("\xE2\x80\x9C", U'“', 3), kName, "a three byte sequence, a quotation mark");
  Check(Reads("\xF0\x9F\x98\x80", U'\U0001F600', 4), kName, "a four byte sequence");
  Check(NextCodePoint("").bytes == 0, kName, "an empty text has none");
}

void TestMalformed() {
  Check(Reads("\x80", prvsly::kReplacementCharacter, 1), kName, "a continuation byte alone");
  Check(Reads("\xC3", prvsly::kReplacementCharacter, 1), kName, "a sequence cut short");
  Check(Reads("\xC3" "A", prvsly::kReplacementCharacter, 1), kName, "a sequence broken off");
  Check(Reads("\xC0\x80", prvsly::kReplacementCharacter, 1), kName, "an overlong encoding");
  Check(Reads("\xED\xA0\x80", prvsly::kReplacementCharacter, 1), kName, "a surrogate");
  Check(Reads("\xF4\x90\x80\x80", prvsly::kReplacementCharacter, 1), kName, "a code point past U+10FFFF");
  Check(Reads("\xFF", prvsly::kReplacementCharacter, 1), kName, "a byte UTF-8 never has");
}

/**
 * @brief The bytes a code point is written as.
 * @param code_point The code point.
 * @return Its UTF-8, as text.
 */
std::string Encoded(char32_t code_point) {
  std::array<char, prvsly::kUtf8BytesMax> out{};
  const std::size_t bytes = EncodeUtf8(code_point, out);
  return std::string(out.data(), bytes);
}

void TestEncoding() {
  Check(Encoded(U'A') == "A" && Encoded(U'\0') == std::string(1, '\0'), kName, "ASCII is one byte");
  Check(Encoded(U'ä') == "\xC3\xA4" && Encoded(U'\u07FF') == "\xDF\xBF", kName, "up to U+07FF is two bytes");
  Check(Encoded(U'“') == "\xE2\x80\x9C" && Encoded(U'\u0800') == "\xE0\xA0\x80" && Encoded(U'\uFFFF') == "\xEF\xBF\xBF", kName,
        "up to U+FFFF is three bytes");
  Check(Encoded(U'\U0001F600') == "\xF0\x9F\x98\x80" && Encoded(U'\U0010FFFF') == "\xF4\x8F\xBF\xBF", kName,
        "up to U+10FFFF is four bytes");
  Check(Encoded(0xD800) == "\xEF\xBF\xBD" && Encoded(0x110000) == "\xEF\xBF\xBD", kName,
        "a surrogate or a code point past U+10FFFF is written as U+FFFD");
  for (const char32_t code_point : {U'A', U'ä', U'“', U'\U0001F600', U'\uFFFD'}) {
    const std::string bytes = Encoded(code_point);
    const prvsly::Utf8Step step = NextCodePoint(bytes);
    Check(step.code_point == code_point && step.bytes == bytes.size(), kName, "what is written reads back");
  }
}

void TestMalformedTest() {
  Check(!IsMalformed(NextCodePoint("\xEF\xBF\xBD")), kName, "a written U+FFFD is no malformed sequence");
  Check(IsMalformed(NextCodePoint("\xFF")) && IsMalformed(NextCodePoint("\xC3")) && !IsMalformed(NextCodePoint("A")) &&
            !IsMalformed(NextCodePoint("")),
        kName, "a malformed sequence is told from a well-formed one, and from nothing");
}

void TestCounting() {
  Check(CountCodePoints("") == 0 && CountCodePoints("abc") == 3, kName, "ASCII counts a code point a byte");
  Check(CountCodePoints("a\xC3\xA4\xE2\x82\xAC\xF0\x9F\x98\x80") == 4, kName, "a sequence counts once, whatever its bytes");
  Check(CountCodePoints("\xFF\xFF") == 2, kName, "a malformed byte counts once");
}

/** @brief Tests which code points UTF-8 holds: none past U+10FFFF and no surrogate. */
void TestScalarValues() {
  Check(IsScalarValue(U'\0') && IsScalarValue(0xD7FF) && IsScalarValue(0xE000) && IsScalarValue(U'\U0010FFFF'), kName,
        "the code points beside the surrogates and the last are scalar values");
  Check(!IsScalarValue(0xD800) && !IsScalarValue(0xDFFF) && !IsScalarValue(0x110000), kName,
        "a surrogate and a code point past U+10FFFF are none");
}

/** @brief Tests which bytes continue a code point. */
void TestContinuationBytes() {
  Check(IsContinuationByte('\x80') && IsContinuationByte('\xBF'), kName, "10xxxxxx continues a code point");
  Check(!IsContinuationByte('A') && !IsContinuationByte('\x7F') && !IsContinuationByte('\xC0') && !IsContinuationByte('\xFF'),
        kName, "an ASCII byte and a first byte do not");
}

}  // namespace

int main() {
  TestWellFormed();
  TestMalformed();
  TestEncoding();
  TestMalformedTest();
  TestCounting();
  TestScalarValues();
  TestContinuationBytes();
  return prvsly::test::Finish();
}
