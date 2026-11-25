/**
 * @file text_bytes_test.cpp
 * @brief Tests a text seen as bytes and bytes seen as a text (`text_bytes.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/text_bytes.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace {

using prvsly::BytesOfText;
using prvsly::CharsOfBytes;
using prvsly::TextOfBytes;
using prvsly::test::Check;

constexpr const char *kName = "text bytes";

void TestViews() {
  constexpr std::string_view kText = "a\xc3\xa4z";
  const std::span<const std::uint8_t> bytes = BytesOfText(kText);
  Check(bytes.size() == kText.size() && bytes[0] == 'a' && bytes[1] == 0xc3 && bytes[2] == 0xa4 && bytes[3] == 'z', kName, "a text has the bytes of its characters");
  Check(TextOfBytes(bytes) == kText && TextOfBytes(bytes).data() == kText.data(), kName, "the bytes are the same memory as the text");
  Check(BytesOfText("").empty() && TextOfBytes({}).empty(), kName, "nothing is nothing");
  const std::array<std::uint8_t, 3> raw{0x00, 0x80, 0xff};
  Check(TextOfBytes(raw).size() == 3 && static_cast<unsigned char>(TextOfBytes(raw)[2]) == 0xff, kName, "bytes that are no text stay what they are");
  std::array<std::byte, 2> filled{};
  const std::span<char> chars = CharsOfBytes(filled);
  chars[1] = 'q';
  Check(chars.size() == 2 && static_cast<void *>(chars.data()) == static_cast<void *>(filled.data()) && filled[1] == std::byte{'q'}, kName,
        "characters written into bytes are those bytes");
}

}  // namespace

int main() {
  TestViews();
  return prvsly::test::Finish();
}
