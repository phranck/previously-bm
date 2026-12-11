//
// menu_picture_test.cpp
//
// Tests the Cockpit's picture (interface/f12/menu_picture.hpp): the desk
// round the menu, the lit entry, a panel opened beside it, the Cooling entry
// only with a fan connector, a radio group's
// choice, the controls left out for the drive chosen and without the
// resolution choice, a password drawn as dots, the admin password's two
// entries as dots and the note under them, each network's note beside
// its name and the rows a panel's list shows, the question with its focus
// on Cancel first, a disabled button and Write Protected disabled for the
// disk the NeXT starts from, the shelf of boards with the processor each has
// and the models the chosen one doesn't come in disabled, the keyboard's
// ring round a button and the time zone's pop-up list, the map's band of the
// zone chosen and of an older fixed offset, the list of cities up, a reading cut where its field ends, the drawing
// of the board in the Info panel's portrait with the product's name under
// it, the product's and the Cockpit's releases in rows of their own, its
// cores' rows of lamps and
// the load's chart, Choose ROM...'s panel with the
// card's ROMs and the machine's picture, a message on the desk alone, the
// picture at every size the menu's area takes, up to 1120 by 832, a
// panel drawn where it was left, two panels open at once, the key window
// whole in front with the key window's bar and the other behind it with an
// ordinary window's and no ring, the panel in front with the main window's
// bar while the keyboard is in the menu, each panel's own ROM reading, and
// a first start's progress bar pixel for pixel as WebKit draws the mockup's.
// Each check but the portrait's compares two pictures that differ in one
// value, so it holds whatever the kit's parts look like; the portrait's
// compares it with the drawing, and the bar's with WebKit's pixels.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_picture.hpp"

#include "interface/f12/menu_layout.hpp"
#include "interface/f12/panel_place.hpp"
#include "interface/f12/test_layout.hpp"
#include "interface/f12/zone_map.hpp"

#include "core/input/usages.h"
#include "core/memory/span_at.hpp"
#include "core/network/time_zone_table.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/leds.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_meters.hpp"
#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace {

namespace f12 = prvsly::f12;
namespace kit = prvsly::kit;
using f12::testing::BoxOf;
using prvsly::test::Check;

constexpr const char *kName = "cockpit picture";
/// The entries' places, as `f12::Entries()` lists them.
constexpr int kDisks = 1;
constexpr int kMachine = 2;       ///< As `kDisks`.
constexpr int kStartup = 3;       ///< As `kDisks`.
constexpr int kDisplay = 4;       ///< As `kDisks`.
constexpr int kNetwork = 7;       ///< As `kDisks`.
constexpr int kAdministration = 8;  ///< As `kDisks`.
constexpr int kCooling = 9;       ///< As `kDisks`, shown only on a board with a fan connector.
constexpr int kRestartNext = 10;  ///< As `kDisks`.
/// The first optical drive's row in the Disks panel's list.
constexpr int kOpticalDrive = 7;
/// How many rows of sizes New Blank Disk... shows at once: the list's view is 116 pixels high.
constexpr std::size_t kSizesInView = 7;
/// A drawing's pixel's opacity where it covers what is under it: `0xFF`.
constexpr std::uint32_t kOpaque = 0xFFU;
/// The networks the mockup's list shows: `4`.
constexpr std::size_t kMockupNetworks = 4;

/** @brief A picture of the menu, the size it is shown at. */
using Picture = std::vector<std::uint16_t>;

/**
 * @brief Draws the menu as it stands.
 * @param input Where the focus is.
 * @param values What the controls show.
 * @param texts What the readings show; none by default.
 * @return The picture.
 */
Picture Draw(const f12::MenuInput &input, const f12::MenuValues &values, const f12::MenuTexts &texts = {}) {
  Picture pixels(static_cast<std::size_t>(f12::kPictureWidth) * f12::kPictureHeight);
  prvsly::nextstep::Canvas canvas(pixels, {.width = f12::kPictureWidth, .height = f12::kPictureHeight, .pitch = f12::kPictureWidth});
  f12::DrawMenuPicture(canvas, input, values, texts);
  return pixels;
}

/**
 * @brief A box grown on every side, to hold the keyboard's ring round it.
 * @param box The box.
 * @return It, `kRingRoom` larger on each side.
 */
f12::Box Around(const f12::Box &box) {
  constexpr float kRingRoom = 3.0F;
  return {.left = box.left - kRingRoom, .top = box.top - kRingRoom, .width = box.width + (2 * kRingRoom),
          .height = box.height + (2 * kRingRoom)};
}

/**
 * @brief A rectangle of whole pixels as a box.
 * @param rect The rectangle.
 * @return The box over the same pixels.
 */
f12::Box RectBox(const prvsly::nextstep::Rect &rect) {
  return {.left = static_cast<float>(rect.left), .top = static_cast<float>(rect.top), .width = static_cast<float>(rect.width),
          .height = static_cast<float>(rect.height)};
}

/**
 * @brief The first part of a panel of a kind, or doing an action.
 * @param layout The panel's layout.
 * @param kind The part's kind.
 * @param action For a button, its action; `f12::Action::None` for every other part.
 * @return The part.
 */
const f12::Part &PartOf(const f12::PanelLayout &layout, f12::PartKind kind, f12::Action action) {
  return *std::ranges::find_if(layout.parts, [&](const f12::Part &part) { return part.kind == kind && part.action == action; });
}

/**
 * @brief One pixel of a picture.
 * @param picture The picture.
 * @param column Its column.
 * @param row Its row.
 * @return The pixel.
 */
std::uint16_t PixelAt(const Picture &picture, int column, int row) {
  return picture.at((static_cast<std::size_t>(row) * f12::kPictureWidth) + static_cast<std::size_t>(column));
}

/**
 * @brief Whether two pictures differ inside a box.
 * @param one A picture.
 * @param other Another.
 * @param box The box, rounded out to whole pixels.
 * @return `true` if one pixel in it differs.
 */
bool DifferIn(const Picture &one, const Picture &other, const f12::Box &box) {
  const auto left = static_cast<int>(std::floor(box.left));
  const auto top = static_cast<int>(std::floor(box.top));
  const auto right = static_cast<int>(std::ceil(box.left + box.width));
  const auto bottom = static_cast<int>(std::ceil(box.top + box.height));
  for (int row = top; row < bottom; row++) {
    for (int column = left; column < right; column++) {
      if (PixelAt(one, column, row) != PixelAt(other, column, row)) {
        return true;
      }
    }
  }
  return false;
}

/// How far a button's box is drawn in on every side to leave its edges out: `3` pixels.
constexpr float kEdgeWidth = 3.0F;

/**
 * @brief A box drawn in on every side.
 * @param box The box.
 * @param by How far, in pixels.
 * @return It, `by` smaller on each side.
 */
f12::Box Within(const f12::Box &box, float by) {
  return {.left = box.left + by, .top = box.top + by, .width = box.width - (2 * by), .height = box.height - (2 * by)};
}

/**
 * @brief How many pixels in a box are one color.
 * @param picture The picture.
 * @param box The box, rounded in to whole pixels.
 * @param color The color, as the picture holds it.
 * @return The pixels of it.
 */
std::size_t CountColor(const Picture &picture, const f12::Box &box, std::uint16_t color) {
  std::size_t count = 0;
  for (auto row = static_cast<int>(std::ceil(box.top)); row < static_cast<int>(std::floor(box.top + box.height)); row++) {
    for (auto column = static_cast<int>(std::ceil(box.left)); column < static_cast<int>(std::floor(box.left + box.width)); column++) {
      count += PixelAt(picture, column, row) == color ? 1 : 0;
    }
  }
  return count;
}

/**
 * @brief Presses a key with no modifier and nothing typed.
 * @param input The menu's input.
 * @param usage The key.
 */
void Press(f12::MenuInput &input, unsigned usage) { input.Key({.usage = usage}); }

/**
 * @brief Lights an entry and opens it.
 * @param input The menu's input, the menu having the focus.
 * @param entry The entry's place.
 */
void OpenEntry(f12::MenuInput &input, int entry) {
  while (input.Lit() != entry) {
    Press(input, PRVSLY_USAGE_DOWN);
  }
  Press(input, PRVSLY_USAGE_RETURN);
}

