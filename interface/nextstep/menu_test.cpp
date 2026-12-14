//
// menu_test.cpp
//
// Tests a menu of the kit (interface/nextstep/menu.hpp) against NeXTSTEP's
// Workspace menu and against how WebKit lays `nx-menu` out with the kit and
// TeX Gyre Heros (Playwright 1.64.1, and 1.66.0 for the shortcuts' column):
// its width and height, the raised cells
// of its title and its entries row by row, the last entry ending like every
// other, the title, cut with an ellipsis where it runs long, a lit and a
// disabled entry, where the words and the shortcut stand, and the column the
// shortcuts of a menu are centered in, the gap before it included.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/menu.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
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
using prvsly::nextstep::EntryWidth;
using prvsly::nextstep::kSides;
using prvsly::nextstep::MenuEntry;
using prvsly::nextstep::MenuEntryAt;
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
/// The letter `kEntryRows` gives a row of the face.
constexpr char kFaceRow = 'L';
/// The rows of the shortcut `h` below its entry's top, as the Workspace
/// menu's Hide has it: `5` to `13`, nine rows, the words' own size.
constexpr int kKeyTop = 5;
constexpr int kKeyBottom = 13;
/// The columns from the end of the ink of the shortcut `h` to the menu's
/// outer right edge: `7` or `8`. The shortcuts' column ends `8` before that
/// edge, the entry's end inset and the cell's edge, and the `h`, centered in
/// it and wider than it, runs over it by less than a pixel, its ink less far
/// than its advance.
constexpr int kKeyGapLeast = 7;
constexpr int kKeyGapMost = 8;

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

/// Three entries of the admin's Workspace menu on a NeXTstation Turbo Color:
/// the one that decides the menu's width, the one with the menu's narrowest
/// shortcut and the one with its widest.
constexpr std::array<MenuEntry, 3> kLettered{{{.text = "About NeXTstation Turbo Color", .key = "a"},
                                              {.text = "Info", .key = "i"},
                                              {.text = "Activity Monitor", .key = "m"}}};
/// Which of `kLettered` decides the menu's width, has the narrowest shortcut
/// and has the widest.
constexpr std::size_t kWidestEntry = 0;
constexpr std::size_t kNarrowLetter = 1;
constexpr std::size_t kWideLetter = 2;
/// The columns of a menu of `kLettered`, as WebKit lays the Workspace menu
/// out at `193.25`.
constexpr int kLetteredWidth = 193;
/// How far two widths laid out to a fraction may differ and still be the
/// same width: a hundredth of a pixel, far more than a `float` rounds a
/// menu's width by and far less than anything drawn.
constexpr float kLaidOutTolerance = 0.01F;
/// How far the middle of a shortcut's ink may lie from the middle of its
/// column, both doubled: `1`, half a pixel, because ink ends on whole columns
/// and the column's middle falls on a fraction.
constexpr float kDoubledMiddleTolerance = 1.0F;
/// The blank columns between the ink of the widest entry's words and the ink
/// of its shortcut, fewer than `kit::kShortcutGap`: `1` or `2`. The `a` is
/// wider than its column and runs over the column's left side by less than a
/// pixel, and the words' ink and the letter's each take the column they end
/// in.
constexpr int kGapInkLeast = 1;
constexpr int kGapInkMost = 2;

