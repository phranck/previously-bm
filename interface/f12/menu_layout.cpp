/**
 * @file menu_layout.cpp
 * @brief Where every part of the Cockpit stands: see `menu_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_layout.hpp"

#include "core/memory/span_at.hpp"

#include "prvsly_f12_layout.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>

namespace prvsly::f12 {

namespace {

/// Each panel's layout, in `PanelId`'s order.
constexpr std::array<std::reference_wrapper<const PanelLayout>, kPanelCount> kPanelLayouts{
    generated::kInfo,          generated::kDisks,   generated::kMachine,        generated::kStartup,
    generated::kDisplay,       generated::kSound,   generated::kKeyboardMouse,  generated::kNetwork,
    generated::kAdministration, generated::kCooling};

/// A pixel's middle, half a pixel in from its edges.
constexpr float kPixelMiddle = 0.5F;
/// The layout of an action that asks no question and offers nothing to
/// choose: no parts.
constexpr PanelLayout kNoQuestion{};
/// The buttons of an attention panel that has a safe one beside the acting
/// one: `2`. One with fewer is an alert, its acting button alone.
constexpr std::size_t kQuestionButtons = 2;

}  // namespace

nextstep::Rect Snapped(const Box &box) {
  const auto left = static_cast<int>(std::lround(box.left));
  const auto top = static_cast<int>(std::lround(box.top));
  return {.left = left,
          .top = top,
          .width = static_cast<int>(std::lround(box.left + box.width)) - left,
          .height = static_cast<int>(std::lround(box.top + box.height)) - top};
}

bool Contains(const Box &box, nextstep::Point pixel) {
  const float column = static_cast<float>(pixel.column) + kPixelMiddle;
  const float row = static_cast<float>(pixel.row) + kPixelMiddle;
  return column >= box.left && column < box.left + box.width && row >= box.top && row < box.top + box.height;
}

bool Contains(const nextstep::Rect &rect, nextstep::Point pixel) {
  return pixel.column >= rect.left && pixel.column < rect.left + rect.width && pixel.row >= rect.top &&
         pixel.row < rect.top + rect.height;
}

Box MenuFrame() { return generated::kMenuFrame; }

std::span<const Box> MenuEntryBoxes() { return generated::kMenuEntries; }

std::span<const std::string_view> MenuEntryWords() { return generated::kMenuWords; }

const PanelLayout &LayoutOf(PanelId id, LayoutVariant variant) {
  if (id == PanelId::Disks && variant.other_drive) {
    return generated::kDisksOtherDrive;
  }
  if (id == PanelId::Machine) {
    if (!variant.cube) {
      return variant.boost ? generated::kMachineStationBoost : generated::kMachineStation;
    }
    if (variant.dimension) {
      return variant.boost ? generated::kMachineDimensionBoost : generated::kMachineDimension;
    }
    if (variant.boost) {
      return generated::kMachineBoost;
    }
  }
  return At(std::span{kPanelLayouts}, static_cast<std::size_t>(id)).get();
}

const PanelLayout &QuestionLayout(Action action) {
  // Restart NeXT switches the NeXT off and on at once, and Previous's own
  // dialogs ask before an eject (dlgSCSI.c, dlgOpticalDisk.c, dlgFloppy.c).
  // Restart Previously and Power Off ask too, as NeXTSTEP shuts down before
  // Previously restarts or the Pi switches off
  // (emulator/previous/machine/requests.cpp). Set Password... asks, as the
  // old password stops working and every browser signs in again; where its
  // two entries differ, it says so in an alert instead (#819).
  switch (action) {
    case Action::RestartNext:
      return generated::kQuestionRestartNext;
    case Action::RestartPreviously:
      return generated::kQuestionRestartPreviously;
    case Action::PowerOff:
      return generated::kQuestionPowerOff;
    case Action::Eject:
      return generated::kQuestionEject;
    case Action::SetAdminPassword:
      return generated::kQuestionSetAdminPassword;
    case Action::AdminPasswordsDiffer:
      return generated::kQuestionAdminPasswordsDiffer;
    default:
      return kNoQuestion;
  }
}

const PanelLayout &ChooserLayout(Action action) {
  switch (action) {
    case Action::InsertDisk:
      return generated::kChooserInsertDisk;
    case Action::NewBlankDisk:
      return generated::kChooserNewBlankDisk;
    case Action::ChooseRom:
    case Action::ChooseDimensionRom:
      return generated::kChooserChooseRom;
    default:
      return kNoQuestion;
  }
}

const Part *ChoicesPartOf(const PanelLayout &layout) {
  const auto found = std::ranges::find_if(layout.parts, [](const Part &part) { return part.kind == PartKind::Browser || part.kind == PartKind::List; });
  return found == layout.parts.end() ? nullptr : &*found;
}

bool ChoosesFromList(Action action) {
  const Part *choices = ChoicesPartOf(ChooserLayout(action));
  return choices != nullptr && choices->kind == PartKind::List;
}

Question WordsOf(const PanelLayout &layout) {
  Question words;
  bool first_line = true;
  std::size_t buttons = 0;
  for (const Part &part : layout.parts) {
    if (part.kind == PartKind::Name) {
      words.name = part.text;
    } else if (part.kind == PartKind::Line) {
      (first_line ? words.text : words.warning) = part.text;
      first_line = false;
    } else if (part.kind == PartKind::Button) {
      // Each button moves the one before it to the safe side, so the last is
      // the acting one and an alert's only button is too.
      words.safe = words.confirm;
      words.confirm = part.text;
      ++buttons;
    }
  }
  if (buttons < kQuestionButtons) {
    words.safe = {};
  }
  return words;
}

Question ChooserFor(Action action) {
  const PanelLayout &layout = ChooserLayout(action);
  if (layout.parts.empty()) {
    return {};
  }
  Question words = WordsOf(layout);
  words.action = action;
  words.returns = true;
  return words;
}

std::optional<Question> QuestionFor(Action action) {
  const PanelLayout &layout = QuestionLayout(action);
  if (layout.parts.empty()) {
    return std::nullopt;
  }
  Question question = WordsOf(layout);
  question.action = action;
  // An alert's OK costs nothing, so Return presses it, as the kit's panel
  // that is not `dangerous` takes Return.
  question.returns = question.safe.empty();
  return question;
}

const PanelLayout &MessageLayout(prvsly_stop stop) {
  switch (stop) {
    case PRVSLY_STOP_SWITCHED_OFF:
      return generated::kMessageSwitchedOff;
    case PRVSLY_STOP_HALTED:
      return generated::kMessageHalted;
    default:
      return generated::kMessagePreviousStopped;
  }
}

const PanelLayout &NoStartDiskLayout(prvsly_start_disk disk) {
  switch (disk) {
    case PRVSLY_START_DISK_SCSI:
      return generated::kMessageNoStartScsiDisk;
    case PRVSLY_START_DISK_OPTICAL:
      return generated::kMessageNoStartOpticalDisk;
    default:
      return generated::kMessageNoStartFloppyDisk;
  }
}

const PanelLayout &FirstStartLayout(FirstStartMessage message) {
  switch (message) {
    case FirstStartMessage::Fetching:
      return generated::kMessageFirstStartFetching;
    case FirstStartMessage::Unpacking:
      return generated::kMessageFirstStartUnpacking;
    case FirstStartMessage::NoNetwork:
      return generated::kMessageFirstStartNoNetwork;
    case FirstStartMessage::NoWifi:
      return generated::kMessageFirstStartNoWifi;
    case FirstStartMessage::Failed:
      return generated::kMessageFirstStartFailed;
    case FirstStartMessage::Waiting:
      break;
  }
  return generated::kMessageFirstStartWaiting;
}

}  // namespace prvsly::f12
