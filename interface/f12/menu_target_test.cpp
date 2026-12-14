//
// menu_target_test.cpp
//
// Tests what a click on the Cockpit's picture lands on
// (interface/f12/menu_target.hpp): an entry in the row it is shown in, the
// Cooling entry only with a fan connector, a radio button with its
// option, a thing on a shelf, a slider's step, a list's row, a button,
// nothing on a label, a control not there now or a model the board doesn't
// come in, and while a question is asked only its two buttons, where the
// picture draws them; the time zone's pop-up list and its map, which picks
// the nearest city's zone, and while its list is up only the list's rows; the
// key window's title bar, and a moved panel's parts
// where it stands now; and with several panels open, the front one under
// the pointer: a close button, a title bar, and a panel behind the key
// window as a whole.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_target.hpp"

#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/panel_place.hpp"
#include "interface/f12/test_layout.hpp"

#include "core/input/usages.h"
#include "core/storage/boot_medium.hpp"
#include "core/network/time_zone_table.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/browser.hpp"
#include "interface/nextstep/scroller.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_tokens.hpp"
#include "prvsly_world_map.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using f12::testing::BoxOf;
using f12::testing::Middle;
namespace kit = prvsly::kit;
using prvsly::test::Check;

constexpr const char *kName = "cockpit target";
/// The entries' places, as `f12::Entries()` lists them.
constexpr int kDisks = 3;
constexpr int kMachine = 7;      ///< As `kDisks`.
constexpr int kStartup = 10;      ///< As `kDisks`.
constexpr int kDisplay = 4;      ///< As `kMachine`.
constexpr int kNetwork = 8;      ///< As `kMachine`.
constexpr int kAdministration = 1;  ///< As `kMachine`.
constexpr int kCooling = 2;      ///< As `kMachine`, shown only on a board with a fan connector.
constexpr int kRestartNext = 11;  ///< As `kMachine`.
/// The memory slider's last step, its fifth.
constexpr int kLastMemory = 4;
/// The first optical drive's row in the Disks panel's list.
constexpr int kOpticalDrive = 7;
/// Berlin's place in `prvsly::kNamedZones` and on the map.
constexpr std::size_t kBerlin = 13;
/// A password of the shortest length an admin takes, `8` characters.
constexpr std::string_view kLongEnoughPassword = "12345678";
/// The mockup's picture, which every part's layout is measured in.
constexpr f12::MenuSize kMockup{.width = f12::kPictureWidth, .height = f12::kPictureHeight};
/// The largest picture, on a display of `1920` by `1080`.
constexpr f12::MenuSize kLargest{.width = f12::kAreaWidthMax, .height = f12::kAreaHeightMax};

/**
 * @brief A pixel moved as a question stands in a picture.
 * @param pixel The pixel in the mockup's picture.
 * @param area The picture.
 * @return It moved by `f12::AttentionOffset()`.
 */
prvsly::nextstep::Point MovedIn(prvsly::nextstep::Point pixel, f12::MenuSize area) {
  const prvsly::nextstep::Point offset = f12::AttentionOffset(area);
  return {.column = pixel.column + offset.column, .row = pixel.row + offset.row};
}

/**
 * @brief The middle of the row an entry is shown in.
 * @param values The values, which say which entries are shown.
 * @param entry The entry's place in `f12::Entries()`; one that is shown now.
 * @return The middle of its row's box in the mockup's picture.
 */
prvsly::nextstep::Point EntryMiddle(const f12::MenuValues &values, int entry) {
  const auto index = static_cast<std::size_t>(entry);
  const auto omitted = index - *f12::ShownEntriesOf(values).RowOf(entry);
  auto middle = Middle(f12::MenuEntryBoxes()[index]);
  middle.row -= static_cast<int>(omitted) * kit::kRow;
  return middle;
}

/**
 * @brief Opens an entry by a click on it.
 * @param input The menu's input.
 * @param values The values.
 * @param entry The entry's place in `f12::Entries()`; one that is shown now.
 */
void Open(f12::MenuInput &input, const f12::MenuValues &values, int entry) {
  input.Click(f12::TargetAt(input, values, kMockup, EntryMiddle(values, entry)));
}

void TestEntries() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  const f12::Target target = f12::TargetAt(input, values, kMockup, EntryMiddle(values, kMachine));
  Check(target.kind == f12::Target::Kind::Entry && target.entry == kMachine, kName, "a click on an entry lands on it");
  Check(f12::TargetAt(input, values, kMockup, {.column = 799, .row = 599}).kind == f12::Target::Kind::None, kName,
        "one on the desk lands on nothing");
  const prvsly::nextstep::Point cooling_row = Middle(f12::MenuEntryBoxes()[kCooling]);
  Check(f12::TargetAt(input, values, kMockup, cooling_row).entry == kDisks, kName,
        "without a fan connector the row under Administration is Disks'");
  values.SetFanChoice(true);
  Check(f12::TargetAt(input, values, kMockup, cooling_row).entry == kCooling &&
            f12::TargetAt(input, values, kMockup, EntryMiddle(values, kRestartNext)).entry == kRestartNext,
        kName, "with one it is Cooling's, and Restart NeXT remains reachable");
}

