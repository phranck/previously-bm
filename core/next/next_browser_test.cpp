//
// next_browser_test.cpp
//
// Tests the state of Insert Disk...'s browser (core/next/next_browser.hpp)
// over a card made in the test: where it opens, how the keys move through the
// folders, which row is chosen and whether it is an image, how the columns
// scroll, and which folder it opens on next.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_browser.hpp"

#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next browser";

/// The rows a folder of the test card lists: a name ending in `/` is a folder.
struct TestFolder {
  std::string_view path{};
  std::vector<std::string> rows{};
};

/// How many images the long folder holds.
constexpr std::size_t kLongRows = 20;
/// How many rows a list shows in the tests.
constexpr std::size_t kRowsInView = 8;

const std::vector<TestFolder> &TestCard() {
  static const std::vector<TestFolder> card = [] {
    std::vector<std::string> many;
    for (std::size_t row = 0; row < kLongRows; ++row) {
      many.push_back("img" + std::string(row < 10 ? "0" : "") + std::to_string(row) + ".dd");
    }
    return std::vector<TestFolder>{
        {"", {"disks/", "roms/"}},
        {"disks", {"nextstep/", "openstep/", "big/", "blank660.sd", "developer-3.3.iso", "nextstep-3.3.img"}},
        {"disks/nextstep", {"nextstep-3.0.img", "nextstep-3.3.img"}},
        {"disks/openstep", {"openstep-4.2.iso"}},
        {"disks/big", many},
        {"roms", {}},
    };
  }();
  return card;
}

bool ReadTestCard(std::string_view folder, next::CardFolder &out) {
  out.Clear();
  for (const TestFolder &each : TestCard()) {
    if (each.path != folder) {
      continue;
    }
    for (const std::string &row : each.rows) {
      const bool is_folder = row.back() == '/';
      static_cast<void>(out.Add(is_folder ? std::string_view{row}.substr(0, row.size() - 1) : std::string_view{row}, is_folder));
    }
    return true;
  }
  return false;
}

bool ReadNothing(std::string_view, next::CardFolder &out) {
  out.Clear();
  return false;
}

std::string PathOf(const next::CardBrowser &browser) {
  std::array<char, next::kCardPathBytes> path{};
  return browser.ImagePath(path) ? std::string{path.data()} : std::string{"(none)"};
}

void TestOpen() {
  next::CardBrowser browser{ReadTestCard};
  browser.SetRowsInView(kRowsInView);
  browser.Open();
  Check(browser.Columns() == 2 && browser.Active() == 1 && browser.First() == 0 && browser.Title(0) == "/" &&
            browser.Title(1) == "disks" && browser.Chosen(0) == 0 && !browser.Chosen(1) && !browser.ImageChosen(),
        kName, "it opens on the disks folder: the root with disks chosen, and disks with nothing chosen");
  browser.Open("disks/nextstep");
  Check(browser.Columns() == 3 && browser.Active() == 2 && browser.First() == 1 && browser.Title(2) == "nextstep" &&
            browser.Chosen(1) == 0 && browser.Folder(2).Names().size() == 2,
        kName, "it opens on a folder below, the view on the last two columns");
  browser.Open("disks/nothing");
  Check(browser.Columns() == 2 && browser.Title(1) == "disks", kName, "a name that is no folder ends the path");
  browser.Open("disks/blank660.sd");
  Check(browser.Columns() == 2 && !browser.ImageChosen(), kName, "an image is no folder in a path");
  browser.Open("");
  Check(browser.Columns() == 1 && browser.Active() == 0 && browser.Folder(0).Names().size() == 2, kName,
        "the root alone is one column");
  next::CardBrowser none;
  none.Open();
  Check(none.Columns() == 1 && none.Folder(0).Names().empty(), kName, "a browser given no function reads nothing");
  next::CardBrowser unreadable{ReadNothing};
  unreadable.Open();
  Check(unreadable.Columns() == 1 && unreadable.Folder(0).Names().empty() && !unreadable.Go(next::Move::Down), kName,
        "a card that can't be read is one empty column");
}

void TestUpAndDown() {
  next::CardBrowser browser{ReadTestCard};
  browser.SetRowsInView(kRowsInView);
  browser.Open();
  Check(browser.Go(next::Move::Down) && browser.Chosen(1) == 0 && browser.Columns() == 3 && browser.Title(2) == "nextstep" &&
            browser.First() == 1 && !browser.ImageChosen(),
        kName, "down from nothing chooses the first row, and a folder opens its column");
  Check(browser.Go(next::Move::Down) && browser.Title(2) == "openstep" && browser.Columns() == 3, kName,
        "the next folder replaces the column beside");
  Check(browser.Go(next::Move::Down) && browser.Go(next::Move::Down) && browser.Chosen(1) == 3 && browser.Columns() == 2 &&
            browser.ImageChosen() && PathOf(browser) == "disks/blank660.sd",
        kName, "an image chosen closes the column beside and enables Insert");
  Check(browser.Go(next::Move::Down) && browser.Go(next::Move::Down) && !browser.Go(next::Move::Down) &&
            browser.Chosen(1) == 5,
        kName, "down stops at the last row");
  Check(browser.Go(next::Move::Up) && browser.Chosen(1) == 4, kName, "up moves one row back");
  browser.Open();
  Check(browser.Go(next::Move::Up) && browser.Chosen(1) == 5, kName, "up from nothing chooses the last row");
  for (int step = 0; step < 10; ++step) {
    static_cast<void>(browser.Go(next::Move::Up));
  }
  Check(!browser.Go(next::Move::Up) && browser.Chosen(1) == 0, kName, "up stops at the first row");
}