void TestMenu() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  const Picture first = Draw(input, values);
  const std::uint16_t desk = prvsly::nextstep::Color565(kit::kDesktop);
  const f12::Box panel = f12::LayoutOf(f12::PanelId::Info).frame;
  Check(PixelAt(first, 0, 0) == desk && PixelAt(first, f12::kPictureWidth - 1, f12::kPictureHeight - 1) == desk &&
            PixelAt(first, static_cast<int>(panel.left + (panel.width / 2)), static_cast<int>(panel.top + (panel.height / 2))) == desk,
        kName, "the menu alone on the desk");
  const auto rows = f12::MenuEntryBoxes();
  Press(input, PRVSLY_USAGE_DOWN);
  const Picture info_lit = Draw(input, values);
  Check(DifferIn(first, info_lit, rows[0]) && !DifferIn(first, info_lit, rows[1]), kName,
        "the menu opens with no entry lit, and the down arrow lights Info");
  Press(input, PRVSLY_USAGE_DOWN);
  const Picture second = Draw(input, values);
  Check(DifferIn(info_lit, second, rows[0]) && DifferIn(info_lit, second, rows[1]) && !DifferIn(info_lit, second, rows[2]), kName,
        "the down arrow moves the light from Info to Disks");
  Press(input, PRVSLY_USAGE_UP);
  Press(input, PRVSLY_USAGE_RETURN);
  const Picture info = Draw(input, values);
  Check(DifferIn(first, info, panel), kName, "Return opens Info beside the menu");
}

/** @brief The Cooling entry takes a row of its own only on a board with a fan connector, and opens its panel there. */
void TestCooling() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  const auto rows = f12::MenuEntryBoxes();
  const f12::Box last = rows.back();
  const Picture without = Draw(input, values);
  values.SetFanChoice(true);
  const Picture with = Draw(input, values);
  Check(!DifferIn(without, with, rows[kCooling - 1]) && DifferIn(without, with, rows[kCooling]) && DifferIn(without, with, last), kName,
        "a fan connector puts Cooling under Administration and makes the menu a row taller");
  OpenEntry(input, kCooling);
  const Picture open = Draw(input, values);
  Check(DifferIn(with, open, rows[kCooling]) && !DifferIn(with, open, rows[kCooling + 1]) &&
            DifferIn(with, open, f12::LayoutOf(f12::PanelId::Cooling).frame),
        kName, "Cooling lit in its row, and its panel open beside the menu");
}

void TestRadios() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kStartup);
  const Picture first = Draw(input, values);
  Press(input, PRVSLY_USAGE_RIGHT);
  const Picture second = Draw(input, values);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Startup);
  Check(DifferIn(first, second, BoxOf(layout, f12::PartKind::Radio, f12::Setting::StartFrom, 0)) &&
            DifferIn(first, second, BoxOf(layout, f12::PartKind::Radio, f12::Setting::StartFrom, 1)) &&
            !DifferIn(first, second, BoxOf(layout, f12::PartKind::Radio, f12::Setting::StartFrom, 3)),
        kName, "the right arrow moves the startup choice to the next radio button");
}

void TestShownControls() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  const Picture scsi = Draw(input, values);
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  const Picture optical = Draw(input, values);
  const f12::PanelLayout &other = f12::LayoutOf(f12::PanelId::Disks, {.other_drive = true});
  Check(DifferIn(scsi, optical, BoxOf(other, f12::PartKind::Switch, f12::Setting::DriveConnected, -1)), kName,
        "an optical drive shows Drive Connected where a SCSI target shows its kinds");

  Press(input, PRVSLY_USAGE_ESCAPE);
  OpenEntry(input, kDisplay);
  const Picture without = Draw(input, values);
  values.SetResolutionChoice(true);
  const Picture with = Draw(input, values);
  const f12::PanelLayout &display = f12::LayoutOf(f12::PanelId::Display);
  Check(DifferIn(without, with, BoxOf(display, f12::PartKind::Radio, f12::Setting::Resolution, 0)), kName,
        "the resolution only where the resolution setting applies");
}

void TestEntries() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kNetwork);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Network);
  values.SetText(f12::Setting::WifiName, "ab");
  values.SetText(f12::Setting::WifiPassword, "ab");
  const Picture first = Draw(input, values);
  values.SetText(f12::Setting::WifiName, "cd");
  values.SetText(f12::Setting::WifiPassword, "cd");
  const Picture second = Draw(input, values);
  Check(DifferIn(first, second, BoxOf(layout, f12::PartKind::Entry, f12::Setting::WifiName, -1)), kName,
        "a name is drawn as typed");
  Check(!DifferIn(first, second, BoxOf(layout, f12::PartKind::Entry, f12::Setting::WifiPassword, -1)), kName,
        "a password as one dot a character, whatever they are");
  values.SetText(f12::Setting::WifiPassword, "abc");
  Check(DifferIn(second, Draw(input, values), BoxOf(layout, f12::PartKind::Entry, f12::Setting::WifiPassword, -1)), kName,
        "and a dot more for a character more");
}

/** @brief The Administration panel draws both admin passwords as dots, and the note under the first says the rule or the request's status. */
void TestAdminPasswordEntries() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kAdministration);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Administration);
  const f12::Box first_entry = BoxOf(layout, f12::PartKind::Entry, f12::Setting::AdminPassword, -1);
  const f12::Box again_entry = BoxOf(layout, f12::PartKind::Entry, f12::Setting::AdminPasswordAgain, -1);
  values.SetText(f12::Setting::AdminPassword, "ab");
  values.SetText(f12::Setting::AdminPasswordAgain, "ab");
  const Picture first = Draw(input, values);
  values.SetText(f12::Setting::AdminPassword, "cd");
  values.SetText(f12::Setting::AdminPasswordAgain, "cd");
  const Picture second = Draw(input, values);
  Check(first_entry.width > 0.0F && again_entry.width > 0.0F && !DifferIn(first, second, first_entry) &&
            !DifferIn(first, second, again_entry),
        kName, "both admin passwords are drawn as one dot a character, whatever they are");
  values.SetText(f12::Setting::AdminPassword, "abc");
  const Picture longer = Draw(input, values);
  Check(DifferIn(second, longer, first_entry) && !DifferIn(second, longer, again_entry), kName,
        "and the first gains a dot for a character more, the second staying as it was");

  const f12::Box note = BoxOf(layout, f12::PartKind::Note, f12::Setting::AdminPassword, -1);
  Check(note.width > 0.0F && CountColor(longer, note, prvsly::nextstep::Color565(kit::kBlack)) > 0, kName,
        "the note under the first entry shows the password's rule before any request");
  f12::MenuTexts status;
  prvsly::At(std::span{status.notes}, static_cast<std::size_t>(f12::Setting::AdminPassword)) = "Password changed.";
  Check(DifferIn(longer, Draw(input, values, status), note), kName, "and the request's status in its place");
}

void TestNetworks() {
  Check(f12::PanelListRowsInView(f12::PanelId::Disks, f12::Setting::Drive) >= prvsly::next::kDrives &&
            f12::PanelListRowsInView(f12::PanelId::Network, f12::Setting::WifiNetwork) >= kMockupNetworks &&
            f12::PanelListRowsInView(f12::PanelId::Info, f12::Setting::Drive) == 0,
        kName, "the Disks panel's list shows every drive, the Network panel's the mockup's four networks, and Info has no list");
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kNetwork);
  constexpr std::array<std::string_view, 2> kFound{"Home", "Guest"};
  constexpr std::array<std::string_view, 2> kNotes{"secure, strong", "open, good"};
  values.SetRows(f12::Setting::WifiNetwork, static_cast<int>(kFound.size()));
  const Picture names = Draw(input, values, {.networks = kFound});
  const Picture notes = Draw(input, values, {.networks = kFound, .network_notes = kNotes});
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Network);
  const f12::Part &list = *std::ranges::find_if(layout.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::List; });
  const f12::Box first_row = list.boxes[0];
  const f12::Box right_half{.left = first_row.left + (first_row.width / 2), .top = first_row.top, .width = first_row.width / 2, .height = first_row.height};
  const f12::Box left_half{.left = first_row.left, .top = first_row.top, .width = first_row.width / 2, .height = first_row.height};
  Check(DifferIn(names, notes, right_half) && !DifferIn(names, notes, left_half) && !DifferIn(names, notes, list.boxes[2]), kName,
        "each network's note stands at the right of its row, its name at the left, and a row without a network shows none");
}