void TestMenuGroups() {
  using prvsly::card::Device;
  const auto saved = prvsly::card::mounted_device;
  for (const auto device : {Device::SdCard, Device::EmbeddedMmc}) {
    prvsly::card::mounted_device = device;
    for (const bool fan : {false, true}) {
      f12::MenuValues values;
      values.SetFanChoice(fan);
      f12::MenuInput input(values);
      input.Open();
      const auto shown = f12::ShownEntriesOf(values);
      bool aligned = true;
      for (std::size_t row = 0; row < shown.count; ++row) {
        const auto entry = static_cast<int>(shown.indexes.at(row));
        input.Key({.usage = PRVSLY_USAGE_DOWN});
        const auto middle = EntryMiddle(values, entry);
        const int top = middle.row - kit::kRow / 2;
        const auto target = [&](int y) {
          return f12::TargetAt(input, values, kMockup, {.column = middle.column, .row = y});
        };
        aligned = aligned && input.Lit() == entry && target(top).entry == entry && target(top + kit::kRow - 1).entry == entry;
        if (entry == kAdministration || entry == kRestartNext) {
          for (int y = top - kit::kMenuSeparatorHeight; y < top; ++y) {
            const auto gap = target(y);
            aligned = aligned && gap.kind == f12::Target::Kind::None && input.Click(gap).kind == f12::Outcome::Kind::None &&
                      input.Lit() == entry && !input.KeyPanel() && !input.Asking();
          }
        }
      }
      input.Key({.usage = PRVSLY_USAGE_DOWN});
      Check(aligned && input.Lit() == 0, kName, "keyboard and pointer agree across both gaps for every fan and eMMC combination");
    }
  }
  prvsly::card::mounted_device = saved;
}

void TestControls() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kStartup);
  const f12::PanelLayout &startup = f12::LayoutOf(f12::PanelId::Startup);
  const f12::Target radio =
      f12::TargetAt(input, values, kMockup, Middle(BoxOf(startup, f12::PartKind::Radio, f12::Setting::StartFrom, 3)));
  Check(radio.kind == f12::Target::Kind::Control && radio.control == f12::ControlOf(f12::PanelId::Startup, f12::Setting::StartFrom) &&
            radio.option == 3,
        kName, "a click on a radio button lands on its group with its option");

  Open(input, values, kMachine);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Target station = f12::TargetAt(input, values, kMockup, Middle(BoxOf(machine, f12::PartKind::Thing, f12::Setting::Model, 2)));
  Check(station.option == 2 && station.control == f12::ControlOf(f12::PanelId::Machine, f12::Setting::Model), kName,
        "a click on a thing on the shelf lands on the shelf with that board");
  values.SetRows(f12::Setting::Variant, 1);
  const f12::Target color = f12::TargetAt(input, values, kMockup, Middle(BoxOf(machine, f12::PartKind::Radio, f12::Setting::Variant, 2)));
  const f12::Target standard = f12::TargetAt(input, values, kMockup, Middle(BoxOf(machine, f12::PartKind::Radio, f12::Setting::Variant, 0)));
  Check(color.kind == f12::Target::Kind::None && standard.option == 0, kName,
        "a model the board doesn't come in takes no click, one it comes in does");
  values.SetRows(f12::Setting::Variant, 0);
  const f12::Box memory = BoxOf(machine, f12::PartKind::Slider, f12::Setting::Memory, -1);
  const f12::Target slider = f12::TargetAt(
      input, values, kMockup, {.column = static_cast<int>(memory.left + memory.width) - 1, .row = static_cast<int>(Middle(memory).row)});
  Check(slider.option == kLastMemory, kName, "a click at a slider's right end lands on its last step");
  values.SetRows(f12::Setting::Memory, 3);
  const f12::Target fewer = f12::TargetAt(
      input, values, kMockup, {.column = static_cast<int>(memory.left + memory.width) - 1, .row = static_cast<int>(Middle(memory).row)});
  Check(fewer.option == 2, kName, "on one offering three steps, on its third");
  values.SetRows(f12::Setting::Memory, 0);

  Open(input, values, kNetwork);
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  const auto scan = std::ranges::find_if(network.parts, [](const f12::Part &part) { return part.action == f12::Action::ScanWifi; });
  const f12::Target button = f12::TargetAt(input, values, kMockup, Middle(scan->box));
  Check(button.control == f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi), kName, "a click on a button lands on it");
  const auto label = std::ranges::find_if(network.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Label; });
  Check(f12::TargetAt(input, values, kMockup, Middle(label->box)).kind == f12::Target::Kind::None, kName, "one on a label lands on nothing");
  const f12::Box list = BoxOf(network, f12::PartKind::List, f12::Setting::WifiNetwork, -1);
  const prvsly::nextstep::Point first_row{.column = static_cast<int>(list.left + list.width) - 10, .row = static_cast<int>(list.top) + 8};
  Check(f12::TargetAt(input, values, kMockup, first_row).option == -1, kName, "a list of no networks has no row to land on");
  values.SetRows(f12::Setting::WifiNetwork, 3);
  Check(f12::TargetAt(input, values, kMockup, first_row).option == 0, kName, "a filled one has");
}

