//
// next_rows_test.cpp
//
// Tests a list's chosen row and its scrolling (core/next/next_rows.hpp):
// where an up or down key moves the choice from nothing and from a row, that
// it stops at either end, that a choice scrolls just far enough into sight,
// that the scroller's arrows scroll a row at a time to the list's ends, and
// that a row the list doesn't have is not chosen.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_rows.hpp"

#include "core/testing/check.hpp"

#include <cstddef>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next rows";

/// How many rows the test list has.
constexpr std::size_t kRows = 9;
/// How many it shows at once.
constexpr std::size_t kInView = 4;
/// The test list.
constexpr next::RowList kList{.rows = kRows, .in_view = kInView};

void TestToward() {
  next::RowChoice choice;
  Check(!choice.Chosen() && choice.Top() == 0, kName, "nothing is chosen at the start, the list at its top");
  Check(choice.Toward(next::Move::Down, kRows) == 0 && choice.Toward(next::Move::Up, kRows) == kRows - 1, kName,
        "from nothing, down goes to the first row and up to the last");
  Check(!choice.Toward(next::Move::Left, kRows) && !choice.Toward(next::Move::Right, kRows) && !choice.Toward(next::Move::Down, 0),
        kName, "a move that is no up or down, and a list without rows, go nowhere");
  Check(choice.Pick(0, kList) && !choice.Toward(next::Move::Up, kRows) && choice.Toward(next::Move::Down, kRows) == 1, kName,
        "the first row stays where up would leave it");
  Check(choice.Pick(kRows - 1, kList) && !choice.Toward(next::Move::Down, kRows) && choice.Toward(next::Move::Up, kRows) == kRows - 2,
        kName, "and the last where down would");
}

void TestPickAndStep() {
  next::RowChoice choice;
  Check(!choice.Pick(kRows, kList) && !choice.Chosen(), kName, "a row the list doesn't have is not chosen");
  Check(choice.Pick(2, kList) && choice.Chosen() == 2 && choice.Top() == 0, kName, "a row in sight is chosen without scrolling");
  Check(choice.Pick(kInView, kList) && choice.Top() == 1, kName, "one just below the last row in sight scrolls one row");
  Check(choice.Pick(0, kList) && choice.Top() == 0, kName, "and one above the first brings the top back");
  choice.Clear();
  for (std::size_t step = 0; step < kRows; ++step) {
    static_cast<void>(choice.Step(next::Move::Down, kList));
  }
  Check(choice.Chosen() == kRows - 1 && choice.Top() == kRows - kInView && !choice.Step(next::Move::Down, kList), kName,
        "down moves the choice row by row to the last, scrolling it into sight, and stops there");
  Check(choice.Step(next::Move::Up, kList) && choice.Chosen() == kRows - 2 && choice.Top() == kRows - kInView, kName,
        "up moves it back without scrolling while it stays in sight");
  choice.Clear();
  Check(!choice.Chosen() && choice.Top() == 0, kName, "clearing chooses nothing and scrolls to the top");
}

void TestScroll() {
  next::RowChoice choice;
  for (std::size_t step = 0; step < 3; ++step) {
    static_cast<void>(choice.Scroll(next::Move::Down, kList));
  }
  Check(choice.Top() == 3 && !choice.Chosen(), kName, "the down arrow scrolls a row at a time and chooses nothing");
  for (std::size_t step = 0; step < kRows; ++step) {
    static_cast<void>(choice.Scroll(next::Move::Down, kList));
  }
  Check(choice.Top() == kRows - kInView && !choice.Scroll(next::Move::Down, kList), kName, "to the list's end");
  for (std::size_t step = 0; step < kRows; ++step) {
    static_cast<void>(choice.Scroll(next::Move::Up, kList));
  }
  Check(choice.Top() == 0 && !choice.Scroll(next::Move::Up, kList) && !choice.Scroll(next::Move::Left, kList), kName,
        "and back to its start, and a move that is no scroll does nothing");
}

void TestInView() {
  next::RowChoice choice;
  static_cast<void>(choice.Pick(kRows - 1, kList));
  choice.Reveal({.rows = kRows, .in_view = 2});
  Check(choice.Top() == kRows - 2, kName, "fewer rows in view scroll the choice into sight");
  choice.Reveal({.rows = kRows, .in_view = 0});
  Check(choice.Top() == kRows - 1, kName, "no rows in view count as one");
  choice.Reveal({.rows = 2, .in_view = kInView});
  Check(choice.Top() == 0, kName, "a list that fits is not scrolled");
}

}  // namespace

int main() {
  TestToward();
  TestPickAndStep();
  TestScroll();
  TestInView();
  return prvsly::test::Finish();
}
