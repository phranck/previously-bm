//
// menu_message_test.cpp
//
// Tests the messages why the NeXT stopped and the one before it starts from a
// disk no drive holds (interface/f12/menu_message.hpp): each one's words as
// the mockup has them measured, the reason in place of the sample after
// Previous stopped, which shows again after the menu, the drives each No
// Start Disk names, what each button answers, Return on the
// acting button, Tab, the arrows and Space on the ring, F12 for the menu,
// Escape for nothing, and a click on either button or beside them. For a
// card's first start: which message shows as it stands, the system, how far
// it is, the Wi-Fi network and why it failed in place of the mockup's
// samples, the bar of the fetch and the unpacking, and what its buttons answer.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_message.hpp"

#include "interface/f12/menu_layout.hpp"
#include "interface/f12/test_layout.hpp"

#include "core/input/usages.h"
#include "core/testing/check.hpp"

#include <algorithm>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using f12::Reply;
using prvsly::test::Check;

constexpr const char *kName = "control board message";
/// A reason Previous stopped for, longer than the mockup's sample.
constexpr std::string_view kWhy = "The NeXT Computer's ROM /roms/Rev_1.0_v41.BIN is not on the card.";
/// The mockup's picture, which the messages' layouts are measured in.
constexpr f12::MenuSize kMockup{.width = f12::kPictureWidth, .height = f12::kPictureHeight};
/// A picture of `1024` by `600`, as on next4's display, where a message
/// stands centered across.
constexpr f12::MenuSize kWide{.width = 1024, .height = 600};

void TestWords() {
  const f12::Message off = f12::MessageFor(PRVSLY_STOP_SWITCHED_OFF, {});
  Check(off.panel.name == "Switched Off" && off.panel.text == "The NeXT has switched itself off." &&
            off.panel.safe == "Power Off Previously" && off.panel.confirm == "Switch NeXT On" && off.panel.returns,
        kName, "Switched Off says what the mockup says, and Return switches the NeXT on");
  Check(off.safe == Reply::PowerOff && off.acting == Reply::SwitchOn, kName, "its buttons power off and switch on");
  const f12::Message halted = f12::MessageFor(PRVSLY_STOP_HALTED, kWhy);
  Check(halted.panel.name == "CPU Halted" && halted.panel.safe == "Previously Menu..." && halted.panel.confirm == "Restart NeXT" &&
            halted.panel.text != kWhy && halted.safe == Reply::MachinePanel && halted.acting == Reply::SwitchOn,
        kName, "CPU Halted opens the menu on the Machine panel or restarts the NeXT, and keeps its own words");
  const f12::Message stopped = f12::MessageFor(PRVSLY_STOP_PREVIOUS, kWhy);
  Check(stopped.panel.name == "Previous Stopped" && stopped.panel.text == kWhy &&
            stopped.panel.warning == "The log says more, as the User Guide explains." && stopped.safe == Reply::PowerOff &&
            stopped.acting == Reply::RestartPreviously,
        kName, "Previous Stopped says why, and powers off or restarts Previously");
  Check(stopped.again_after_menu && !off.again_after_menu && !halted.again_after_menu, kName,
        "only Previous Stopped shows again after the menu, as there is no NeXT to start");
}

void TestNoStartDisk() {
  const f12::Message scsi = f12::NoStartDiskMessage(PRVSLY_START_DISK_SCSI);
  Check(scsi.panel.name == "No Start Disk" && scsi.panel.text == "The NeXT starts from SCSI Disk, and no SCSI drive holds a disk." &&
            scsi.panel.warning == "Insert a disk or choose another start device." && scsi.panel.safe == "Start NeXT" &&
            scsi.panel.confirm == "Previously Menu..." && scsi.panel.returns,
        kName, "No Start Disk for SCSI Disk says what the mockup says, and Return opens the menu");
  Check(scsi.safe == Reply::SwitchOn && scsi.acting == Reply::DisksPanel && !scsi.again_after_menu, kName,
        "its buttons start the NeXT as it is set or open the Disks panel, and the menu ends it");
  Check(f12::NoStartDiskMessage(PRVSLY_START_DISK_OPTICAL).panel.text ==
                "The NeXT starts from Optical Disk, and no optical drive holds a disk." &&
            f12::NoStartDiskMessage(PRVSLY_START_DISK_FLOPPY).panel.text ==
                "The NeXT starts from Floppy Disk, and no floppy drive holds a disk.",
        kName, "the optical and the floppy message name their own drives");
  Check(f12::NoStartDiskMessage(PRVSLY_START_DISK_OPTICAL).panel.warning == scsi.panel.warning &&
            f12::NoStartDiskMessage(PRVSLY_START_DISK_FLOPPY).panel.warning == scsi.panel.warning,
        kName, "all missing-disk messages offer the same next step without predicting a ROM's response");
  const f12::MessageInput input(scsi);
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(f12::NoStartDiskLayout(PRVSLY_START_DISK_SCSI), scsi.panel);
  Check(input.Click(kMockup, f12::testing::Middle(buttons.safe)) == Reply::SwitchOn &&
            input.Click(kMockup, f12::testing::Middle(buttons.acting)) == Reply::DisksPanel,
        kName, "a click on Start NeXT or Previously Menu... answers as it does");
}