void TestMoreControls() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kStartup);
  const f12::Target verbose =
      f12::TargetAt(input, values, kMockup, Middle(BoxOf(f12::LayoutOf(f12::PanelId::Startup), f12::PartKind::Switch, f12::Setting::Verbose, -1)));
  Check(verbose.control == f12::ControlOf(f12::PanelId::Startup, f12::Setting::Verbose) && verbose.option == -1, kName,
        "a click on a switch lands on it");

  Open(input, values, kMachine);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Target figure = f12::TargetAt(input, values, kMockup, Middle(BoxOf(machine, f12::PartKind::Figure, f12::Setting::Memory, -1)));
  Check(figure.control == f12::ControlOf(f12::PanelId::Machine, f12::Setting::Memory) && figure.option == -1, kName,
        "one on the figure beside a slider lands on the slider and picks no step");
  const f12::Box last = BoxOf(machine, f12::PartKind::Thing, f12::Setting::Model, 2);
  const prvsly::nextstep::Point beside{.column = static_cast<int>(last.left + last.width) + 3, .row = Middle(last).row};
  Check(f12::TargetAt(input, values, kMockup, beside).kind == f12::Target::Kind::None, kName,
        "one between the shelf and the models lands on nothing");

  Open(input, values, kNetwork);
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  Check(f12::TargetAt(input, values, kMockup, Middle(BoxOf(network, f12::PartKind::Entry, f12::Setting::WifiName, -1))).control ==
            f12::ControlOf(f12::PanelId::Network, f12::Setting::WifiName),
        kName, "one on an entry lands on it");
  const f12::Target city = f12::TargetAt(input, values, kMockup, Middle(BoxOf(network, f12::PartKind::PopUp, f12::Setting::TimeZone, -1)));
  Check(city.control == f12::ControlOf(f12::PanelId::Network, f12::Setting::TimeZone) && city.option == -1 &&
            f12::TargetAt(input, values, kMockup, Middle(BoxOf(network, f12::PartKind::Reading, f12::Setting::Address, -1))).kind ==
                f12::Target::Kind::None,
        kName, "one on the time zone's pop-up list lands on it with no city, one on the address on nothing");
  const auto map = std::ranges::find_if(network.parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Map; });
  const kit::MapZone &berlin = kit::kWorldMapZones.at(kBerlin);
  const f12::Target zone = f12::TargetAt(
      input, values, kMockup,
      {.column = static_cast<int>(map->inner.left) + berlin.column, .row = static_cast<int>(map->inner.top) + berlin.row});
  Check(berlin.name == "Europe/Berlin" && zone.control == city.control && zone.option == static_cast<int>(kBerlin), kName,
        "one on the map at Berlin lands on the time zone with Berlin's zone");
  Check(f12::TargetAt(input, values, kMockup, {.column = static_cast<int>(map->box.left), .row = static_cast<int>(map->box.top)}).kind ==
            f12::Target::Kind::None,
        kName, "and one on the map's sunken edge on nothing");
  const f12::Box list = BoxOf(network, f12::PartKind::List, f12::Setting::WifiNetwork, -1);
  values.SetRows(f12::Setting::WifiNetwork, 3);
  const f12::Target bar = f12::TargetAt(input, values, kMockup, {.column = static_cast<int>(list.left) + 4, .row = static_cast<int>(list.top) + 8});
  Check(bar.control == f12::ControlOf(f12::PanelId::Network, f12::Setting::WifiNetwork) && bar.option == -1, kName,
        "one on a list's scroller lands on the list and picks no row");

  Open(input, values, kAdministration);
  const f12::PanelLayout &administration = f12::LayoutOf(f12::PanelId::Administration);
  Check(input.KeyPanel() == f12::PanelId::Administration &&
            f12::TargetAt(input, values, kMockup, Middle(BoxOf(administration, f12::PartKind::Switch, f12::Setting::Utcp, -1))).control ==
                f12::ControlOf(f12::PanelId::Administration, f12::Setting::Utcp),
        kName, "a click on the Administration panel's UTCP lands on its switch");
  Check(f12::TargetAt(input, values, kMockup, Middle(BoxOf(administration, f12::PartKind::Entry, f12::Setting::AdminPasswordAgain, -1))).control ==
                f12::ControlOf(f12::PanelId::Administration, f12::Setting::AdminPasswordAgain) &&
            f12::TargetAt(input, values, kMockup, Middle(BoxOf(administration, f12::PartKind::Note, f12::Setting::AdminPassword, -1))).kind ==
                f12::Target::Kind::None,
        kName, "one on Repeat Password lands on it, one on the note under New Password on nothing");
  const auto set = std::ranges::find_if(administration.parts, [](const f12::Part &part) { return part.action == f12::Action::SetAdminPassword; });
  Check(set != administration.parts.end() && f12::TargetAt(input, values, kMockup, Middle(set->box)).kind == f12::Target::Kind::None, kName,
        "one on Set Password... lands on nothing while the entries are empty");
  values.SetText(f12::Setting::AdminPassword, kLongEnoughPassword);
  values.SetText(f12::Setting::AdminPasswordAgain, kLongEnoughPassword);
  Check(f12::TargetAt(input, values, kMockup, Middle(set->box)).control == f12::ButtonOf(f12::PanelId::Administration, f12::Action::SetAdminPassword),
        kName, "and on the button once both hold the shortest password");
}

