//
// menu_test.cpp
//
// Tests a menu of the kit (interface/nextstep/menu.hpp) against how WebKit
// lays `nx-menu` out with the kit and TeX Gyre Heros (Playwright 1.64.1):
// its width and height, its frame, the title bar and its title, cut with an
// ellipsis where it runs long, each entry's highlight and shadow but the
// last's, a lit and a disabled entry, and where the words and the shortcut
// stand.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/menu.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Canvas;
using prvsly::nextstep::Color565;
using prvsly::nextstep::DrawMenu;
using prvsly::nextstep::EntryState;
using prvsly::nextstep::MenuEntry;
using prvsly::nextstep::MenuHeight;
using prvsly::nextstep::MenuWidth;
using prvsly::test::Check;

constexpr const char *kName = "nextstep menu";
constexpr int kWidth = 260;   ///< The test screen's columns.
constexpr int kHeight = 100;  ///< Its rows.
constexpr int kLeft = 5;      ///< Where the menu's frame begins.
constexpr int kTop = 4;
/// The rows of a capital in the title below the bar's top, and in an entry
/// below its top, as WebKit set "HIH": `6` to `14`, and `5` to `13`. The
/// entry's are 4 rows below its face's top and 4 above its shadow, as
/// NeXTSTEP's Workspace menu has them.
constexpr int kTitleCapitalTop = 6;
constexpr int kTitleCapitalBottom = 14;
constexpr int kEntryCapitalTop = 5;
constexpr int kEntryCapitalBottom = 13;

/** @brief A white screen of `kWidth` by `kHeight` with a menu drawn on it. */
struct Screen : prvsly::nextstep::testing::TestScreen<kWidth, kHeight> {
  /**
   * @brief A screen with one menu on it.
   * @param title The menu's title.
   * @param entries Its entries.
   */
  Screen(std::string_view title, std::span<const MenuEntry> entries) : TestScreen(kit::kWhite) {
    DrawMenu(canvas, {.column = kLeft, .row = kTop}, title, entries);
  }
};

/// Three entries as the Workspace's menu has them.
constexpr std::array<MenuEntry, 3> kWorkspace{{{.text = "HIH"}, {.text = "Hide", .key = "h"}, {.text = "Quit", .key = "q"}}};

void TestSize() {
  constexpr std::array<MenuEntry, 2> kWide{{{.text = "Configure the machine and its disks", .key = "k"},
                                            {.text = "Ethernet Connected"}}};
  Check(MenuWidth(kWorkspace) == kit::kMenuWidthMin && MenuHeight(kWorkspace) == 82, kName,
        "short entries keep the least width, and three entries and the title are 82 rows with the frame");
  Check(MenuWidth(kWide) == 206, kName, "a wide entry's words and shortcut make it 206, as WebKit's 206.344 drawn");
}

void TestRows() {
  const Screen screen{"HIH", kWorkspace};
  const int inside = kLeft + 10;
  const int title = kTop + kit::kFrameLine;
  const int first = title + kit::kRow;
  const int last = first + (2 * kit::kRow);
  const int bottom = kTop + MenuHeight(kWorkspace) - 1;
  Check(screen.At(kLeft, first + 5) == Color565(kit::kBlack) && screen.At(kLeft + kit::kMenuWidthMin - 1, first + 5) == Color565(kit::kBlack) &&
            screen.At(inside, bottom) == Color565(kit::kBlack) && screen.At(kLeft + kit::kMenuWidthMin, first) == Color565(kit::kWhite),
        kName, "the frame line runs round the menu and no further");
  Check(screen.At(inside, title) == Color565(kit::kBlack) && screen.At(inside, title + kit::kRow - 1) == Color565(kit::kBlack), kName,
        "the title bar is black, a row tall");
  Check(screen.At(inside, first) == Color565(kit::kWhite) && screen.At(inside, first + 1) == Color565(kit::kLight) &&
            screen.At(inside, first + kit::kRow - 2) == Color565(kit::kDark) && screen.At(inside, first + kit::kRow - 1) == Color565(kit::kBlack),
        kName, "an entry has a white line along its top, then dark gray and black along its foot");
  Check(screen.At(inside, last + kit::kRow - 1) == Color565(kit::kLight) && screen.At(inside, last + kit::kRow - 2) == Color565(kit::kLight),
        kName, "the last has no shadow");
}