void TestQuestion() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  const Picture menu = Draw(input, values);
  OpenEntry(input, kRestartNext);
  const Picture cancel = Draw(input, values);
  const f12::PanelLayout &question = f12::QuestionLayout(f12::Action::RestartNext);
  Check(DifferIn(menu, cancel, question.frame), kName, "Restart NeXT asks in an attention panel");
  Press(input, PRVSLY_USAGE_TAB);
  const Picture acting = Draw(input, values);
  Check(DifferIn(cancel, acting, question.frame) && !DifferIn(cancel, acting, f12::MenuFrame()), kName,
        "Tab moves the ring from Cancel to Restart, and nothing else");
}

void TestChooser() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  const f12::PanelLayout &layout = f12::ChooserLayout(f12::Action::InsertDisk);
  input.SetBrowserRows(f12::ChooserRowsInView(layout));
  Check(f12::ChooserRowsInView(layout) == 8 && f12::ChooserRowsInView(f12::ChooserLayout(f12::Action::Eject)) == 1, kName,
        "the browser of Insert Disk... shows eight rows of a column, a panel without one a row");
  input.Open();
  input.Show(f12::PanelId::Disks);
  const Picture disks = Draw(input, values);
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  const Picture folders = Draw(input, values);
  const f12::Box browser = PartOf(layout, f12::PartKind::Browser, f12::Action::None).box;
  Check(DifferIn(disks, folders, layout.frame) && DifferIn(disks, folders, browser), kName,
        "Insert Disk... asks in an attention panel holding the browser");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, f12::ChooserFor(f12::Action::InsertDisk));
  const f12::Box insert = std::ranges::find_if(layout.parts.rbegin(), layout.parts.rend(), [](const f12::Part &part) {
                            return part.kind == f12::PartKind::Button;
                          })->box;
  Check(buttons.acting.left + buttons.acting.width == static_cast<int>(std::lround(insert.left + insert.width)) &&
            buttons.safe.left + buttons.safe.width + 8 == buttons.acting.left,
        kName, "Cancel and Insert stand at the right of the row the mockup puts them in");
  Press(input, PRVSLY_USAGE_DOWN);
  const Picture folder = Draw(input, values);
  Check(DifferIn(folders, folder, browser) && !DifferIn(folders, folder, RectBox(buttons.acting)), kName,
        "the down arrow chooses the first row, and Insert stays as it is while a folder is chosen");
  Press(input, PRVSLY_USAGE_DOWN);
  const Picture image = Draw(input, values);
  Check(DifferIn(folder, image, RectBox(buttons.acting)), kName, "Insert is drawn disabled while a folder is chosen, and plain once an image is");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  const Picture ring = Draw(input, values);
  Check(DifferIn(image, ring, Around(RectBox(buttons.acting))) && !DifferIn(image, ring, RectBox(buttons.safe)), kName,
        "Tab rings Insert, and Cancel stays as it is");
  const f12::Box subtitle = PartOf(layout, f12::PartKind::Subtitle, f12::Action::None).box;
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  Check(DifferIn(ring, Draw(input, values), subtitle), kName, "the line under the name says which drive the disk goes into");
}

void TestNewBlankDisk() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  const f12::PanelLayout &layout = f12::ChooserLayout(f12::Action::NewBlankDisk);
  input.SetSizeRows(f12::ChooserRowsInView(layout));
  Check(f12::ChooserRowsInView(layout) == kSizesInView, kName, "the list of New Blank Disk... shows its rows at once");
  input.Open();
  input.Show(f12::PanelId::Disks);
  const Picture disks = Draw(input, values);
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  const Picture sizes = Draw(input, values);
  const f12::Box list = PartOf(layout, f12::PartKind::List, f12::Action::None).box;
  Check(DifferIn(disks, sizes, layout.frame) && DifferIn(disks, sizes, list), kName,
        "New Blank Disk... asks in an attention panel holding the list of sizes");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, f12::ChooserFor(f12::Action::NewBlankDisk));
  Press(input, PRVSLY_USAGE_DOWN);
  const Picture next = Draw(input, values);
  Check(DifferIn(sizes, next, list) && !DifferIn(sizes, next, RectBox(buttons.acting)) && !DifferIn(sizes, next, RectBox(buttons.safe)), kName,
        "the down arrow chooses the next size, and the buttons stay as they are");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  const Picture ring = Draw(input, values);
  Check(DifferIn(next, ring, Around(RectBox(buttons.acting))) && !DifferIn(next, ring, RectBox(buttons.safe)), kName,
        "Tab rings Create, and Cancel stays as it is");
  const f12::Box subtitle = PartOf(layout, f12::PartKind::Subtitle, f12::Action::None).box;
  values.SetChoice(f12::Setting::Drive, 1);
  Check(!DifferIn(ring, Draw(input, values), subtitle), kName, "the line under the name does not name a drive: the disk is made in the disks folder");
  constexpr std::string_view kWriting = "blank660.sd, 42 %";
  const Picture writing = Draw(input, values, {.writing = kWriting});
  Check(DifferIn(ring, writing, subtitle) && DifferIn(ring, writing, RectBox(buttons.acting)) && DifferIn(ring, writing, RectBox(buttons.safe)) &&
            DifferIn(ring, writing, Around(RectBox(buttons.acting))),
        kName, "while it writes, the line says how far, both buttons are disabled and no ring shows");
  static_cast<void>(Press(input, PRVSLY_USAGE_ESCAPE));
  const Picture closed = Draw(input, values);
  const Picture closed_writing = Draw(input, values, {.writing = kWriting});
  Check(DifferIn(closed, closed_writing, layout.frame) && DifferIn(closed, closed_writing, list), kName,
        "and the panel stays up while it writes, though the input has closed it");
}

/**
 * @brief The card's roms folder as `f12::testing::ReadRoms` holds it, but
 *        with nothing beside its ROMs.
 * @param folder The folder from the card's root.
 * @param machine The machine the ROMs are to start.
 * @param out Where its ROMs go.
 * @return As `f12::testing::ReadRoms()`.
 */
bool ReadRomsWithoutNotes(std::string_view folder, const prvsly::next::Machine &machine, bool dimension, prvsly::next::CardFolder &out) {
  prvsly::next::CardFolder noted;
  const bool read = f12::testing::ReadRoms(folder, machine, dimension, noted);
  out.Clear();
  for (const std::string_view name : noted.Names()) {
    static_cast<void>(out.Add(name, false));
  }
  return read;
}

/// The machines' places in `next::kMachines`.
constexpr int kNextComputer = 0;
constexpr int kStationTurboColor = 6;  ///< As `kNextComputer`.

/**
 * @brief Opens Choose ROM... from the Machine panel and draws it.
 * @param input The menu's input, the ROM in use told.
 * @param values The values, the machine chosen.
 * @return The picture.
 */
Picture ChooseRom(f12::MenuInput &input, const f12::MenuValues &values) {
  input.SetRomRows(f12::ChooserRowsInView(f12::ChooserLayout(f12::Action::ChooseRom)));
  f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine);
  return Draw(input, values);
}