void TestShown() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kDisplay);
  const prvsly::nextstep::Point resolution =
      Middle(BoxOf(f12::LayoutOf(f12::PanelId::Display), f12::PartKind::Radio, f12::Setting::Resolution, 0));
  Check(f12::TargetAt(input, values, kMockup, resolution).kind == f12::Target::Kind::None, kName,
        "a resolution that doesn't apply takes no click");
  values.SetResolutionChoice(true);
  Check(f12::TargetAt(input, values, kMockup, resolution).kind == f12::Target::Kind::Control, kName, "one that applies does");

  Open(input, values, kMachine);
  const prvsly::nextstep::Point boost =
      Middle(BoxOf(f12::LayoutOf(f12::PanelId::Machine, {.boost = true}), f12::PartKind::Switch, f12::Setting::ArmBoost, -1));
  Check(f12::TargetAt(input, values, kMockup, boost).kind == f12::Target::Kind::None, kName,
        "on a board that does not boost, a click where the ARM switch would stand lands on nothing");
  values.SetArmBoostChoice(true);
  Check(f12::TargetAt(input, values, kMockup, boost).control == f12::ControlOf(f12::PanelId::Machine, f12::Setting::ArmBoost), kName,
        "on one that boosts it lands on the switch");
}

/**
 * @brief What a click in the middle of a Disks panel button lands on.
 * @param input The menu's input, the Disks panel open.
 * @param values The values.
 * @param action The button's action.
 * @return The target.
 */
f12::Target ClickOnDisksButton(const f12::MenuInput &input, const f12::MenuValues &values, f12::Action action) {
  const f12::PanelLayout &disks = f12::LayoutOf(f12::PanelId::Disks);
  const auto button = std::ranges::find_if(disks.parts, [action](const f12::Part &part) { return part.action == action; });
  return f12::TargetAt(input, values, kMockup, Middle(button->box));
}

void TestDisabled() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kDisks);
  Check(ClickOnDisksButton(input, values, f12::Action::Eject).kind == f12::Target::Kind::None &&
            ClickOnDisksButton(input, values, f12::Action::NewBlankDisk).control == f12::ButtonOf(f12::PanelId::Disks, f12::Action::NewBlankDisk) &&
            ClickOnDisksButton(input, values, f12::Action::InsertDisk).control == f12::ButtonOf(f12::PanelId::Disks, f12::Action::InsertDisk),
        kName, "a click on Eject lands on nothing while the drive has no disk, the other two buttons take one");
  values.SetDiskInDrive(true);
  Check(ClickOnDisksButton(input, values, f12::Action::Eject).control == f12::ButtonOf(f12::PanelId::Disks, f12::Action::Eject), kName,
        "and with a disk in it Eject takes one");
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  Check(ClickOnDisksButton(input, values, f12::Action::NewBlankDisk).kind == f12::Target::Kind::None &&
            ClickOnDisksButton(input, values, f12::Action::InsertDisk).kind == f12::Target::Kind::Control,
        kName, "an optical drive takes no click on New Blank Disk...");
}

