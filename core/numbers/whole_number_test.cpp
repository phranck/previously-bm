//
// whole_number_test.cpp
//
// Tests how a text becomes a whole number (core/numbers/whole_number.hpp):
// all of the text is the number, in the base asked for, and nothing else.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/numbers/whole_number.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using prvsly::DecimalOrHexNumber;
using prvsly::WholeNumber;
using prvsly::test::Check;

constexpr const char *kName = "whole number";

void TestDecimal() {
  Check(WholeNumber<int>("42") == 42 && WholeNumber<int>("0") == 0 && WholeNumber<int>("010") == 10, kName,
        "decimal digits, a leading 0 included");
  Check(WholeNumber<int>("-4096") == -4096, kName, "a signed number takes a '-'");
  Check(!WholeNumber<unsigned>("-1") && !WholeNumber<std::size_t>("-0"), kName, "an unsigned number takes none");
  Check(!WholeNumber<int>("") && !WholeNumber<int>(" 4") && !WholeNumber<int>("4 ") && !WholeNumber<int>("+4") &&
            !WholeNumber<int>("4x") && !WholeNumber<int>("1_000") && !WholeNumber<int>("-"),
        kName, "nothing else: empty, blanks, a '+', a tail, a separator or a '-' alone");
}

void TestRange() {
  Check(WholeNumber<std::uint8_t>("255") == 255 && !WholeNumber<std::uint8_t>("256"), kName, "the type's largest, and past it");
  Check(!WholeNumber<long>("99999999999999999999"), kName, "a number the type can't hold");
}

void TestBase() {
  Check(WholeNumber<unsigned>("ff", 16) == 255 && WholeNumber<unsigned>("FF", 16) == 255, kName, "hexadecimal in either case");
  Check(!WholeNumber<unsigned>("0xff", 16) && !WholeNumber<unsigned>("g", 16), kName, "a base takes its digits alone");
}

void TestDecimalOrHex() {
  Check(DecimalOrHexNumber<long>("42") == 42 && DecimalOrHexNumber<long>("-4096") == -4096, kName, "decimal, and negative with a '-'");
  Check(DecimalOrHexNumber<long>("0x1F") == 31 && DecimalOrHexNumber<long>("0XFF") == 255, kName, "hexadecimal after 0x or 0X");
  Check(DecimalOrHexNumber<long>("010") == 10, kName, "a leading 0 is decimal, not octal");
  Check(!DecimalOrHexNumber<long>("0x") && !DecimalOrHexNumber<long>("-0x1") && !DecimalOrHexNumber<long>("0x-1") &&
            !DecimalOrHexNumber<long>("0x 1") && !DecimalOrHexNumber<long>("1x1"),
        kName, "no 0x without digits, none after a '-', and no sign in its digits");
}

}  // namespace

int main() {
  TestDecimal();
  TestRange();
  TestBase();
  TestDecimalOrHex();
  return prvsly::test::Finish();
}