void TestText() {
  const Screen screen{"HIH", kWorkspace};
  const int inner = kLeft + kit::kFrameLine;
  const int title = kTop + kit::kFrameLine;
  const int first = title + kit::kRow;
  const prvsly::nextstep::testing::Ink caption = screen.InkIn({.left = inner, .top = title, .width = kit::kMenuWidthMin - 2, .height = kit::kRow},
                                           Color565(kit::kBlack), Color565(kit::kWhite));
  Check(caption.top == title + kTitleCapitalTop && caption.bottom == title + kTitleCapitalBottom && caption.left >= inner + kit::kEntryInsetStart,
        kName, "the title stands on the row WebKit sets it on, its inset in");
  const prvsly::nextstep::testing::Ink words = screen.InkIn({.left = inner, .top = first + 1, .width = 60, .height = kit::kRow - 3},
                                         Color565(kit::kLight), Color565(kit::kBlack));
  Check(words.top == first + kEntryCapitalTop && words.bottom == first + kEntryCapitalBottom && words.left >= inner + kit::kEntryInsetStart,
        kName, "an entry's words stand where WebKit sets them");
  const int second = first + kit::kRow;
  const int inner_right = kLeft + kit::kMenuWidthMin - kit::kFrameLine;
  const prvsly::nextstep::testing::Ink key = screen.InkIn({.left = inner_right - 20, .top = second + 1, .width = 20, .height = kit::kRow - 3},
                                       Color565(kit::kLight), Color565(kit::kBlack));
  Check(key.right < inner_right - kit::kEntryInsetEnd && key.right >= inner_right - kit::kEntryInsetEnd - 2, kName,
        "a shortcut stands at the right, its inset in");
}

void TestStates() {
  constexpr std::array<MenuEntry, 2> kStates{{{.text = "HIH", .state = EntryState::Lit}, {.text = "HIH", .state = EntryState::Disabled}}};
  const Screen screen{"", kStates};
  const int inner = kLeft + kit::kFrameLine;
  const int first = kTop + kit::kFrameLine + kit::kRow;
  const prvsly::nextstep::testing::Ink lit = screen.InkIn({.left = inner, .top = first + 1, .width = 60, .height = kit::kRow - 3},
                                       Color565(kit::kBlack), Color565(kit::kWhite));
  // The lit row's last column inside the frame, clear of its words.
  const int inner_last = inner + kit::kMenuWidthMin - (2 * kit::kFrameLine) - 1;
  Check(screen.At(inner_last, first + 5) == Color565(kit::kBlack) && lit.top == first + kEntryCapitalTop, kName,
        "a lit entry is white words on black");
  const prvsly::nextstep::testing::Ink disabled = screen.InkIn({.left = inner, .top = first + kit::kRow + 1, .width = 60, .height = kit::kRow - 3},
                                          Color565(kit::kLight), Color565(kit::kDark));
  Check(disabled.top == first + kit::kRow + kEntryCapitalTop &&
            screen.InkIn({.left = inner, .top = first + kit::kRow + 1, .width = 60, .height = kit::kRow - 3}, Color565(kit::kLight),
                         Color565(kit::kBlack)).other,
        kName, "a disabled one has dark gray words, and no black ones");
}

void TestLongTitle() {
  const Screen screen{"A title far longer than any of the entries below it", kWorkspace};
  const int inner = kLeft + kit::kFrameLine;
  const int title = kTop + kit::kFrameLine;
  const prvsly::nextstep::testing::Ink caption = screen.InkIn({.left = inner, .top = title, .width = kit::kMenuWidthMin - 2, .height = kit::kRow},
                                           Color565(kit::kBlack), Color565(kit::kWhite));
  Check(caption.right < kLeft + kit::kMenuWidthMin - kit::kFrameLine - kit::kEntryInsetEnd &&
            caption.right > kLeft + kit::kMenuWidthMin - kit::kFrameLine - kit::kEntryInsetEnd - kit::kEntryInsetStart - 4,
        kName, "a title too long for the bar is cut short with an ellipsis, inside its inset");
}

}  // namespace

int main() {
  TestSize();
  TestRows();
  TestText();
  TestStates();
  TestLongTitle();
  return prvsly::test::Finish();
}
