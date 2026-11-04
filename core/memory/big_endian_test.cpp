//
// big_endian_test.cpp
//
// Tests the numbers in a span of bytes (core/memory/big_endian.hpp): each
// width read most significant byte first, written back the same way, from
// any place, and a number written only where it lies.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/big_endian.hpp"

#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using prvsly::LoadBigEndian;
using prvsly::StoreBigEndian;
using prvsly::test::Check;

constexpr const char *kName = "big endian";

/// A byte of a test's data.
constexpr std::byte B(unsigned value) {
  return static_cast<std::byte>(value);
}

void TestLoad() {
  const std::array<std::byte, 10> bytes{B(0xAA), B(0x01), B(0x02), B(0x03), B(0x04), B(0x05), B(0x06), B(0x07), B(0x08), B(0xBB)};
  const std::span<const std::byte> data{bytes};
  Check(LoadBigEndian<std::uint8_t>(data, 0) == 0xAA, kName, "one byte is itself");
  Check(LoadBigEndian<std::uint16_t>(data, 1) == 0x0102, kName, "16 bits, the first byte the high one");
  Check(LoadBigEndian<std::uint32_t>(data, 1) == 0x01020304U, kName, "32 bits, from a place that isn't a multiple of four");
  Check(LoadBigEndian<std::uint64_t>(data, 1) == 0x0102030405060708ULL, kName, "64 bits");
  Check(LoadBigEndian<std::uint32_t>(data, 6) == 0x060708BBU, kName, "a number may end at the last byte");
}

void TestStore() {
  std::array<std::byte, 8> bytes{};
  const std::span<std::byte> data{bytes};
  StoreBigEndian<std::uint32_t>(data, 2, 0xFFFF8F80U);
  Check(bytes[2] == B(0xFF) && bytes[3] == B(0xFF) && bytes[4] == B(0x8F) && bytes[5] == B(0x80), kName,
        "32 bits are written high byte first");
  Check(bytes[0] == B(0) && bytes[1] == B(0) && bytes[6] == B(0) && bytes[7] == B(0), kName, "and the bytes around them are left");
  StoreBigEndian<std::uint16_t>(data, 6, 0x1234);
  Check(LoadBigEndian<std::uint16_t>(data, 6) == 0x1234 && LoadBigEndian<std::uint32_t>(data, 2) == 0xFFFF8F80U, kName,
        "a number reads back as it was written");
  StoreBigEndian<std::uint64_t>(data, 0, 0x0102030405060708ULL);
  Check(LoadBigEndian<std::uint64_t>(data, 0) == 0x0102030405060708ULL, kName, "64 bits too");
}

}  // namespace

int main() {
  TestLoad();
  TestStore();
  return prvsly::test::Finish();
}
