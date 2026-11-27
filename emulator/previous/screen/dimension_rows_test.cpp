//
// dimension_rows_test.cpp
//
// Tests the marks on the rows of the NeXTdimension's picture
// (emulator/previous/screen/dimension_rows.hpp): a store marks the row its
// bytes lie in, a store of four or eight bytes at a row's end marks the next
// row as well, an aligned store of sixteen bytes only its own, a store past
// the shown rows marks none, and the board's start marks every row.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/screen/dimension_rows.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using prvsly::DimensionRows;
using prvsly::kDimensionLineBytes;
using prvsly::kNextScreenHeight;
using prvsly::MarkDimensionStore;
using prvsly::test::Check;

/// The name the checks are reported under.
constexpr const char *kName = "dimension rows";
/// The video memory of one NeXTdimension: `0x400000` bytes, as
/// `ND_VRAM_SIZE` in Previous's `src/dimension/nd_mem.cpp`.
constexpr std::uint32_t kVideoBytes = 0x400000;
/// The bytes of a 32-bit store: `4`.
constexpr std::uint32_t kLongBytes = 4;
/// The bytes of a byte store: `1`.
constexpr std::uint32_t kByteBytes = 1;
/// The bytes of a 64-bit store the i860 makes in place: `8`.
constexpr std::uint32_t kDoubleBytes = 8;
/// The bytes of a 128-bit store the i860 makes in place: `16`.
constexpr std::uint32_t kQuadBytes = 16;
/// A row in the middle the test stores into: `5`.
constexpr std::size_t kMiddleRow = 5;
/// The offset of the last byte of row `0`: `4607`.
constexpr std::uint32_t kRowEnd = kDimensionLineBytes - 1;

/**
 * @brief Takes every mark, so each case starts without any.
 * @return The rows that were marked, `0` to `kNextScreenHeight`.
 */
std::size_t TakeAll() {
  std::size_t marked = 0;
  for (std::size_t row = 0; row < kNextScreenHeight; ++row) {
    marked += DimensionRows().Take(row) ? 1 : 0;
  }
  return marked;
}

void TestStores() {
  (void)TakeAll();
  MarkDimensionStore(kMiddleRow * kDimensionLineBytes, kLongBytes);
  Check(DimensionRows().Take(kMiddleRow) && TakeAll() == 0, kName, "a store marks the row it went to and no other");
  MarkDimensionStore(kRowEnd - 1, kLongBytes);
  Check(DimensionRows().Take(0) && DimensionRows().Take(1) && TakeAll() == 0, kName,
        "four bytes at a row's last bytes mark the next row as well");
  MarkDimensionStore(kRowEnd, kByteBytes);
  Check(DimensionRows().Take(0) && TakeAll() == 0, kName, "and a byte at a row's last byte only that row");
  MarkDimensionStore(kDimensionLineBytes - kLongBytes, kDoubleBytes);
  Check(DimensionRows().Take(0) && DimensionRows().Take(1) && TakeAll() == 0, kName, "eight bytes from a row's last four mark the next row as well");
  MarkDimensionStore(kDimensionLineBytes - kQuadBytes, kQuadBytes);
  Check(DimensionRows().Take(0) && TakeAll() == 0, kName, "sixteen bytes at a row's last sixteen, as the i860 stores them aligned, mark only that row");
  MarkDimensionStore(kMiddleRow * kDimensionLineBytes, 0);
  Check(TakeAll() == 0, kName, "a store of no bytes marks nothing");
  MarkDimensionStore(kNextScreenHeight * kDimensionLineBytes, kLongBytes);
  Check(TakeAll() == 0, kName, "a store past the shown rows marks none");
}

void TestStart() {
  (void)TakeAll();
  MarkDimensionStore(0, kVideoBytes);
  Check(TakeAll() == kNextScreenHeight, kName, "the board's start marks every row");
}

}  // namespace

int main() {
  TestStores();
  TestStart();
  return prvsly::test::Finish();
}