void TestChooseRom() {
  const f12::PanelLayout &layout = f12::ChooserLayout(f12::Action::ChooseRom);
  f12::MenuValues values;
  values.SetChoice(f12::Setting::Machine, kStationTurboColor);
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard, .roms = f12::testing::ReadRoms});
  input.SetRomInUse("Rev_3.3_v74.BIN");
  input.Open();
  input.Show(f12::PanelId::Machine);
  const Picture machine = Draw(input, values);
  const Picture roms = ChooseRom(input, values);
  const f12::Box list = PartOf(layout, f12::PartKind::List, f12::Action::None).box;
  Check(DifferIn(machine, roms, layout.frame) && DifferIn(machine, roms, list), kName,
        "Choose ROM... asks in an attention panel holding the list of the card's ROMs");
  f12::MenuInput plain(values, {.folders = f12::testing::ReadCard, .roms = ReadRomsWithoutNotes});
  plain.SetRomInUse("Rev_3.3_v74.BIN");
  Check(DifferIn(roms, ChooseRom(plain, values), list), kName, "each ROM with the machines it starts beside it");
  const f12::Box icon = PartOf(layout, f12::PartKind::Icon, f12::Action::None).box;
  const f12::Box subtitle = PartOf(layout, f12::PartKind::Subtitle, f12::Action::None).box;
  f12::MenuValues cube = values;
  cube.SetChoice(f12::Setting::Machine, kNextComputer);
  const Picture computer = Draw(input, cube);
  Check(DifferIn(roms, computer, icon) && DifferIn(roms, computer, subtitle), kName,
        "the panel wears the machine's picture and names the machine under its name");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, f12::ChooserFor(f12::Action::ChooseRom));
  input.SetRomInUse("Rev_0.8_v31.BIN");
  Check(DifferIn(roms, ChooseRom(input, values), RectBox(buttons.acting)), kName,
        "Choose is drawn disabled while no ROM is chosen");
}

void TestDisabledButtons() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Disks);
  const f12::Box eject = PartOf(layout, f12::PartKind::Button, f12::Action::Eject).box;
  const f12::Box blank = PartOf(layout, f12::PartKind::Button, f12::Action::NewBlankDisk).box;
  const f12::Box insert = PartOf(layout, f12::PartKind::Button, f12::Action::InsertDisk).box;
  const std::uint16_t black = prvsly::nextstep::Color565(kit::kBlack);
  const std::uint16_t dark = prvsly::nextstep::Color565(kit::kDark);
  const Picture empty = Draw(input, values);
  Check(CountColor(empty, Within(eject, kEdgeWidth), black) == 0 && CountColor(empty, Within(eject, kEdgeWidth), dark) > 0 &&
            CountColor(empty, Within(blank, kEdgeWidth), black) > 0 && CountColor(empty, Within(insert, kEdgeWidth), black) > 0,
        kName, "with no disk in the drive Eject's words are dark gray, the other two buttons' black");
  values.SetDiskInDrive(true);
  const Picture held = Draw(input, values);
  Check(DifferIn(empty, held, eject) && !DifferIn(empty, held, blank) && !DifferIn(empty, held, insert) &&
            CountColor(held, Within(eject, kEdgeWidth), black) > 0,
        kName, "a disk in the drive turns Eject's words black and touches no other button");
  Check(PixelAt(empty, static_cast<int>(eject.left), static_cast<int>(eject.top)) == PixelAt(held, static_cast<int>(eject.left), static_cast<int>(eject.top)) &&
            PixelAt(empty, static_cast<int>(eject.left + eject.width) - 1, static_cast<int>(eject.top + eject.height) - 1) ==
                PixelAt(held, static_cast<int>(eject.left + eject.width) - 1, static_cast<int>(eject.top + eject.height) - 1),
        kName, "and a disabled button keeps its face: its edges are the same");
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  const Picture optical = Draw(input, values);
  Check(CountColor(optical, Within(blank, kEdgeWidth), black) == 0 && CountColor(optical, Within(blank, kEdgeWidth), dark) > 0 &&
            CountColor(optical, Within(insert, kEdgeWidth), black) > 0,
        kName, "an optical drive leaves New Blank Disk... dark gray and Insert Disk... black");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  const Picture ring = Draw(input, values);
  Check(DifferIn(optical, ring, Around(eject)) && !DifferIn(optical, ring, Around(blank)), kName,
        "the keyboard's ring goes round Eject and passes New Blank Disk...");
}

void TestStartDiskProtection() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  const f12::Box protect = BoxOf(f12::LayoutOf(f12::PanelId::Disks), f12::PartKind::Switch, f12::Setting::WriteProtected, -1);
  const std::uint16_t black = prvsly::nextstep::Color565(kit::kBlack);
  const std::uint16_t dark = prvsly::nextstep::Color565(kit::kDark);
  const Picture offered = Draw(input, values);
  values.SetChoice(f12::Setting::StartFrom, static_cast<int>(prvsly::next::StartDeviceOf(prvsly::next::BootDevice::ScsiDisk)));
  const Picture withheld = Draw(input, values);
  // The switch's bitmap is the same either way, so only its words move from
  // black to dark gray.
  Check(CountColor(withheld, protect, black) < CountColor(offered, protect, black) &&
            CountColor(withheld, protect, dark) > CountColor(offered, protect, dark),
        kName, "Write Protected's words are dark gray for the hard disk the NeXT starts from, black for one it does not");
}

/**
 * @brief A thing on the Machine panel's shelf.
 * @param layout The Machine panel's layout.
 * @param board The board's place on the shelf.
 * @return Its part.
 */
const f12::Part &ThingOf(const f12::PanelLayout &layout, int board) {
  return *std::ranges::find_if(layout.parts, [board](const f12::Part &part) { return part.kind == f12::PartKind::Thing && part.option == board; });
}

/// The boards' places on the shelf, `next::kModels`.
constexpr int kComputerBoard = 0;
constexpr int kCubeBoard = 1;     ///< As `kComputerBoard`.
constexpr int kStationBoard = 2;  ///< As `kComputerBoard`.
/// The Turbo's place among the models.
constexpr int kTurboModel = 1;
/// The Color's and the Turbo Color's.
constexpr int kColorModel = 2;
constexpr int kTurboColorModel = 3;  ///< As `kColorModel`.

void TestMachine() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const Picture first = Draw(input, values);
  Press(input, PRVSLY_USAGE_RIGHT);
  const Picture second = Draw(input, values);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Part &computer = ThingOf(machine, kComputerBoard);
  const f12::Part &cube = ThingOf(machine, kCubeBoard);
  const f12::Part &station = ThingOf(machine, kStationBoard);
  Check(DifferIn(first, second, computer.box) && DifferIn(first, second, cube.box) && !DifferIn(first, second, station.box), kName,
        "the right arrow moves the mark to the next board on the shelf");
  values.SetChoice(f12::Setting::Variant, kTurboModel);
  const Picture turbo = Draw(input, values);
  Check(DifferIn(second, turbo, cube.caption) && DifferIn(second, turbo, station.caption) && !DifferIn(second, turbo, computer.caption),
        kName, "a Turbo chosen shows 33 MHz under the boards that come in one, and the NeXT Computer keeps its 25");
  values.SetRows(f12::Setting::Variant, 2);
  const Picture cube_models = Draw(input, values);
  Check(DifferIn(turbo, cube_models, BoxOf(machine, f12::PartKind::Radio, f12::Setting::Variant, kColorModel)) &&
            DifferIn(turbo, cube_models, BoxOf(machine, f12::PartKind::Radio, f12::Setting::Variant, kTurboColorModel)) &&
            !DifferIn(turbo, cube_models, BoxOf(machine, f12::PartKind::Radio, f12::Setting::Variant, kTurboModel)),
        kName, "the models the board doesn't come in are drawn disabled, those it does as they were");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  const Picture rom = Draw(input, values);
  Check(DifferIn(cube_models, rom, Around(PartOf(machine, f12::PartKind::Button, f12::Action::ChooseRom).box)) &&
            !DifferIn(cube_models, rom, BoxOf(machine, f12::PartKind::Reading, f12::Setting::Rom, -1)),
        kName, "Tab past the models and the NeXTdimension switch rings Choose ROM..., and not the ROM it changes");
  Check(!DifferIn(cube_models, rom, Around(cube.box)), kName,
        "the shelf has no ring: its white mark alone shows the board chosen, the keyboard at the shelf or not");
}

