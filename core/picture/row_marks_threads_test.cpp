//
// row_marks_threads_test.cpp
//
// Tests the marks on a picture's rows (core/picture/row_marks.hpp) with a
// thread on the host as each core: one thread stores a hundred thousand
// values into the rows of a picture and marks each row after its store, while
// the other keeps a copy of the picture, of which it reads again only the
// rows it finds marked. Once the storing thread is done and the reader has
// looked once more, the copy is the picture: no store was lost. Built with
// ThreadSanitizer, which reports any data race on the marks.
//
// The picture's cells are atomic here, so that the two threads may reach one
// at the same moment as two cores reach a byte of video memory.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/row_marks.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>

namespace {

using prvsly::test::Check;

/// The name the checks are reported under.
constexpr const char *kName = "row marks across threads";
/// The rows of the test's picture: `16`, few, so that the two threads meet
/// in a row often.
constexpr std::size_t kRows = 16;
/// The stores the storing thread makes: `100000`.
constexpr std::uint32_t kStores = 100000;
/// What a store's number is multiplied by to choose its row: `7`, which
/// shares no factor with `kRows`, so every row is stored into.
constexpr std::uint32_t kRowStep = 7;

/** @brief A picture of one value a row, the marks on its rows, and a reader's copy. */
struct Picture {
  /// Each row's value, which the storing thread writes; `0` at the start.
  std::array<std::atomic<std::uint32_t>, kRows> cells{};
  /// The marks on the rows; none at the start.
  prvsly::RowMarks<kRows> marks;
  /// The reader's copy, which only the reading thread touches; `0` at the start.
  std::array<std::uint32_t, kRows> copy{};

  /**
   * @brief Reads again every row that is marked; the reading thread.
   * @return How many rows it read, from `0` to `kRows`.
   */
  std::size_t ReadMarked() {
    std::size_t read = 0;
    for (std::size_t row = 0; row < kRows; ++row) {
      if (marks.Take(row)) {
        copy.at(row) = cells.at(row).load(std::memory_order_relaxed);
        ++read;
      }
    }
    return read;
  }
};

void TestNoStoreIsLost() {
  Picture picture;
  std::atomic<bool> done{false};
  std::thread storing([&picture, &done] {
    for (std::uint32_t store = 1; store <= kStores; ++store) {
      const std::size_t row = (store * kRowStep) % kRows;
      picture.cells.at(row).store(store, std::memory_order_relaxed);
      picture.marks.Set(row);
    }
    done.store(true, std::memory_order_release);
  });
  std::size_t read = 0;
  while (!done.load(std::memory_order_acquire)) {
    read += picture.ReadMarked();
  }
  storing.join();
  read += picture.ReadMarked();
  bool same = true;
  for (std::size_t row = 0; row < kRows; ++row) {
    same = same && picture.copy.at(row) == picture.cells.at(row).load(std::memory_order_relaxed);
  }
  Check(same, kName, "100000 stores across threads, and the reader's copy is the picture once it has looked a last time");
  Check(read >= kRows && read <= kStores, kName, "having read each row at least once and no row more often than it was stored into");
  Check(picture.ReadMarked() == 0, kName, "and with no mark left");
}

}  // namespace

int main() {
  TestNoStoreIsLost();
  return prvsly::test::Finish();
}