void TestRightAndLeft() {
  next::CardBrowser browser{ReadTestCard};
  browser.SetRowsInView(kRowsInView);
  browser.Open();
  Check(!browser.Go(next::Move::Right), kName, "right with nothing chosen does nothing");
  static_cast<void>(browser.Go(next::Move::Down));
  Check(browser.Go(next::Move::Right) && browser.Active() == 2 && browser.Chosen(2) == 0 && browser.ImageChosen() &&
            PathOf(browser) == "disks/nextstep/nextstep-3.0.img",
        kName, "right goes into the folder and chooses its first row");
  Check(!browser.Go(next::Move::Right), kName, "right on an image does nothing");
  Check(browser.Go(next::Move::Left) && browser.Active() == 1 && browser.Columns() == 3 && !browser.Chosen(2) &&
            browser.Chosen(1) == 0 && !browser.ImageChosen() && PathOf(browser) == "(none)",
        kName, "left goes back, the folder stays chosen and Insert is disabled");
  Check(browser.Go(next::Move::Left) && browser.Active() == 0 && browser.Columns() == 2 && browser.Chosen(0) == 0 &&
            browser.First() == 0 && !browser.Go(next::Move::Left),
        kName, "left to the root, and no further");
  browser.Open("");
  static_cast<void>(browser.Choose(0, 1));
  Check(browser.Columns() == 2 && browser.Folder(1).Names().empty() && browser.Go(next::Move::Right) && browser.Active() == 1 &&
            !browser.Chosen(1) && !browser.ImageChosen(),
        kName, "right into a folder that holds nothing moves the keyboard there");
}

void TestChoose() {
  next::CardBrowser browser{ReadTestCard};
  browser.SetRowsInView(kRowsInView);
  browser.Open("disks/nextstep");
  Check(browser.Choose(0, 1) && browser.Active() == 0 && browser.Columns() == 2 && browser.Title(1) == "roms", kName,
        "a click on a row of an earlier column closes the columns after it");
  Check(browser.Choose(0, 0) && browser.Title(1) == "disks" && !browser.Chosen(1), kName, "and opens the folder it chose");
  Check(!browser.Choose(0, 2) && !browser.Choose(3, 0), kName, "a row or a column that is not there is not chosen");
  Check(browser.Choose(1, 4) && browser.Active() == 1 && browser.ImageChosen() && PathOf(browser) == "disks/developer-3.3.iso",
        kName, "a click on an image chooses it");
  std::array<char, 8> small{};
  Check(!browser.ImagePath(small), kName, "a path that doesn't fit is not given");
}

void TestRemember() {
  next::CardBrowser browser{ReadTestCard};
  browser.Open("disks/nextstep");
  browser.Remember();
  browser.Open("");
  browser.Open();
  Check(browser.Columns() == 3 && browser.Title(2) == "nextstep", kName, "it opens on the folder last remembered");
  browser.Open("");
  browser.Remember();
  browser.Open();
  Check(browser.Columns() == 1, kName, "the root is a folder to remember too");
}

void TestScrolling() {
  next::CardBrowser browser{ReadTestCard};
  browser.SetRowsInView(kRowsInView);
  browser.Open("disks/big");
  Check(browser.Top(2) == 0, kName, "a column starts at its first row");
  for (int step = 0; step < 10; ++step) {
    static_cast<void>(browser.Go(next::Move::Down));
  }
  Check(browser.Chosen(2) == 9 && browser.Top(2) == 2, kName, "the keys scroll a column just far enough for the choice to show");
  for (int step = 0; step < 9; ++step) {
    static_cast<void>(browser.Go(next::Move::Up));
  }
  Check(browser.Chosen(2) == 0 && browser.Top(2) == 0, kName, "and back");
  for (int step = 0; step < 3; ++step) {
    static_cast<void>(browser.ScrollRows(2, next::Move::Down));
  }
  Check(browser.Top(2) == 3, kName, "a column's down arrow scrolls it a row at a time");
  for (int step = 0; step < 100; ++step) {
    static_cast<void>(browser.ScrollRows(2, next::Move::Down));
  }
  Check(browser.Top(2) == kLongRows - kRowsInView && !browser.ScrollRows(2, next::Move::Down) && !browser.ScrollRows(2, next::Move::Left), kName,
        "to its end, and a move that is no scroll does nothing");
  for (int step = 0; step < 100; ++step) {
    static_cast<void>(browser.ScrollRows(2, next::Move::Up));
  }
  Check(browser.Top(2) == 0 && !browser.ScrollRows(2, next::Move::Up), kName, "and back up to its first row");
  Check(!browser.ScrollRows(5, next::Move::Down), kName, "a column that is not there doesn't scroll");
  Check(browser.First() == 1 && browser.ScrollView(next::Move::Left) && browser.First() == 0 && !browser.ScrollView(next::Move::Left) &&
            browser.ScrollView(next::Move::Right) && browser.First() == 1 && !browser.ScrollView(next::Move::Right) && !browser.ScrollView(next::Move::Up),
        kName, "the strip moves the view along the path, to its ends");
  browser.Open("disks");
  browser.SetRowsInView(2);
  static_cast<void>(browser.Choose(1, 5));
  Check(browser.Top(1) == 4, kName, "telling it fewer rows in view scrolls the choice into sight");
  browser.SetRowsInView(0);
  Check(browser.Top(1) == 5, kName, "no rows count as one");
}

}  // namespace

int main() {
  TestOpen();
  TestUpAndDown();
  TestRightAndLeft();
  TestChoose();
  TestRemember();
  TestScrolling();
  return prvsly::test::Finish();
}