void TestDimension() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const Picture without = Draw(input, values);
  const f12::Box switch_box = BoxOf(f12::LayoutOf(f12::PanelId::Machine), f12::PartKind::Switch, f12::Setting::Dimension, -1);
  values.SetChoice(f12::Setting::Model, kStationBoard);
  const Picture station = Draw(input, values);
  Check(DifferIn(without, station, switch_box), kName, "a cube shows the NeXTdimension switch before it is enabled, a station does not");
  values.SetChoice(f12::Setting::Model, kComputerBoard);
  values.SetOn(f12::Setting::Dimension, true);
  const Picture with = Draw(input, values);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine, {.dimension = true});
  const auto group = std::ranges::find_if(machine.parts, [](const f12::Part &part) {
    return part.kind == f12::PartKind::Group && part.text == "NeXTdimension";
  });
  Check(group != machine.parts.end() && DifferIn(without, with, group->box) &&
            DifferIn(without, with, BoxOf(machine, f12::PartKind::Reading, f12::Setting::DimensionProcessor, -1)),
        kName, "enabling a cube's NeXTdimension draws its group and processor");
  values.SetChoice(f12::Setting::DimensionMemory, 3);
  const Picture memory = Draw(input, values);
  Check(DifferIn(with, memory, BoxOf(machine, f12::PartKind::Figure, f12::Setting::DimensionMemory, -1)) &&
            !DifferIn(with, memory, BoxOf(machine, f12::PartKind::Figure, f12::Setting::Memory, -1)),
        kName, "the board's memory slider changes its own figure alone");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  const Picture rom = Draw(input, values);
  Check(DifferIn(memory, rom, Around(PartOf(machine, f12::PartKind::Button, f12::Action::ChooseDimensionRom).box)) &&
            !DifferIn(memory, rom, Around(PartOf(machine, f12::PartKind::Button, f12::Action::ChooseRom).box)),
        kName, "the NeXTdimension's ROM button gets its own focus ring, not the machine's");
}

void TestOfferedSteps() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const Picture all = Draw(input, values);
  values.SetRows(f12::Setting::Memory, 3);
  const Picture fewer = Draw(input, values);
  values.SetChoice(f12::Setting::Memory, 4);
  const Picture past = Draw(input, values);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Box slider = BoxOf(machine, f12::PartKind::Slider, f12::Setting::Memory, -1);
  Check(DifferIn(all, fewer, slider), kName, "a slider offering fewer steps draws only their ticks");
  values.SetChoice(f12::Setting::Memory, 2);
  Check(past == Draw(input, values), kName, "and a choice past them stands on the last it offers");
}

void TestSwitchNotes() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Box ethernet = BoxOf(machine, f12::PartKind::Note, f12::Setting::EthernetConnected, -1);
  const f12::Box speed = BoxOf(machine, f12::PartKind::Note, f12::Setting::VariableSpeed, -1);
  const Picture unplugged = Draw(input, values);
  values.SetOn(f12::Setting::EthernetConnected, true);
  const Picture plugged = Draw(input, values);
  Check(ethernet.width > 0 && speed.width > 0 && DifferIn(unplugged, plugged, ethernet) && !DifferIn(unplugged, plugged, speed),
        kName, "Ethernet Connected's note says what the switch does as it stands, and Variable Speed's stays as its switch does");
}

void TestSliderFigures() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const f12::Box figure = BoxOf(f12::LayoutOf(f12::PanelId::Machine), f12::PartKind::Figure, f12::Setting::Memory, -1);
  // "8 MB", the narrowest of the memory's figures, far narrower than its column.
  values.SetChoice(f12::Setting::Memory, 0);
  const Picture smallest = Draw(input, values);
  // The column's last pixels hold none of it, so they show what is under it.
  const auto right = static_cast<int>(std::floor(figure.left + figure.width)) - 1;
  const auto top = static_cast<int>(std::ceil(figure.top));
  const std::uint16_t under = PixelAt(smallest, right, top);
  // The column's first pixels: a figure at its left is inked there.
  constexpr int kStart = 6;
  bool inked = false;
  for (int row = top; row < top + kit::kLine; ++row) {
    for (int column = static_cast<int>(std::ceil(figure.left)); column < static_cast<int>(std::ceil(figure.left)) + kStart; ++column) {
      inked = inked || PixelAt(smallest, column, row) != under;
    }
  }
  Check(figure.width > 0 && inked, kName, "a slider's figure stands at the left of its column, right after the slider");
}

/**
 * @brief The columns of the Network panel's map a band covers, the map's
 *        whole height.
 * @param band The band; one past the map's right end is cut there.
 * @return Its box in the mockup's picture.
 */
f12::Box BandBox(f12::MapBand band) {
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  const f12::Box map = std::ranges::find_if(network.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Map; })->inner;
  const float width = std::min(static_cast<float>(band.width), map.width - static_cast<float>(band.left));
  return {.left = map.left + static_cast<float>(band.left), .top = map.top, .width = width, .height = map.height};
}

void TestTimeZone() {
  // Berlin and Honolulu, an hour east of UTC and ten west, whose bands lie
  // apart from each other and from UTC's.
  constexpr std::size_t kBerlin = 13;
  constexpr std::size_t kHonolulu = 1;
  constexpr int kIndia = 330;
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kNetwork);
  const f12::Box city = BoxOf(f12::LayoutOf(f12::PanelId::Network), f12::PartKind::PopUp, f12::Setting::TimeZone, -1);
  values.SetChoice(f12::Setting::TimeZone, static_cast<int>(prvsly::kUtcZone));
  const Picture utc = Draw(input, values);
  values.SetChoice(f12::Setting::TimeZone, static_cast<int>(kBerlin));
  const Picture berlin = Draw(input, values);
  Check(prvsly::kNamedZones.at(kBerlin).name == "Europe/Berlin" && prvsly::kNamedZones.at(kHonolulu).name == "Pacific/Honolulu" &&
            DifferIn(utc, berlin, BandBox(f12::ZoneBand(kBerlin))) && DifferIn(utc, berlin, BandBox(f12::ZoneBand(prvsly::kUtcZone))) &&
            !DifferIn(utc, berlin, BandBox(f12::ZoneBand(kHonolulu))) && DifferIn(utc, berlin, city),
        kName, "another city lights its own band instead of UTC's, leaves the others, and names itself on the pop-up list");
  values.ClearChoice(f12::Setting::TimeZone);
  values.SetFixedZoneMinutes(kIndia);
  const Picture fixed = Draw(input, values);
  Check(DifferIn(berlin, fixed, BandBox(f12::OffsetBand(kIndia))) && DifferIn(berlin, fixed, city), kName,
        "an older fixed offset lights the hour it lies in and names itself as an offset from UTC");
  const Picture connection = Draw(input, values);
  const f12::Control *zone = f12::ControlOf(f12::PanelId::Network, f12::Setting::TimeZone);
  for (std::size_t tab = 0; tab < f12::kMaxFocusable && input.Focused() != zone; ++tab) {
    Press(input, PRVSLY_USAGE_TAB);
  }
  const Picture focused = Draw(input, values);
  Check(input.Focused() == zone && DifferIn(connection, focused, Around(city)), kName,
        "the keyboard's ring goes round the pop-up list once Tab reaches it");
  values.SetChoice(f12::Setting::TimeZone, static_cast<int>(kBerlin));
  const Picture closed = Draw(input, values);
  Press(input, PRVSLY_USAGE_DOWN);
  const std::optional<f12::PopUpShown> shown = f12::PopUpShownOf(input, values, {.width = f12::kPictureWidth, .height = f12::kPictureHeight});
  const Picture open = Draw(input, values);
  Check(shown.has_value() && DifferIn(closed, open, RectBox(shown->list)) && shown->list.top >= 0 &&
            shown->list.top + shown->list.height <= f12::kPictureHeight,
        kName, "the down arrow brings the list of cities up over the picture, inside it");
}

void TestLongReading() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Info);
  const auto info = [&](std::string_view machine) {
    f12::MenuTexts texts;
    prvsly::At(std::span{texts.readings}, static_cast<std::size_t>(f12::Setting::Machine)) = machine;
    return Draw(input, values, texts);
  };
  const Picture longer = info("A machine whose name runs far past the end of the field it stands in");
  const Picture longest = info("A machine whose name runs far past the end of the field it stands in, and on");
  Check(longer == longest && longer != info("NeXTcube"), kName, "a reading too long for its field is cut there");
}

