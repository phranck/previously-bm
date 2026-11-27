//
// row_marks_test.cpp
//
// Tests the marks on a picture's rows (core/picture/row_marks.hpp) on one
// thread: a row is marked once stored into and no longer once taken, each
// row on its own, and a row past the last is no row.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/row_marks.hpp"
#include "core/testing/check.hpp"

#include <cstddef>

namespace {

using prvsly::test::Check;

/// The name the checks are reported under.
constexpr const char *kName = "row marks";
/// The rows of the test's picture: `8`.
constexpr std::size_t kRows = 8;
/// A row in the middle that the test stores into: `3`.
constexpr std::size_t kStoredRow = 3;
/// How far past the last row the test reaches: `100` rows.
constexpr std::size_t kFarPast = 100;

void TestSetAndTake() {
  prvsly::RowMarks<kRows> marks;
  Check(!marks.Take(0) && !marks.Take(kRows - 1), kName, "no row is marked at the start");
  marks.Set(kStoredRow);
  Check(!marks.Take(kStoredRow - 1) && !marks.Take(kStoredRow + 1), kName, "a store marks no row beside its own");
  Check(marks.Take(kStoredRow), kName, "the row stored into is marked");
  Check(!marks.Take(kStoredRow), kName, "and no longer once taken");
  marks.Set(kStoredRow);
  marks.Set(kStoredRow);
  Check(marks.Take(kStoredRow) && !marks.Take(kStoredRow), kName, "two stores into a row are one mark");
  marks.Set(0);
  marks.Set(kRows - 1);
  Check(marks.Take(0) && marks.Take(kRows - 1), kName, "the first and the last row have marks of their own");
}

void TestPastTheLastRow() {
  prvsly::RowMarks<kRows> marks;
  marks.Set(kRows);
  marks.Set(kRows + kFarPast);
  Check(!marks.Take(kRows) && !marks.Take(kRows + kFarPast), kName, "a row past the last is never marked");
  bool none = true;
  for (std::size_t row = 0; row < kRows; ++row) {
    none = none && !marks.Take(row);
  }
  Check(none, kName, "and a store past it marks no row of the picture");
}

}  // namespace

int main() {
  TestSetAndTake();
  TestPastTheLastRow();
  return prvsly::test::Finish();
}
