//
// menu_test.cpp
//
// Tests a menu of the kit (interface/nextstep/menu.hpp) against NeXTSTEP's
// Workspace menu and against how WebKit lays `nx-menu` out with the kit and
// TeX Gyre Heros (Playwright 1.64.1): its width and height, the raised cells
// of its title and its entries row by row, the last entry ending like every
// other, the title, cut with an ellipsis where it runs long, a lit and a
// disabled entry, and where the words and the shortcut stand.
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
#include <string>
#include <string_view>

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
constexpr int kLeft = 5;      ///< Where the menu's top left pixel goes.
constexpr int kTop = 4;
/// The rows of a capital in the title below the menu's top, and in an entry
/// below the entry's top, as NeXTSTEP's Workspace menu has them and as
/// WebKit sets "HIH": `6` to `14`, and `5` to `13`.
constexpr int kTitleCapitalTop = 6;
constexpr int kTitleCapitalBottom = 14;
constexpr int kEntryCapitalTop = 5;
constexpr int kEntryCapitalBottom = 13;
/// The title's rows from the top, as the Workspace menu's are: `W` white,
/// `K` black, `D` dark gray. Its first column is white but the last row,
/// its last two the dark gray and the black of the right side.
constexpr std::string_view kTitleRows = "WKKKKKKKKKKKKKKKKKKKDK";
/// An entry's rows from the top: white, the light face, dark gray, black.
constexpr std::string_view kEntryRows = "WLLLLLLLLLLLLLLLLLDK";
/// The rows of the shortcut `h` below its entry's top, as the Workspace
/// menu's Hide has it: `5` to `13`, nine rows, the words' own size.
constexpr int kKeyTop = 5;
constexpr int kKeyBottom = 13;
/// The columns between the shortcut's ink and the menu's right side, as
/// WebKit sets it: `8` or `9`, the menu's last column not counted.
constexpr int kKeyGapLeast = 8;
constexpr int kKeyGapMost = 9;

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

  /**
   * @brief One column's pixels, as letters.
   * @param column The column.
   * @param top The first row.
   * @param rows How many rows, up to `kTitleRows`'s length.
   * @return `W`, `L`, `D`, `K` for the kit's four grays, `?` for any other.
   */
  [[nodiscard]] std::string RowsAt(int column, int top, int rows) const {
    std::string found;
    for (int row = top; row < top + rows; ++row) {
      const std::uint16_t pixel = At(column, row);
      found += pixel == Color565(kit::kWhite)  ? 'W'
               : pixel == Color565(kit::kLight) ? 'L'
               : pixel == Color565(kit::kDark)  ? 'D'
               : pixel == Color565(kit::kBlack) ? 'K'
                                                : '?';
    }
    return found;
  }
};

/// Three entries as the Workspace's menu has them.
constexpr std::array<MenuEntry, 3> kWorkspace{{{.text = "HIH"}, {.text = "Hide", .key = "h"}, {.text = "Quit", .key = "q"}}};

void TestSize() {
  constexpr std::array<MenuEntry, 2> kWide{{{.text = "Configure the machine and its disks", .key = "k"},
                                            {.text = "Ethernet Connected"}}};
  Check(MenuWidth(kWorkspace) == kit::kMenuWidthMin && MenuHeight(kWorkspace) == 82, kName,
        "short entries keep the least width, and the title's 22 rows and three entries are 82");
  Check(MenuWidth(kWide) == 209, kName, "a wide entry's words and shortcut make it 209, as WebKit's 208.844 drawn");
}

void TestTitleBar() {
  const Screen screen{"HIH", kWorkspace};
  const int right = kLeft + kit::kMenuWidthMin - 1;
  const auto rows = static_cast<int>(kTitleRows.size());
  Check(screen.RowsAt(kLeft + 60, kTop, rows) == kTitleRows, kName,
        "the title bar is a white row, 19 black, a dark gray one and a black one");
  Check(screen.RowsAt(kLeft, kTop, rows) == "WWWWWWWWWWWWWWWWWWWWWK", kName, "its first column is white down to the black foot");
  Check(screen.RowsAt(right - 1, kTop, rows) == "WDDDDDDDDDDDDDDDDDDDDK" && screen.RowsAt(right, kTop, rows) == std::string(rows, 'K'),
        kName, "its last column but one is dark gray below the white row, its last black");
  Check(screen.At(right + 1, kTop + 5) == Color565(kit::kWhite) && screen.At(kLeft - 1, kTop + 5) == Color565(kit::kWhite) &&
            screen.At(kLeft + 10, kTop - 1) == Color565(kit::kWhite),
        kName, "nothing is drawn round the menu");
}