void TestBoard() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Info);
  const auto info = [&](prvsly_board board) {
    f12::MenuTexts texts;
    texts.board = board;
    return Draw(input, values, texts);
  };
  const prvsly::nextstep::Rect art =
      f12::Snapped(PartOf(f12::LayoutOf(f12::PanelId::Info), f12::PartKind::Portrait, f12::Action::None).inner);
  // Whether the portrait holds a drawing at its own size: every pixel it
  // covers wholly, which are all but those round the board's corners.
  const auto shows = [&](const Picture &picture, const kit::Picture &drawing) {
    bool same = art.width == drawing.width && art.height == drawing.height;
    for (int row = 0; same && row < drawing.height; ++row) {
      for (int column = 0; same && column < drawing.width; ++column) {
        const std::uint32_t pixel = prvsly::At(drawing.pixels, static_cast<std::size_t>((row * drawing.width) + column));
        same = (pixel >> kit::kPictureAlphaShift) != kOpaque ||
               PixelAt(picture, art.left + column, art.top + row) == prvsly::nextstep::Color565(pixel);
      }
    }
    return same;
  };
  Check(shows(info(PRVSLY_BOARD_PI4), kit::kBoardPi4) && shows(info(PRVSLY_BOARD_PI5), kit::kBoardPi5) &&
            shows(info(PRVSLY_BOARD_CM4), kit::kBoardCm4) && shows(info(PRVSLY_BOARD_CM5), kit::kBoardCm5),
        kName, "the Info panel's portrait shows the drawing of the board at its own size");
  Check(shows(info(PRVSLY_BOARD_OTHER), kit::kBoardPi5) && !shows(info(PRVSLY_BOARD_OTHER), kit::kBoardPi4), kName,
        "and the Pi 5's for any other board, as the web UI does");
}

void TestVersions() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Info);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Info);
  const auto info = [&](std::string_view product, std::string_view release, std::string_view cockpit) {
    f12::MenuTexts texts;
    prvsly::At(std::span{texts.readings}, static_cast<std::size_t>(f12::Setting::Product)) = product;
    prvsly::At(std::span{texts.readings}, static_cast<std::size_t>(f12::Setting::Version)) = release;
    prvsly::At(std::span{texts.readings}, static_cast<std::size_t>(f12::Setting::CockpitVersion)) = cockpit;
    return Draw(input, values, texts);
  };
  // The box a reading of the Info panel stands in, empty where it has none.
  const auto reading = [&](f12::Setting setting) {
    const auto part = std::ranges::find_if(
        layout.parts, [&](const f12::Part &each) { return each.kind == f12::PartKind::Reading && each.setting == setting; });
    return part == layout.parts.end() ? f12::Box{} : part->box;
  };
  const f12::Box caption = PartOf(layout, f12::PartKind::Portrait, f12::Action::None).caption;
  const f12::Box release = reading(f12::Setting::Version);
  const f12::Box cockpit = reading(f12::Setting::CockpitVersion);
  const Picture shown = info("Previously BM", "0.2.1", "1.0.0");
  const Picture other_product = info("Previously", "0.2.1", "1.0.0");
  const Picture other_release = info("Previously BM", "0.2.2", "1.0.0");
  const Picture other_cockpit = info("Previously BM", "0.2.1", "1.0.1");
  Check(DifferIn(shown, other_product, caption) && !DifferIn(shown, other_product, release) &&
            !DifferIn(shown, other_product, cockpit),
        kName, "the portrait's caption names the product, and no number");
  Check(release.width > 0 && DifferIn(shown, other_release, release) && !DifferIn(shown, other_release, caption) &&
            !DifferIn(shown, other_release, cockpit),
        kName, "the product's release is a reading of its own");
  Check(cockpit.width > 0 && DifferIn(shown, other_cockpit, cockpit) && !DifferIn(shown, other_cockpit, caption) &&
            !DifferIn(shown, other_cockpit, release),
        kName, "and so is the Cockpit's own release");
}

void TestLamps() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Info);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Info);
  const auto part_of = [&layout](f12::PartKind kind, f12::Setting setting) {
    return *std::ranges::find_if(layout.parts, [&](const f12::Part &part) { return part.kind == kind && part.setting == setting; });
  };
  const f12::Part &core = part_of(f12::PartKind::Leds, f12::Setting::Core2);
  const f12::Part &load = part_of(f12::PartKind::Chart, f12::Setting::LoadAverage);
  // A lamp's middle pixel.
  const auto lamp = [](const Picture &picture, const f12::Box &box) {
    const prvsly::nextstep::Rect rect = f12::Snapped(box);
    return PixelAt(picture, rect.left + (rect.width / 2), rect.top + (rect.height / 2));
  };
  constexpr double kHalf = 0.5;
  constexpr double kTwoCoresBusy = 2.0;
  const std::array<std::optional<double>, 2> history{kTwoCoresBusy, kTwoCoresBusy};
  f12::MenuTexts texts;
  prvsly::At(std::span{texts.shares}, static_cast<std::size_t>(f12::Setting::Core2)) = kHalf;
  texts.load_history = history;
  texts.load_cores = 4;
  const Picture shown = Draw(input, values, texts);
  const Picture none = Draw(input, values);
  Check(lamp(shown, core.boxes[9]) == prvsly::nextstep::Color565(prvsly::nextstep::GreenAlong(9.0 / 13.0)) &&
            lamp(shown, core.boxes[10]) == prvsly::nextstep::Color565(kit::kLampDark),
        kName, "a core at half lights the first ten of its twenty lamps, green");
  Check(lamp(none, core.boxes[0]) == prvsly::nextstep::Color565(kit::kLampDark), kName, "and none without a share");
  const std::size_t last = load.boxes.size() - static_cast<std::size_t>(kit::kChartLamps);
  Check(lamp(shown, load.boxes[last]) != prvsly::nextstep::Color565(kit::kLampDark) &&
            lamp(shown, load.boxes[last + 4]) != prvsly::nextstep::Color565(kit::kLampDark) &&
            lamp(shown, load.boxes[last + 5]) == prvsly::nextstep::Color565(kit::kLampDark) &&
            lamp(shown, load.boxes[0]) == prvsly::nextstep::Color565(kit::kLampDark),
        kName, "two cores busy of four light the newest columns at the right five lamps high, and the older ones none");
}

void TestMessage() {
  const f12::Question panel{.name = "Stopped", .text = "It stopped.", .warning = "Go on.", .confirm = "Go On",
                            .safe = "Stay", .returns = true};
  const f12::PanelLayout &layout = f12::MessageLayout(PRVSLY_STOP_SWITCHED_OFF);
  const auto message = [&](bool acting_focused) {
    Picture pixels(static_cast<std::size_t>(f12::kPictureWidth) * f12::kPictureHeight);
    prvsly::nextstep::Canvas canvas(pixels, {.width = f12::kPictureWidth, .height = f12::kPictureHeight, .pitch = f12::kPictureWidth});
    f12::DrawMessagePicture(canvas, layout, panel, acting_focused, std::nullopt);
    return pixels;
  };
  const Picture safe = message(false);
  const f12::Box menu = f12::MenuFrame();
  const std::uint16_t desk = prvsly::nextstep::Color565(kit::kDesktop);
  Check(PixelAt(safe, static_cast<int>(menu.left + 2), static_cast<int>(menu.top + 2)) == desk &&
            PixelAt(safe, static_cast<int>(layout.frame.left + 2), static_cast<int>(layout.frame.top + 2)) != desk,
        kName, "a message stands on the desk, where the menu is not drawn");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, panel);
  const Picture acting = message(true);
  Check(DifferIn(safe, acting, Around(RectBox(buttons.safe))) && DifferIn(safe, acting, Around(RectBox(buttons.acting))), kName,
        "and its ring moves from the safe button to the acting one");
}

/**
 * @brief A first start's bar, 23 % done, has the pixels WebKit draws the
 *        mockup's `bar(23)` with: the outer line dark at the top and the left
 *        and white at the bottom and the right, the fill over the 398 by 12
 *        pixels inside it from the left for 92 columns, and beyond the fill
 *        the inner line black along the top over white.
 */