void TestQuestion() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kRestartNext);
  const f12::QuestionButtons buttons =
      f12::QuestionButtonsOf(f12::QuestionLayout(f12::Action::RestartNext), *f12::QuestionFor(f12::Action::RestartNext));
  Check(f12::TargetAt(input, values, kMockup, Middle(buttons.safe)).kind == f12::Target::Kind::Cancel &&
            f12::TargetAt(input, values, kMockup, Middle(buttons.acting)).kind == f12::Target::Kind::Acting,
        kName, "a question's buttons take a click where the picture draws them");
  Check(f12::TargetAt(input, values, kMockup, Middle(f12::MenuEntryBoxes()[0])).kind == f12::Target::Kind::None, kName,
        "and nothing else does while it asks");
  Check(f12::TargetAt(input, values, kLargest, MovedIn(Middle(buttons.safe), kLargest)).kind == f12::Target::Kind::Cancel &&
            f12::TargetAt(input, values, kLargest, MovedIn(Middle(buttons.acting), kLargest)).kind == f12::Target::Kind::Acting &&
            f12::TargetAt(input, values, kLargest, Middle(buttons.acting)).kind == f12::Target::Kind::None,
        kName, "in a larger picture its buttons take a click where it stands, centered and a tenth down, and not where the mockup put them");
}

void TestLargerPicture() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(f12::TargetAt(input, values, kLargest, EntryMiddle(values, kMachine)).entry == kMachine, kName,
        "in a larger picture the menu's entries stay where the mockup puts them");
  Open(input, values, kNetwork);
  const auto scan =
      std::ranges::find_if(f12::LayoutOf(f12::PanelId::Network).parts, [](const f12::Part &part) { return part.action == f12::Action::ScanWifi; });
  Check(f12::TargetAt(input, values, kLargest, Middle(scan->box)).control == f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi), kName,
        "and so do a panel's parts");
}

void TestPopUpList() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kNetwork);
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  input.Click(f12::TargetAt(input, values, kMockup, Middle(BoxOf(network, f12::PartKind::PopUp, f12::Setting::TimeZone, -1))));
  const std::optional<f12::PopUpShown> shown = f12::PopUpShownOf(input, values, kMockup);
  Check(input.PopUp() == f12::ControlOf(f12::PanelId::Network, f12::Setting::TimeZone) && shown.has_value() &&
            shown->rows.size() == prvsly::kNamedZones.size(),
        kName, "a press on the pop-up list brings its list of every city up");
  const prvsly::nextstep::Point third{.column = shown->list.left + 10, .row = shown->list.top + (2 * kit::kRow) + 3};
  const f12::Target row = f12::TargetAt(input, values, kMockup, third);
  Check(row.kind == f12::Target::Kind::PopUpRow && row.option == 2 &&
            f12::DragTargetAt(input, values, kMockup, third).option == 2,
        kName, "a pixel on its third row lands on that row, pressed or dragged over");
  const f12::Target off = f12::TargetAt(input, values, kMockup, EntryMiddle(values, kMachine));
  Check(!f12::Contains(shown->list, EntryMiddle(values, kMachine)) && off.kind == f12::Target::Kind::PopUpRow && off.option == -1,
        kName, "and one off it, on the menu's entry, on no row rather than on the entry");
}

void TestDrag() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kMachine);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const f12::Box memory = BoxOf(machine, f12::PartKind::Slider, f12::Setting::Memory, -1);
  const int middle_row = static_cast<int>(Middle(memory).row);
  Check(f12::DragTargetAt(input, values, kMockup, {.column = 0, .row = middle_row}).kind == f12::Target::Kind::None, kName,
        "no drag, no target");
  input.Click(f12::TargetAt(input, values, kMockup, {.column = static_cast<int>(memory.left + memory.width) - 1, .row = middle_row}));
  const f12::Control *control = f12::ControlOf(f12::PanelId::Machine, f12::Setting::Memory);
  const f12::Target far_right = f12::DragTargetAt(input, values, kMockup, {.column = f12::kPictureWidth - 1, .row = 0});
  Check(input.Dragging() == control && far_right.kind == f12::Target::Kind::Control && far_right.control == control &&
            far_right.option == kLastMemory,
        kName, "a pointer past the slider's right end, above it, is on its last step");
  const f12::Target far_left = f12::DragTargetAt(input, values, kMockup, {.column = 0, .row = f12::kPictureHeight - 1});
  Check(far_left.control == control && far_left.option == 0, kName, "one past its left end, below it, on its first");
  const f12::Target inside = f12::DragTargetAt(input, values, kMockup, {.column = static_cast<int>(memory.left + memory.width) - 1, .row = middle_row});
  Check(inside.option == kLastMemory, kName, "one over it on the step it stands on, as a click is");
  values.SetRows(f12::Setting::Memory, 3);
  Check(f12::DragTargetAt(input, values, kMockup, {.column = f12::kPictureWidth - 1, .row = 0}).option == 2, kName,
        "a slider that offers three steps ends on its third");
  input.Release({});
  Check(f12::DragTargetAt(input, values, kMockup, {.column = f12::kPictureWidth - 1, .row = 0}).kind == f12::Target::Kind::None, kName,
        "once let go, no target");
}

