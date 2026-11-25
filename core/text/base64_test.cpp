//
// base64_test.cpp
//
// Tests base64 (core/text/base64.hpp) against RFC 4648 section 10's examples
// and against every byte value.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/base64.hpp"
#include "core/text/text_bytes.hpp"

#include <array>
#include <string>

namespace {

using prvsly::Base64Encoded;
using prvsly::Base64Length;
using prvsly::BytesOfText;
using prvsly::test::Check;

/// The test's name in its report: `"base64"`.
constexpr const char *kName = "base64";

/// How many byte values there are: `256`.
constexpr std::size_t kByteValues = 256;

/**
 * @brief The base64 of a text.
 * @param text Any text.
 * @return Its base64.
 */
std::string Encoded(const std::string &text) { return Base64Encoded(BytesOfText(text)); }

/** @brief RFC 4648 section 10's examples, which cover every amount of padding. */
void TestRfcExamples() {
  Check(Encoded("").empty() && Encoded("f") == "Zg==" && Encoded("fo") == "Zm8=" && Encoded("foo") == "Zm9v", kName,
        "none, one, two and three bytes");
  Check(Encoded("foob") == "Zm9vYg==" && Encoded("fooba") == "Zm9vYmE=" && Encoded("foobar") == "Zm9vYmFy", kName,
        "four, five and six bytes");
}

/** @brief Every byte value, and the two characters past the letters and digits. */
void TestEveryByte() {
  std::array<std::uint8_t, kByteValues> bytes{};
  for (std::size_t index = 0; index < bytes.size(); ++index) {
    bytes.at(index) = static_cast<std::uint8_t>(index);
  }
  const std::string text = Base64Encoded(bytes);
  Check(text.size() == Base64Length(kByteValues) && text.starts_with("AAECAwQFBgcI") && text.ends_with("fr7/P3+/w=="), kName,
        "the bytes 0 to 255 encode as Python's base64 has them");
  const std::array<std::uint8_t, 3> high{0xFB, 0xFF, 0xBF};
  Check(Base64Encoded(high) == "+/+/", kName, "bits that are all ones in places write '+' and '/'");
  Check(Base64Length(0) == 0 && Base64Length(1) == 4 && Base64Length(3) == 4 && Base64Length(4) == 8, kName,
        "the length counts started groups");
}

}  // namespace

int main() {
  TestRfcExamples();
  TestEveryByte();
  return prvsly::test::Finish();
}