void TestSize() {
  constexpr std::array<MenuEntry, 2> kWide{{{.text = "Configure the machine and its disks", .key = "k"},
                                            {.text = "Ethernet Connected"}}};
  Check(MenuWidth(kWorkspace) == kit::kMenuWidthMin && MenuHeight(kWorkspace) == 82, kName,
        "short entries keep the least width, and the title's 22 rows and three entries are 82");
  Check(MenuWidth(kWide) == 218, kName, "a wide entry's words, the gap and its shortcut's column make it 218, laid out at 217.84");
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

void TestGroups() {
  constexpr std::array<MenuEntry, 3> kGroups{{{.text = "Info", .key = "i", .starts_group = true},
                                              {.text = "Files", .key = "f", .starts_group = true},
                                              {.text = "Quit", .key = "q", .starts_group = true}}};
  const prvsly::nextstep::Rect menu{.left = kLeft, .top = kTop, .width = MenuWidth(kGroups), .height = MenuHeight(kGroups)};
  Check(menu.width == MenuWidth(kWorkspace) && menu.height == MenuHeight(kWorkspace) + (2 * kit::kMenuSeparatorHeight), kName,
        "only gaps between visible groups add height, without changing width");
  const auto hit = [&](int column, int row) { return MenuEntryAt(menu, kGroups, {.column = column, .row = row}); };
  const int first = kTop + kit::kMenuTitle;
  const int right = kLeft + menu.width - 1;
  Check(!hit(kLeft, first - 1) && !hit(kLeft - 1, first) && !hit(right + 1, first) && !hit(right, kTop + menu.height), kName,
        "the title and pixels outside the menu have no entry");

  // A hover, a held press and keyboard navigation all light the same entry.
  // Compare every pixel of each cell with its ungrouped counterpart.
  for (std::size_t selected = 0; selected < kGroups.size(); ++selected) {
    auto entries = kGroups;
    prvsly::At(std::span{entries}, selected).state = EntryState::Lit;
    const Screen grouped{"Menu", entries};
    for (MenuEntry &entry : entries) {
      entry.starts_group = false;
    }
    const Screen plain{"Menu", entries};
    bool cells = true;
    bool gaps = true;
    int top = first;
    for (std::size_t index = 0; index < entries.size(); ++index) {
      if (index != 0) {
        for (int row = 0; row < kit::kMenuSeparatorHeight; ++row) {
          for (int column = kLeft; column <= right; ++column) {
            const auto face = column == kLeft    ? kit::kWhite
                              : column == right ? kit::kBlack
                              : column == right - 1 ? kit::kDark
                                                    : kit::kMenuSeparatorFace;
            gaps = gaps && !hit(column, top) && grouped.At(column, top) == Color565(face);
          }
          ++top;
        }
      }
      const int original = first + (static_cast<int>(index) * kit::kRow);
      for (int row = 0; row < kit::kRow; ++row) {
        for (int column = kLeft; column <= right; ++column) {
          cells = cells && hit(column, top + row) == index && grouped.At(column, top + row) == plain.At(column, original + row);
        }
      }
      top += kit::kRow;
    }
    Check(gaps, kName, "a separator continues both sides, never lights and takes no press or hover");
    Check(cells, kName, "entry indexes, shortcuts and selection survive both gaps, including the first and last hit pixels");
  }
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

/**
 * @brief The ink on a part of an entry's face, in a menu drawn at `kLeft`,
 *        `kTop`.
 * @param screen The screen the menu is on.
 * @param index The entry, from `0` at the top.
 * @param from The part's first column.
 * @param until The column after its last.
 * @return Where the pixels of the entry's face rows between them differ
 *         from the face's light gray.
 */
prvsly::nextstep::testing::Ink FaceInk(const Screen &screen, std::size_t index, int from, int until) {
  const int top = kTop + kit::kMenuTitle + (kit::kRow * static_cast<int>(index));
  return screen.InkIn({.left = from,
                       .top = top + static_cast<int>(kEntryRows.find(kFaceRow)),
                       .width = until - from,
                       .height = static_cast<int>(std::ranges::count(kEntryRows, kFaceRow))},
                      Color565(kit::kLight), Color565(kit::kBlack));
}

/**
 * @brief A menu's shortcuts stand centered in one column at the entries'
 *        right, and the gap before the column and the column itself are part
 *        of the width of every entry that has a shortcut.
 */
void TestShortcutColumn() {
  const auto shortcut_room = static_cast<float>(kit::kShortcutGap + kit::kShortcutColumn);
  Check(std::ranges::all_of(kLettered,
                            [shortcut_room](const MenuEntry &entry) {
                              return std::abs(EntryWidth(entry) - EntryWidth({.text = entry.text}) - shortcut_room) < kLaidOutTolerance;
                            }),
        kName, "a shortcut widens its entry by the gap and the column, whatever its letter is");
  Check(MenuWidth(kLettered) == kLetteredWidth, kName,
        "the widest entry's words, the gap and the column make the menu 193, as WebKit's 193.25 drawn");

  const Screen screen{"HIH", kLettered};
  // The column ends where the entry's end inset begins, on the width as laid
  // out.
  const float column_right =
      static_cast<float>(kLeft) + EntryWidth(kLettered[kWidestEntry]) - static_cast<float>(kit::kEdgeBorder + kit::kEntryInsetEnd);
  const float doubled_middle = (static_cast<float>(kSides) * column_right) - static_cast<float>(kit::kShortcutColumn);
  // A letter runs over its column's left side by less than half the gap, so
  // the ink from the gap's middle on is the letter's and the ink before it
  // the words'. The face ends before the dark gray and the black line of
  // the cell's right side.
  const int split = static_cast<int>(column_right) - kit::kShortcutColumn - (kit::kShortcutGap / kSides);
  const int face_end = kLeft + kLetteredWidth - (kSides * kit::kEdgeBorder);
  const auto off_middle = [&](std::size_t index) {
    const prvsly::nextstep::testing::Ink key = FaceInk(screen, index, split, face_end);
    return std::abs(static_cast<float>(key.left + key.right + 1) - doubled_middle);
  };
  Check(off_middle(kNarrowLetter) <= kDoubledMiddleTolerance && off_middle(kWideLetter) <= kDoubledMiddleTolerance, kName,
        "the narrow i and the m, wider than the column, both stand centered on the column's middle");
  const prvsly::nextstep::testing::Ink words = FaceInk(screen, kWidestEntry, kLeft + kit::kEdgeBorder, split);
  const prvsly::nextstep::testing::Ink letter = FaceInk(screen, kWidestEntry, split, face_end);
  const int blank = letter.left - words.right - 1;
  Check(blank >= kit::kShortcutGap - kGapInkMost && blank <= kit::kShortcutGap - kGapInkLeast, kName,
        "the widest entry keeps the gap between its words and its shortcut");
  constexpr std::array<MenuEntry, 2> kPlain{{{.text = kLettered[kWidestEntry].text}, {.text = "Info", .key = "i"}}};
  Check(MenuWidth(kPlain) == kLetteredWidth - kit::kShortcutGap - kit::kShortcutColumn, kName,
        "an entry without a shortcut keeps no column, so a menu it decides the width of is as wide as its words need");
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
  TestGroups();
  TestText();
  TestShortcutColumn();
  TestStates();
  TestLongTitle();
  return prvsly::test::Finish();
}