/**
 * @brief A pixel moved by as much as a panel stands from its layout's place.
 * @param pixel The pixel where the layout puts it.
 * @param shift The panel's shift (`f12::PanelShift()`).
 * @return It moved.
 */
prvsly::nextstep::Point Shifted(prvsly::nextstep::Point pixel, prvsly::nextstep::Point shift) {
  return {.column = pixel.column + shift.column, .row = pixel.row + shift.row};
}

void TestMovedPanel() {
  namespace nextstep = prvsly::nextstep;
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kNetwork);
  const f12::PanelLayout &network = f12::LayoutOf(f12::PanelId::Network);
  const nextstep::Rect laid_out = f12::PanelFrame(network, std::nullopt, kLargest);
  Check(f12::TargetAt(input, values, kLargest, Middle(nextstep::TitleBarOf(laid_out))).kind == f12::Target::Kind::TitleBar, kName,
        "a press on the open panel's title bar lands on it");

  values.SetPanelPlace(f12::PanelId::Network, nextstep::Point{.column = laid_out.left + 100, .row = laid_out.top + 100});
  const nextstep::Rect moved = f12::PanelFrame(network, values.PanelPlace(f12::PanelId::Network), kLargest);
  const nextstep::Point shift = f12::PanelShift(network, moved);
  const auto scan = std::ranges::find_if(network.parts, [](const f12::Part &part) { return part.action == f12::Action::ScanWifi; });
  Check(shift.column == 100 && shift.row == 100 &&
            f12::TargetAt(input, values, kLargest, Shifted(Middle(scan->box), shift)).control ==
                f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi) &&
            f12::TargetAt(input, values, kLargest, Middle(nextstep::TitleBarOf(moved))).kind == f12::Target::Kind::TitleBar,
        kName, "a moved panel's button and title bar take a press where the panel stands now");

  values.SetPanelPlace(f12::PanelId::Network, nextstep::Point{.column = 0, .row = laid_out.top});
  const nextstep::Rect over = f12::PanelFrame(network, values.PanelPlace(f12::PanelId::Network), kLargest);
  const nextstep::Point entry = EntryMiddle(values, kMachine);
  Check(f12::Contains(over, entry) && f12::TargetAt(input, values, kLargest, entry).kind != f12::Target::Kind::Entry, kName,
        "a panel moved over the menu takes the press, not the entry under it");

  values.SetPanelPlace(f12::PanelId::Network, nextstep::Point{.column = laid_out.left + 400, .row = laid_out.top});
  Check(f12::TargetAt(input, values, kMockup, Middle(scan->box)).control == f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi), kName,
        "a place that does not fit the picture leaves the panel's parts where the layout puts them");
}

void TestMovedDrag() {
  namespace nextstep = prvsly::nextstep;
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Open(input, values, kMachine);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  const nextstep::Rect laid_out = f12::PanelFrame(machine, std::nullopt, kLargest);
  values.SetPanelPlace(f12::PanelId::Machine, nextstep::Point{.column = laid_out.left + 200, .row = laid_out.top});
  const nextstep::Point shift{.column = 200, .row = 0};
  const f12::Box memory = BoxOf(machine, f12::PartKind::Slider, f12::Setting::Memory, -1);
  const nextstep::Point right_end{.column = static_cast<int>(memory.left + memory.width) - 1, .row = static_cast<int>(Middle(memory).row)};
  input.Click(f12::TargetAt(input, values, kLargest, Shifted(right_end, shift)));
  const f12::Control *control = f12::ControlOf(f12::PanelId::Machine, f12::Setting::Memory);
  const nextstep::Point left_end{.column = static_cast<int>(memory.left), .row = right_end.row};
  Check(input.Dragging() == control && f12::DragTargetAt(input, values, kLargest, Shifted(right_end, shift)).option == kLastMemory &&
            f12::DragTargetAt(input, values, kLargest, Shifted(left_end, shift)).option == 0 &&
            f12::DragTargetAt(input, values, kLargest, right_end).option == 0,
        kName, "a moved panel's slider follows the pointer where the slider stands now");
}