void TestKeys() {
  const f12::Message message = f12::MessageFor(PRVSLY_STOP_SWITCHED_OFF, {});
  f12::MessageInput input(message);
  Check(!input.ActingFocused() && input.Key(PRVSLY_USAGE_SPACE) == Reply::PowerOff, kName,
        "the ring starts on the safe button, which Space presses");
  Check(input.Key(PRVSLY_USAGE_TAB) == Reply::Moved && input.ActingFocused() && input.Key(PRVSLY_USAGE_SPACE) == Reply::SwitchOn,
        kName, "Tab moves it to the acting one");
  Check(input.Key(PRVSLY_USAGE_LEFT) == Reply::Moved && !input.ActingFocused() && input.Key(PRVSLY_USAGE_RIGHT) == Reply::Moved &&
            input.ActingFocused(),
        kName, "and the arrows move it either way");
  Check(input.Key(PRVSLY_USAGE_LEFT) == Reply::Moved && input.Key(PRVSLY_USAGE_RETURN) == Reply::SwitchOn &&
            input.Key(PRVSLY_USAGE_KEYPAD_ENTER) == Reply::SwitchOn,
        kName, "Return and Enter press the acting button wherever the ring is");
  Check(input.Key(PRVSLY_USAGE_F12) == Reply::Menu && input.Key(PRVSLY_USAGE_ESCAPE) == Reply::None, kName,
        "F12 opens the menu, and Escape answers nothing");
}

void TestClicks() {
  const f12::Message message = f12::MessageFor(PRVSLY_STOP_HALTED, {});
  const f12::MessageInput input(message);
  const f12::QuestionButtons buttons = f12::QuestionButtonsOf(f12::MessageLayout(PRVSLY_STOP_HALTED), message.panel);
  Check(input.Click(kMockup, f12::testing::Middle(buttons.safe)) == Reply::MachinePanel &&
            input.Click(kMockup, f12::testing::Middle(buttons.acting)) == Reply::SwitchOn,
        kName, "a click on a button answers as it does");
  Check(input.Click(kMockup, {.column = buttons.safe.left - 1, .row = buttons.safe.top}) == Reply::None && !input.ActingFocused(), kName,
        "a click beside them answers nothing, and the ring stays");
  const prvsly::nextstep::Point offset = f12::AttentionOffset(kWide);
  const prvsly::nextstep::Point safe = f12::testing::Middle(buttons.safe);
  Check(input.Click(kWide, {.column = safe.column + offset.column, .row = safe.row + offset.row}) == Reply::MachinePanel &&
            input.Click(kWide, safe) == Reply::None,
        kName, "in a wider picture a button answers where the message stands, centered, and not where the mockup put it");
}

/// A system other than the mockup's, so a sample left in place shows.
constexpr const char *kSystem = "OPENSTEP 4.2";

/**
 * @brief A first start under way.
 * @param phase How far it is.
 * @return It, for `kSystem` over Ethernet without a cable.
 */
prvsly_first_start StartAt(prvsly_first_start_phase phase) {
  return {.phase = phase, .system = kSystem, .disk = "/disks/openstep-4.2.dd", .wifi_name = ""};
}

/**
 * @brief Whether a layout has a progress bar.
 * @param message The message.
 * @return `true` where one of its parts is a bar.
 */
bool HasBar(f12::FirstStartMessage message) {
  const auto parts = f12::FirstStartLayout(message).parts;
  return std::ranges::any_of(parts, [](const f12::Part &part) { return part.kind == f12::PartKind::Bar; });
}

void TestFirstStartChoice() {
  prvsly_first_start start = StartAt(PRVSLY_FIRST_START_NETWORK);
  Check(f12::ChooseFirstStartMessage(start, 0.0) == f12::FirstStartMessage::NoNetwork, kName,
        "without a cable and without Wi-Fi settings the first start says at once that the Pi has no network");
  start.cable = 1;
  Check(f12::ChooseFirstStartMessage(start, 600.0) == f12::FirstStartMessage::Waiting, kName,
        "with a cable it waits for the network however long it takes");
  start = StartAt(PRVSLY_FIRST_START_NETWORK);
  start.wifi = 1;
  Check(f12::ChooseFirstStartMessage(start, f12::kFirstStartWifiSeconds - 1.0) == f12::FirstStartMessage::Waiting &&
            f12::ChooseFirstStartMessage(start, f12::kFirstStartWifiSeconds) == f12::FirstStartMessage::NoWifi,
        kName, "with Wi-Fi it waits a minute, then says the Pi has not joined the network");
  Check(f12::ChooseFirstStartMessage(StartAt(PRVSLY_FIRST_START_FETCHING), 0.0) == f12::FirstStartMessage::Fetching &&
            f12::ChooseFirstStartMessage(StartAt(PRVSLY_FIRST_START_UNPACKING), 0.0) == f12::FirstStartMessage::Unpacking &&
            f12::ChooseFirstStartMessage(StartAt(PRVSLY_FIRST_START_FAILED), 0.0) == f12::FirstStartMessage::Failed,
        kName, "the fetch, the unpacking and a failure each have their message");
}

