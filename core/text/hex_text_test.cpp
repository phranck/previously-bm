/**
 * @file hex_text_test.cpp
 * @brief Tests bytes written as hexadecimal text and read back (`hex_text.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace {

using prvsly::ReadHex;
using prvsly::WriteHex;
using prvsly::test::Check;

constexpr const char *kName = "hex text";

void TestWrite() {
  const std::array<std::uint8_t, 4> bytes{0x00, 0x0f, 0xa5, 0xff};
  std::array<char, 8> text{};
  Check(WriteHex(bytes, text) && std::string_view(text.data(), text.size()) == "000fa5ff", kName, "every byte is two lower-case digits");
  std::array<char, 7> short_text{};
  Check(!WriteHex(bytes, short_text), kName, "a buffer of the wrong size takes nothing");
  std::array<char, 9> long_text{};
  Check(!WriteHex(bytes, long_text), kName, "and so does one that is too large");
  Check(WriteHex(std::span<const std::uint8_t>{}, std::span<char>{}), kName, "no bytes are no digits");
}

void TestRead() {
  std::array<std::uint8_t, 4> bytes{};
  Check(ReadHex("000fa5ff", bytes) && bytes == std::array<std::uint8_t, 4>{0x00, 0x0f, 0xa5, 0xff}, kName, "lower-case digits read back");
  Check(!ReadHex("000FA5FF", bytes), kName, "upper case is refused, since every writer here writes lower case");
  Check(!ReadHex("000fa5f", bytes) && !ReadHex("000fa5ff00", bytes) && !ReadHex("", bytes), kName, "a text of the wrong length is refused");
  Check(!ReadHex("000fa5fg", bytes) && !ReadHex("000fa5f ", bytes) && !ReadHex("0x0fa5ff", bytes), kName, "a character that is no hex digit is refused");
  std::array<std::uint8_t, 4> other{1, 2, 3, 4};
  Check(!ReadHex("00zz0000", other) && other == std::array<std::uint8_t, 4>{1, 2, 3, 4}, kName, "a refusal leaves the bytes as they were");
  Check(ReadHex("", std::span<std::uint8_t>{}), kName, "no digits are no bytes");
}

void TestRoundTrip() {
  std::array<std::uint8_t, 256> all{};
  for (std::size_t index = 0; index < all.size(); ++index) {
    all.at(index) = static_cast<std::uint8_t>(index);
  }
  std::array<char, 512> text{};
  std::array<std::uint8_t, 256> back{};
  Check(WriteHex(all, text) && ReadHex(std::string_view(text.data(), text.size()), back) && back == all, kName, "all 256 byte values survive a round trip");
}

}  // namespace

int main() {
  TestWrite();
  TestRead();
  TestRoundTrip();
  return prvsly::test::Finish();
}