void TestWindows() {
  namespace nextstep = prvsly::nextstep;
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  // Startup behind, Machine in front, standing apart so each shows its own
  // part of the picture, and both over the place they overlap at.
  const f12::PanelLayout &startup = f12::LayoutOf(f12::PanelId::Startup);
  const f12::PanelLayout &machine = f12::LayoutOf(f12::PanelId::Machine);
  values.SetPanelPlace(f12::PanelId::Startup, nextstep::Point{.column = 100, .row = 50});
  values.SetPanelPlace(f12::PanelId::Machine, nextstep::Point{.column = 480, .row = 300});
  Open(input, values, kStartup);
  Open(input, values, kMachine);
  const nextstep::Rect behind = f12::PanelFrame(startup, values.PanelPlace(f12::PanelId::Startup), kLargest);
  const nextstep::Rect front = f12::PanelFrame(machine, values.PanelPlace(f12::PanelId::Machine), kLargest);
  Check(behind.left == 100 && front.left == 480 && f12::Contains(front, {.column = behind.left + behind.width - 1, .row = front.top + 1}),
        kName, "the two panels stand where they were put and overlap");

  const f12::Target close = f12::TargetAt(input, values, kLargest, Middle(nextstep::CloseButtonOf(front)));
  Check(close.kind == f12::Target::Kind::Close && close.panel == f12::PanelId::Machine, kName,
        "a click on the key window's close button lands on it");
  const f12::Target behind_close = f12::TargetAt(input, values, kLargest, Middle(nextstep::CloseButtonOf(behind)));
  Check(behind_close.kind == f12::Target::Kind::Close && behind_close.panel == f12::PanelId::Startup, kName,
        "and one on the close button of a panel behind on that one");
  const f12::Target bar = f12::TargetAt(input, values, kLargest, {.column = behind.left + 40, .row = Middle(nextstep::TitleBarOf(behind)).row});
  Check(bar.kind == f12::Target::Kind::TitleBar && bar.panel == f12::PanelId::Startup, kName,
        "one on the title bar of a panel behind lands on that bar");
  const prvsly::nextstep::Point radio =
      Shifted(Middle(BoxOf(startup, f12::PartKind::Radio, f12::Setting::StartFrom, 0)), f12::PanelShift(startup, behind));
  const f12::Target window = f12::TargetAt(input, values, kLargest, radio);
  Check(!f12::Contains(front, radio) && window.kind == f12::Target::Kind::Window && window.panel == f12::PanelId::Startup, kName,
        "one on a control of a panel behind lands on the panel, not on the control");
  const prvsly::nextstep::Point overlap{.column = behind.left + behind.width - 2, .row = front.top + kit::kTitleHeight + 20};
  const f12::Target covered = f12::TargetAt(input, values, kLargest, overlap);
  Check(f12::Contains(behind, overlap) && covered.kind != f12::Target::Kind::Window, kName,
        "where the key window covers a panel behind, the key window takes the press");

  input.Click(window);
  const prvsly::nextstep::Point station =
      Shifted(Middle(BoxOf(machine, f12::PartKind::Thing, f12::Setting::Model, 2)), f12::PanelShift(machine, front));
  Check(input.KeyPanel() == f12::PanelId::Startup && f12::TargetAt(input, values, kLargest, radio).kind == f12::Target::Kind::Control &&
            f12::TargetAt(input, values, kLargest, overlap).kind != f12::Target::Kind::Window,
        kName, "brought to front, its controls take a click, and it takes the press where it covers the panel now behind it");
  Check(f12::Contains(front, station) && !f12::Contains(behind, station) &&
            f12::TargetAt(input, values, kLargest, station).kind == f12::Target::Kind::Window,
        kName, "and the Machine panel, now behind, takes one on its shelf as a click on the panel");
}