void TestFirstStartWords() {
  prvsly::TextLine line;
  const f12::Message waiting = f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_NETWORK), f12::FirstStartMessage::Waiting, line);
  Check(waiting.panel.name == "First Start" && waiting.panel.text == "Previously fetches OPENSTEP 4.2 and starts it." &&
            waiting.panel.warning == "Waiting for the network.",
        kName, "Waiting names the system the card names in place of the mockup's");
  prvsly_first_start start = StartAt(PRVSLY_FIRST_START_FETCHING);
  start.done = 14'000'000;
  start.of = 61'000'000;
  const f12::Message fetching = f12::FirstStartMessageOf(start, f12::FirstStartMessage::Fetching, line);
  Check(fetching.panel.text == "Fetching OPENSTEP 4.2: 22 %, 14 of 61 MB." && fetching.share.has_value() &&
            *fetching.share > 0.229 && *fetching.share < 0.230,
        kName, "Fetching says how far in whole percent and megabytes, and fills its bar as far");
  start = StartAt(PRVSLY_FIRST_START_UNPACKING);
  start.done = 825'400'000;
  start.of = 2'013'000'000;
  const f12::Message unpacking = f12::FirstStartMessageOf(start, f12::FirstStartMessage::Unpacking, line);
  Check(unpacking.panel.text == "Unpacking the disk of OPENSTEP 4.2: 41 %, 825 of 2013 MB." && unpacking.share.has_value(), kName,
        "Unpacking says how far too");
  Check(HasBar(f12::FirstStartMessage::Fetching) && HasBar(f12::FirstStartMessage::Unpacking) &&
            !HasBar(f12::FirstStartMessage::Waiting) && !HasBar(f12::FirstStartMessage::Failed) && !waiting.share,
        kName, "only the fetch and the unpacking have a bar");
  start = StartAt(PRVSLY_FIRST_START_NETWORK);
  start.wifi = 1;
  start.wifi_name = "Home";
  Check(f12::FirstStartMessageOf(start, f12::FirstStartMessage::NoWifi, line).panel.text ==
            "The Pi has not joined the Wi-Fi network \"Home\" within a minute.",
        kName, "No Network names the Wi-Fi network the card names");
  Check(f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_NETWORK), f12::FirstStartMessage::NoNetwork, line)
                .panel.text.starts_with("Previously fetches OPENSTEP 4.2 on its first start, and the Pi has no network"),
        kName, "No Network without a cable names the system");
  start = StartAt(PRVSLY_FIRST_START_FAILED);
  constexpr std::string_view kNoRoom = "setup.no-room";
  start.reason = kNoRoom.data();
  start.reason_bytes = static_cast<unsigned>(kNoRoom.size());
  Check(f12::FirstStartMessageOf(start, f12::FirstStartMessage::Failed, line).panel.text ==
            "OPENSTEP 4.2 could not be fetched: the card has too little room for its disk.",
        kName, "First Start Failed says why in words");
  Check(f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_FAILED), f12::FirstStartMessage::Failed, line).panel.text ==
            "OPENSTEP 4.2 could not be fetched: the log says why.",
        kName, "and points to the log for a reason it has no words for");
}

void TestFirstStartButtons() {
  prvsly::TextLine line;
  const f12::Message waiting = f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_NETWORK), f12::FirstStartMessage::Waiting, line);
  const f12::Message no_network = f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_NETWORK), f12::FirstStartMessage::NoNetwork, line);
  const f12::Message failed = f12::FirstStartMessageOf(StartAt(PRVSLY_FIRST_START_FAILED), f12::FirstStartMessage::Failed, line);
  Check(waiting.panel.safe == "Power Off Previously" && waiting.panel.confirm == "Previously Menu..." && waiting.panel.returns &&
            waiting.safe == Reply::PowerOff && waiting.acting == Reply::Menu && waiting.again_after_menu,
        kName, "Return opens the menu, after which the first start shows again");
  Check(no_network.acting == Reply::NetworkPanel && no_network.safe == Reply::PowerOff, kName,
        "without a network Previously Menu... opens the Network panel");
  Check(failed.panel.confirm == "Try Again" && failed.acting == Reply::TryAgain && failed.safe == Reply::PowerOff, kName,
        "after a failure Return tries again");
}

}  // namespace

int main() {
  TestWords();
  TestNoStartDisk();
  TestKeys();
  TestClicks();
  TestFirstStartChoice();
  TestFirstStartWords();
  TestFirstStartButtons();
  return prvsly::test::Finish();
}