void TestProgressBar() {
  const f12::PanelLayout &layout = f12::FirstStartLayout(f12::FirstStartMessage::Fetching);
  const auto bar = std::ranges::find_if(layout.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Bar; });
  Check(bar != layout.parts.end(), kName, "the fetch's message has a bar");
  if (bar == layout.parts.end()) {
    return;
  }
  constexpr double kShare = 0.23;
  Picture pixels(static_cast<std::size_t>(f12::kPictureWidth) * f12::kPictureHeight);
  prvsly::nextstep::Canvas canvas(pixels, {.width = f12::kPictureWidth, .height = f12::kPictureHeight, .pitch = f12::kPictureWidth});
  f12::DrawMessagePicture(canvas, layout, f12::WordsOf(layout), false, kShare);
  const prvsly::nextstep::Rect box = f12::Snapped(bar->box);
  const int left = box.left;
  const int top = box.top;
  const int right = box.left + box.width - 1;
  const int bottom = box.top + box.height - 1;
  // WebKit's fill ends in column 292 for a box from column 200: 92 columns.
  constexpr int kFilledColumns = 92;
  const int middle = top + (box.height / 2);
  const std::uint16_t dark = prvsly::nextstep::Color565(kit::kDark);
  const std::uint16_t white = prvsly::nextstep::Color565(kit::kWhite);
  const std::uint16_t fill = prvsly::nextstep::Color565(bar->fill);
  Check(PixelAt(pixels, left, middle) == dark && PixelAt(pixels, middle, top) == dark && PixelAt(pixels, right, middle) == white &&
            PixelAt(pixels, left + kFilledColumns + 4, bottom) == white,
        kName, "the bar's outer line is dark at the top and the left and white at the bottom and the right");
  Check(PixelAt(pixels, left + 1, top + 1) == fill && PixelAt(pixels, left + kFilledColumns, middle) == fill &&
            PixelAt(pixels, left + kFilledColumns, bottom - 1) == fill && PixelAt(pixels, left + kFilledColumns + 1, middle) == white,
        kName, "its fill covers the inside from the left for the share done, the inner line under it too");
  Check(PixelAt(pixels, left + kFilledColumns + 1, top + 1) == prvsly::nextstep::Color565(kit::kBlack) &&
            PixelAt(pixels, right - 1, bottom - 1) == white,
        kName, "beyond the fill the inner line is black along the top, over white");
}

/**
 * @brief Draws the menu into a picture of a size, as `MenuArea()` gives it.
 * @param area The picture's size.
 * @param input Where the focus is.
 * @param values What the controls show.
 * @return The picture, `area.width` pixels a row.
 */
Picture DrawIn(f12::MenuSize area, const f12::MenuInput &input, const f12::MenuValues &values) {
  Picture pixels(static_cast<std::size_t>(area.width) * static_cast<std::size_t>(area.height));
  prvsly::nextstep::Canvas canvas(pixels, {.width = area.width, .height = area.height, .pitch = area.width});
  f12::DrawMenuPicture(canvas, input, values, {});
  return pixels;
}

/**
 * @brief One pixel of a picture of a size.
 * @param picture The picture.
 * @param area Its size.
 * @param pixel The pixel's place.
 * @return The pixel.
 */
std::uint16_t PixelIn(const Picture &picture, f12::MenuSize area, prvsly::nextstep::Point pixel) {
  return picture.at((static_cast<std::size_t>(pixel.row) * static_cast<std::size_t>(area.width)) + static_cast<std::size_t>(pixel.column));
}

/** @brief At every size the menu's area takes, the desk fills the picture, the menu stays at the top left, and a question stands whole at its offset. */
void TestAreas() {
  // The mockup's, next4's display's, a display of 2560 by 1440 at the scale
  // 2, and the largest, as issue #129's table has them.
  constexpr std::array<f12::MenuSize, 4> kAreas{{{.width = f12::kPictureWidth, .height = f12::kPictureHeight},
                                                 {.width = 1024, .height = f12::kPictureHeight},
                                                 {.width = f12::kAreaWidthMax, .height = 720},
                                                 {.width = f12::kAreaWidthMax, .height = f12::kAreaHeightMax}}};
  const std::uint16_t desk = prvsly::nextstep::Color565(kit::kDesktop);
  const f12::Box menu = f12::MenuFrame();
  const prvsly::nextstep::Point in_menu{.column = static_cast<int>(menu.left) + 2, .row = static_cast<int>(menu.top) + 2};
  const f12::Box frame = f12::QuestionLayout(f12::Action::RestartNext).frame;
  const prvsly::nextstep::Point in_frame{.column = static_cast<int>(frame.left) + 2, .row = static_cast<int>(frame.top) + 2};
  f12::MenuValues values;
  f12::MenuInput mockup_input(values);
  mockup_input.Open();
  const Picture mockup = DrawIn(kAreas[0], mockup_input, values);
  for (const f12::MenuSize area : kAreas) {
    f12::MenuInput input(values);
    input.Open();
    const Picture plain = DrawIn(area, input, values);
    OpenEntry(input, kRestartNext);
    const Picture asking = DrawIn(area, input, values);
    const prvsly::nextstep::Point offset = f12::AttentionOffset(area);
    const prvsly::nextstep::Point moved{.column = in_frame.column + offset.column, .row = in_frame.row + offset.row};
    const bool whole = frame.left + static_cast<float>(offset.column) >= 0.0F && frame.top + static_cast<float>(offset.row) >= 0.0F &&
                       frame.left + frame.width + static_cast<float>(offset.column) <= static_cast<float>(area.width) &&
                       frame.top + frame.height + static_cast<float>(offset.row) <= static_cast<float>(area.height);
    Check(PixelIn(plain, area, {.column = area.width - 1, .row = area.height - 1}) == desk &&
              PixelIn(plain, area, in_menu) == PixelIn(mockup, kAreas[0], in_menu),
          kName, "the desk fills the picture to its corner, and the menu stands at its top left as in the mockup");
    Check(whole && PixelIn(asking, area, moved) != PixelIn(plain, area, moved), kName,
          "the question stands whole inside the picture, moved by its offset");
  }
}

/** @brief A panel left elsewhere is drawn there whole, the desk where it stood, and back where the layout puts it while the place does not fit. */
void TestMovedPanel() {
  namespace nextstep = prvsly::nextstep;
  constexpr f12::MenuSize kLargest{.width = f12::kAreaWidthMax, .height = f12::kAreaHeightMax};
  constexpr nextstep::Point kShift{.column = 200, .row = 100};
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kStartup);
  const Picture laid_out = DrawIn(kLargest, input, values);
  const f12::PanelLayout &layout = f12::LayoutOf(f12::PanelId::Startup);
  const nextstep::Rect frame = f12::Snapped(layout.frame);
  values.SetPanelPlace(f12::PanelId::Startup, nextstep::Point{.column = frame.left + kShift.column, .row = frame.top + kShift.row});
  const Picture moved = DrawIn(kLargest, input, values);
  bool same = true;
  for (int row = frame.top; same && row < frame.top + frame.height; ++row) {
    for (int column = frame.left; same && column < frame.left + frame.width; ++column) {
      same = PixelIn(moved, kLargest, {.column = column + kShift.column, .row = row + kShift.row}) ==
             PixelIn(laid_out, kLargest, {.column = column, .row = row});
    }
  }
  const std::uint16_t desk = nextstep::Color565(kit::kDesktop);
  Check(same && PixelIn(moved, kLargest, {.column = frame.left + 2, .row = frame.top + 2}) == desk, kName,
        "a panel left elsewhere is drawn there whole, its parts with it, and the desk shows where it stood");
  values.SetPanelPlace(f12::PanelId::Startup, nextstep::Point{.column = kLargest.width - (frame.width / 2), .row = frame.top});
  Check(DrawIn(kLargest, input, values) == laid_out, kName, "a place where it would not lie wholly inside the picture leaves it where the layout puts it");
}

/**
 * @brief Whether two pictures of a size are the same inside a rectangle.
 * @param one A picture.
 * @param other Another of the same size.
 * @param area Their size.
 * @param rect The rectangle, inside the pictures.
 * @return `true` if no pixel in it differs.
 */
bool SameIn(const Picture &one, const Picture &other, f12::MenuSize area, const prvsly::nextstep::Rect &rect) {
  for (int row = rect.top; row < rect.top + rect.height; ++row) {
    for (int column = rect.left; column < rect.left + rect.width; ++column) {
      if (PixelIn(one, area, {.column = column, .row = row}) != PixelIn(other, area, {.column = column, .row = row})) {
        return false;
      }
    }
  }
  return true;
}