void TestChooser() {
  namespace nextstep = prvsly::nextstep;
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  const f12::PanelLayout &layout = f12::ChooserLayout(f12::Action::InsertDisk);
  input.SetBrowserRows(f12::ChooserRowsInView(layout));
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  const nextstep::Rect box = f12::ChooserChoicesBox(layout);
  const f12::BrowserShown shown{input.Browser(), false};
  const nextstep::BrowserView view = shown.View();
  const nextstep::Rect list = nextstep::ScrollerContent(nextstep::BrowserColumnAt(box, 1).list);
  const nextstep::Point second_row{.column = list.left + 8, .row = list.top + kit::kListRow + 2};
  const f12::Target row = f12::TargetAt(input, values, kMockup, second_row);
  Check(view.first == 0 && row.kind == f12::Target::Kind::ChoiceRow && row.column == 1 && row.option == 1, kName,
        "a click on a row of the second column in view lands on it with its column and row");
  const nextstep::Rect first_list = nextstep::ScrollerContent(nextstep::BrowserColumnAt(box, 0).list);
  Check(f12::TargetAt(input, values, kMockup, {.column = first_list.left + 8, .row = first_list.top + 2}).column == 0, kName,
        "and one in the first on that column");
  Check(f12::TargetAt(input, values, kMockup, {.column = list.left + 8, .row = list.top + (4 * kit::kListRow)}).kind == f12::Target::Kind::None, kName,
        "one below the last row lands on nothing");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, f12::ChooserFor(f12::Action::InsertDisk));
  Check(f12::TargetAt(input, values, kMockup, Middle(buttons.safe)).kind == f12::Target::Kind::Cancel &&
            f12::TargetAt(input, values, kMockup, Middle(buttons.acting)).kind == f12::Target::Kind::None,
        kName, "Cancel takes a click, and Insert none while no image is chosen");
  Check(f12::TargetAt(input, values, kLargest, MovedIn(Middle(buttons.safe), kLargest)).kind == f12::Target::Kind::Cancel &&
            f12::TargetAt(input, values, kLargest, MovedIn(second_row, kLargest)).kind == f12::Target::Kind::ChoiceRow,
        kName, "in a larger picture the chooser takes them where it stands");
  input.Click(row);
  input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 1, .column = 1});
  Check(f12::TargetAt(input, values, kMockup, Middle(buttons.acting)).kind == f12::Target::Kind::Acting, kName, "Insert takes one once an image is");
  Check(f12::TargetAt(input, values, kMockup, Middle(f12::MenuEntryBoxes()[0])).kind == f12::Target::Kind::None, kName,
        "and nothing outside the panel does while it is open");
  const nextstep::Rect strip = nextstep::BrowserStrip(box);
  Check(f12::TargetAt(input, values, kMockup, {.column = strip.left + 30, .row = strip.top + 10}).kind == f12::Target::Kind::None, kName,
        "the strip's trough takes no click");
  input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 0, .column = 1});
  const nextstep::Rect path = nextstep::BrowserStrip(box);
  const f12::BrowserShown deeper{input.Browser(), false};
  bool found = false;
  for (int column = path.left; column < path.left + path.width; ++column) {
    const f12::Target target = f12::TargetAt(input, values, kMockup, {.column = column, .row = path.top + 10});
    found = found || (target.kind == f12::Target::Kind::StripArrow && target.option == -1);
  }
  Check(deeper.View().columns.size() == 3 && found, kName, "with three columns the strip's left arrow takes a click");
}

void TestNewBlankDisk() {
  namespace nextstep = prvsly::nextstep;
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  const f12::PanelLayout &layout = f12::ChooserLayout(f12::Action::NewBlankDisk);
  input.SetSizeRows(f12::ChooserRowsInView(layout));
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  const nextstep::Rect box = f12::ChooserChoicesBox(layout);
  const nextstep::Rect view = nextstep::ScrollerContent(box);
  const f12::Target row = f12::TargetAt(input, values, kMockup, {.column = view.left + 8, .row = view.top + kit::kListRow + 2});
  Check(row.kind == f12::Target::Kind::ChoiceRow && row.column == 0 && row.option == 1, kName,
        "a click on a size's row lands on it, in the list's only column");
  Check(f12::TargetAt(input, values, kMockup, {.column = view.left - 2, .row = view.top + 2}).kind != f12::Target::Kind::ChoiceRow, kName,
        "and one on the scroller's bar on no row");
  bool arrow = false;
  for (int row_at = box.top; row_at < box.top + box.height; ++row_at) {
    for (int column = box.left; column < view.left; ++column) {
      const f12::Target target = f12::TargetAt(input, values, kMockup, {.column = column, .row = row_at});
      arrow = arrow || (target.kind == f12::Target::Kind::ChoiceArrow && target.option == 1 && target.column == 0);
    }
  }
  Check(arrow, kName, "the scroller's forward arrow takes a click, as a column's does");
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(layout, f12::ChooserFor(f12::Action::NewBlankDisk));
  Check(f12::TargetAt(input, values, kMockup, Middle(buttons.safe)).kind == f12::Target::Kind::Cancel &&
            f12::TargetAt(input, values, kMockup, Middle(buttons.acting)).kind == f12::Target::Kind::Acting,
        kName, "Cancel and Create take a click, Create from the start since a size is chosen");
}

}  // namespace

int main() {
  TestEntries();
  TestMenuGroups();
  TestControls();
  TestMoreControls();
  TestShown();
  TestDisabled();
  TestQuestion();
  TestLargerPicture();
  TestPopUpList();
  TestDrag();
  TestMovedPanel();
  TestMovedDrag();
  TestWindows();
  TestChooser();
  TestNewBlankDisk();
  return prvsly::test::Finish();
}
