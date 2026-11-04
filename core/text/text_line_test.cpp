//
// text_line_test.cpp
//
// Tests of core/text/text_line.* and copy_text.*: each type of part
// written as it should be, a line that is too long cut off, and text
// copied into a buffer, cut to fit with its NUL.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <span>
#include <string_view>

namespace {

constexpr const char *kName = "text line";

// Checks OK for WHAT, for this file's tests.
void Check(bool ok, const char *what) { prvsly::test::Check(ok, kName, what); }

void CheckText(const prvsly::TextLine &line, std::string_view expected, const char *what) {
  const bool ok = line.View() == expected && std::strlen(line.CString()) == expected.size();
  if (!ok) {
    std::printf("      got \"%s\", expected \"%.*s\"\n", line.CString(),
                static_cast<int>(expected.size()), expected.data());
  }
  Check(ok, what);
}

void TestParts() {
  using prvsly::Fixed;
  using prvsly::Hex;
  prvsly::TextLine line;
  line << "HDMI" << 1U << ", " << -5 << ' ' << Hex{0x3F400000};
  CheckText(line, "HDMI1, -5 3F400000", "text, unsigned, signed, a character and hexadecimal");

  CheckText(prvsly::TextLine{} << Hex{0xA, 4}, "000A", "hexadecimal padded to 4 digits");
  CheckText(prvsly::TextLine{} << Hex{0xAB, 30}, "0000000000" "0000000000" "00" "AB",
            "padding past 24 characters stops where it leaves the number's own digits room");
  CheckText(prvsly::TextLine{} << std::uint8_t{16}, "16", "a byte is a number, not a character");
  CheckText(prvsly::TextLine{} << std::numeric_limits<std::int64_t>::min(), "-9223372036854775808",
            "the most negative 64-bit number");
  CheckText(prvsly::TextLine{} << std::numeric_limits<std::uint64_t>::max(), "18446744073709551615",
            "the largest 64-bit number");

  CheckText(prvsly::TextLine{} << Fixed{60.37, 2}, "60.37", "60.37 with 2 decimals");
  CheckText(prvsly::TextLine{} << Fixed{205.0, 3}, "205.000", "205 with 3 decimals");
  CheckText(prvsly::TextLine{} << Fixed{2.5, 0}, "3", "2.5 rounded away from zero");
  CheckText(prvsly::TextLine{} << Fixed{-1.25, 1}, "-1.3", "-1.25 rounded away from zero");
  CheckText(prvsly::TextLine{} << Fixed{-0.004, 2}, "0.00", "a negative number that rounds to 0 has no sign");
  CheckText(prvsly::TextLine{} << Fixed{0.05, 2}, "0.05", "leading zeros after the point");
  CheckText(prvsly::TextLine{} << Fixed{std::nan(""), 2}, "nan", "not a number");
  CheckText(prvsly::TextLine{} << Fixed{-1e20, 2}, "-big", "too large to write");
}

void TestLength() {
  prvsly::TextLine line;
  constexpr int kTooLong = 300;
  for (int character = 0; character < kTooLong; character++) {
    line << 'x';
  }
  Check(line.View().size() == prvsly::TextLine::kLengthMax, "a long line is cut off at its limit");
  Check(std::strlen(line.CString()) == prvsly::TextLine::kLengthMax, "and stays terminated");
}

void TestCopy() {
  std::array<char, 6> out{'x', 'x', 'x', 'x', 'x', 'x'};
  prvsly::CopyText("abc", out);
  Check(std::string_view{out.data()} == "abc", "text copied with its NUL");
  prvsly::CopyText("abcdefgh", out);
  Check(std::string_view{out.data()} == "abcde", "cut to fit, the NUL last");
  prvsly::CopyText("xyz", std::span<char>{out.data(), 0});
  Check(std::string_view{out.data()} == "abcde", "a buffer of no bytes is left alone");
}

}  // namespace

int main() {
  TestParts();
  TestLength();
  TestCopy();
  return prvsly::test::Finish();
}