/** @brief What a window's title bar shows, read at the places NeXTSTEP 3.3's differ. */
struct BarSample {
  std::uint16_t lit = 0;    ///< The middle's row T+1, the lit line.
  std::uint16_t face = 0;   ///< The middle's row T+2, the face.
  std::uint16_t end = 0;    ///< The right end R-1 at T+2: the shadow color.
  std::uint16_t foot = 0;   ///< The right end R-1 at T+22, black in every state.
};

/**
 * @brief Reads a window's title bar just left of its close button, clear of
 *        the title, and at its right end.
 * @param picture The picture.
 * @param area Its size.
 * @param frame The window.
 * @return What it shows there.
 */
BarSample BarOf(const Picture &picture, f12::MenuSize area, const prvsly::nextstep::Rect &frame) {
  constexpr int kLitRow = 1;    // T+1, measured in NeXTSTEP 3.3.
  constexpr int kFaceRow = 2;   // T+2.
  constexpr int kFootRow = 22;  // T+22.
  const int middle = prvsly::nextstep::CloseButtonOf(frame).left - 1;
  const int right_end = frame.left + frame.width - 2;
  return {.lit = PixelIn(picture, area, {.column = middle, .row = frame.top + kLitRow}),
          .face = PixelIn(picture, area, {.column = middle, .row = frame.top + kFaceRow}),
          .end = PixelIn(picture, area, {.column = right_end, .row = frame.top + kFaceRow}),
          .foot = PixelIn(picture, area, {.column = right_end, .row = frame.top + kFootRow})};
}

/**
 * @brief The sample of a bar in NeXTSTEP 3.3's colors.
 * @param lit The lit line's color, `0xRRGGBB`.
 * @param face The face's.
 * @param shadow The shadow's.
 * @return What `BarOf()` reads on such a bar.
 */
BarSample BarIn(std::uint32_t lit, std::uint32_t face, std::uint32_t shadow) {
  namespace nextstep = prvsly::nextstep;
  return {.lit = nextstep::Color565(lit), .face = nextstep::Color565(face), .end = nextstep::Color565(shadow),
          .foot = nextstep::Color565(kit::kBlack)};
}

/** @brief Whether two samples are the same. */
bool operator==(const BarSample &one, const BarSample &other) {
  return one.lit == other.lit && one.face == other.face && one.end == other.end && one.foot == other.foot;
}

/**
 * @brief Two panels open at once overlap, the key window whole in front with
 *        the key window's bar, the other behind it with an ordinary window's
 *        and no ring; with the keyboard in the menu the panel in front wears
 *        the main window's bar.
 */
void TestWindows() {
  namespace nextstep = prvsly::nextstep;
  constexpr f12::MenuSize kLargest{.width = f12::kAreaWidthMax, .height = f12::kAreaHeightMax};
  // As NeXTSTEP 3.3 draws them (next500, 2026-12-03): the key window K, L,
  // 19 K, D, K, the main window K, L, 19 D, K, K, every other K, W, 19 L, D, K.
  const BarSample key_bar = BarIn(kit::kLight, kit::kBlack, kit::kDark);
  const BarSample main_bar = BarIn(kit::kLight, kit::kDark, kit::kBlack);
  const BarSample ordinary_bar = BarIn(kit::kWhite, kit::kLight, kit::kDark);
  f12::MenuValues values;
  values.SetPanelPlace(f12::PanelId::Startup, nextstep::Point{.column = 100, .row = 50});
  values.SetPanelPlace(f12::PanelId::Machine, nextstep::Point{.column = 480, .row = 300});
  const nextstep::Rect startup = f12::PanelFrame(f12::LayoutOf(f12::PanelId::Startup), values.PanelPlace(f12::PanelId::Startup), kLargest);
  const nextstep::Rect machine = f12::PanelFrame(f12::LayoutOf(f12::PanelId::Machine), values.PanelPlace(f12::PanelId::Machine), kLargest);
  const auto alone = [&](f12::PanelId panel) {
    f12::MenuInput input(values);
    input.Show(panel);
    return DrawIn(kLargest, input, values);
  };
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Startup);
  input.Show(f12::PanelId::Machine);
  const Picture machine_key = DrawIn(kLargest, input, values);
  Check(BarOf(machine_key, kLargest, machine) == key_bar, kName, "the key window's bar is NeXTSTEP's key bar, its right end included");
  Check(BarOf(machine_key, kLargest, startup) == ordinary_bar, kName,
        "the panel behind it wears an ordinary window's bar, lit white, its right end included");
  Check(f12::Contains(machine, {.column = startup.left + startup.width - 1, .row = machine.top}) &&
            SameIn(machine_key, alone(f12::PanelId::Machine), kLargest, machine),
        kName, "and the key window is drawn whole over the panel behind it, as it is alone");

  f12::MenuInput moved_focus(values);
  moved_focus.Show(f12::PanelId::Startup);
  Press(moved_focus, PRVSLY_USAGE_TAB);
  moved_focus.Show(f12::PanelId::Machine);
  Check(SameIn(machine_key, DrawIn(kLargest, moved_focus, values), kLargest, startup), kName,
        "a panel behind shows no keyboard ring, wherever its focus is");

  Press(input, PRVSLY_USAGE_F10);
  const Picture in_menu = DrawIn(kLargest, input, values);
  Check(input.Where() == f12::Place::Menu && BarOf(in_menu, kLargest, machine) == main_bar && BarOf(in_menu, kLargest, startup) == ordinary_bar,
        kName, "with the keyboard in the menu the panel in front wears the main window's bar, the one behind still an ordinary one");
  Press(input, PRVSLY_USAGE_F10);

  input.Show(f12::PanelId::Startup);
  const Picture startup_key = DrawIn(kLargest, input, values);
  Check(BarOf(startup_key, kLargest, startup) == key_bar && BarOf(startup_key, kLargest, machine) == ordinary_bar &&
            SameIn(startup_key, alone(f12::PanelId::Startup), kLargest, startup),
        kName, "brought to front, the other panel is the key window, drawn whole over the first");
}

/** @brief The Machine panel shows the ROM chosen for its machine and the Info panel the one the NeXT runs, both open at once. */
void TestRomReadings() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Show(f12::PanelId::Info);
  input.Show(f12::PanelId::Machine);
  f12::MenuTexts running;
  prvsly::At(std::span{running.readings}, static_cast<std::size_t>(f12::Setting::Rom)) = "Rev_2.5_v66.BIN";
  f12::MenuTexts chosen = running;
  chosen.chosen_rom = "Rev_3.3_v74.BIN";
  const f12::Box machine_rom = BoxOf(f12::LayoutOf(f12::PanelId::Machine), f12::PartKind::Reading, f12::Setting::Rom, -1);
  Check(DifferIn(Draw(input, values, running), Draw(input, values, chosen), machine_rom), kName,
        "the Machine panel's ROM reading shows the ROM chosen for its machine");
  input.Show(f12::PanelId::Info);
  const f12::Box info_rom = BoxOf(f12::LayoutOf(f12::PanelId::Info), f12::PartKind::Reading, f12::Setting::Rom, -1);
  Check(!DifferIn(Draw(input, values, running), Draw(input, values, chosen), info_rom), kName,
        "and the Info panel's the ROM the NeXT runs, whichever is chosen");
}

}  // namespace

int main() {
  TestMenu();
  TestRadios();
  TestShownControls();
  TestCooling();
  TestEntries();
  TestAdminPasswordEntries();
  TestNetworks();
  TestQuestion();
  TestChooser();
  TestNewBlankDisk();
  TestChooseRom();
  TestDisabledButtons();
  TestStartDiskProtection();
  TestMachine();
  TestDimension();
  TestOfferedSteps();
  TestSwitchNotes();
  TestSliderFigures();
  TestTimeZone();
  TestLongReading();
  TestBoard();
  TestVersions();
  TestLamps();
  TestMessage();
  TestProgressBar();
  TestAreas();
  TestMovedPanel();
  TestWindows();
  TestRomReadings();
  return prvsly::test::Finish();
}