void TestEntries() {
  const Screen screen{"HIH", kWorkspace};
  const int right = kLeft + kit::kMenuWidthMin - 1;
  for (std::size_t index = 0; index < kWorkspace.size(); ++index) {
    const int top = kTop + kit::kMenuTitle + (kit::kRow * static_cast<int>(index));
    Check(screen.RowsAt(kLeft + 60, top, kit::kRow) == kEntryRows && screen.RowsAt(kLeft, top, kit::kRow) == "WWWWWWWWWWWWWWWWWWWK" &&
              screen.RowsAt(right - 1, top, kit::kRow) == "WDDDDDDDDDDDDDDDDDDK" &&
              screen.RowsAt(right, top, kit::kRow) == std::string(kit::kRow, 'K'),
          kName, "each entry, the last one too, is a raised cell: white top and left, dark gray then black foot and right");
  }
  Check(MenuHeight(kWorkspace) == kit::kMenuTitle + (kit::kRow * 3) &&
            screen.At(kLeft + 10, kTop + MenuHeight(kWorkspace)) == Color565(kit::kWhite),
        kName, "the menu ends with its last entry's black row");
}

void TestText() {
  const Screen screen{"HIH", kWorkspace};
  const int inner = kLeft + kit::kEdgeBorder;
  const int first = kTop + kit::kMenuTitle;
  const prvsly::nextstep::testing::Ink caption =
      screen.InkIn({.left = inner, .top = kTop + 1, .width = kit::kMenuWidthMin - 3, .height = kit::kTitleBar}, Color565(kit::kBlack),
                   Color565(kit::kWhite));
  Check(caption.top == kTop + kTitleCapitalTop && caption.bottom == kTop + kTitleCapitalBottom &&
            caption.left >= inner + kit::kEntryInsetStart,
        kName, "the title's capitals stand on rows 6 to 14, its inset in");
  const prvsly::nextstep::testing::Ink words = screen.InkIn({.left = inner, .top = first + 1, .width = 60, .height = kit::kRow - 3},
                                                            Color565(kit::kLight), Color565(kit::kBlack));
  Check(words.top == first + kEntryCapitalTop && words.bottom == first + kEntryCapitalBottom &&
            words.left >= inner + kit::kEntryInsetStart,
        kName, "an entry's words stand where WebKit sets them");
  const int second = first + kit::kRow;
  const int right = kLeft + kit::kMenuWidthMin - 1;
  const prvsly::nextstep::testing::Ink key =
      screen.InkIn({.left = right - 20, .top = second + 1, .width = 18, .height = kit::kRow - 3}, Color565(kit::kLight),
                   Color565(kit::kBlack));
  Check(key.top == second + kKeyTop && key.bottom == second + kKeyBottom, kName,
        "a shortcut is set at the words' size: the h is nine rows tall, rows 5 to 13");
  Check(right - key.right >= kKeyGapLeast && right - key.right <= kKeyGapMost, kName, "a shortcut stands at the right, its inset in");
}

void TestStates() {
  constexpr std::array<MenuEntry, 2> kStates{{{.text = "HIH", .state = EntryState::Lit}, {.text = "HIH", .state = EntryState::Disabled}}};
  const Screen screen{"", kStates};
  const int inner = kLeft + kit::kEdgeBorder;
  const int first = kTop + kit::kMenuTitle;
  const prvsly::nextstep::testing::Ink lit = screen.InkIn({.left = inner, .top = first + 1, .width = 60, .height = kit::kRow - 3},
                                                          Color565(kit::kWhite), Color565(kit::kBlack));
  Check(screen.RowsAt(kLeft + 60, first, kit::kRow) == "WWWWWWWWWWWWWWWWWWDK" && lit.top == first + kEntryCapitalTop &&
            lit.bottom == first + kEntryCapitalBottom,
        kName, "a lit entry has a white face with black words, and keeps its dark gray and black foot");
  const prvsly::nextstep::testing::Ink disabled =
      screen.InkIn({.left = inner, .top = first + kit::kRow + 1, .width = 60, .height = kit::kRow - 3}, Color565(kit::kLight),
                   Color565(kit::kDark));
  Check(disabled.top == first + kit::kRow + kEntryCapitalTop &&
            screen.InkIn({.left = inner, .top = first + kit::kRow + 1, .width = 60, .height = kit::kRow - 3}, Color565(kit::kLight),
                         Color565(kit::kBlack)).other,
        kName, "a disabled one has dark gray words, and no black ones");
}

void TestLongTitle() {
  const Screen screen{"A title far longer than any of the entries below it", kWorkspace};
  const int right = kLeft + kit::kMenuWidthMin - 1;
  const prvsly::nextstep::testing::Ink caption =
      screen.InkIn({.left = kLeft + 1, .top = kTop + 1, .width = kit::kMenuWidthMin - 3, .height = kit::kTitleBar}, Color565(kit::kBlack),
                   Color565(kit::kWhite));
  Check(caption.right < right - kit::kEdgeBorder - kit::kEntryInsetEnd && caption.right > right - kit::kEntryInsetEnd - 8, kName,
        "a title too long for the bar is cut short with an ellipsis, inside its inset");
}

}  // namespace

int main() {
  TestSize();
  TestTitleBar();
  TestEntries();
  TestText();
  TestStates();
  TestLongTitle();
  return prvsly::test::Finish();
}
