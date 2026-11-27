//
// menu_message_test.cpp
//
// Tests the messages why the NeXT stopped and the one before it starts from a
// disk no drive holds (interface/f12/menu_message.hpp): each one's words as
// the mockup has them measured, the reason in place of the sample after
// Previous stopped, which shows again after the menu, the drives each No
// Start Disk names, what each button answers, Return on the
// acting button, Tab, the arrows and Space on the ring, F12 for the menu,
// Escape for nothing, and a click on either button or beside them.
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

#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using f12::Reply;
using prvsly::test::Check;

constexpr const char *kName = "f12 menu message";
/// A reason Previous stopped for, longer than the mockup's sample.
constexpr std::string_view kWhy = "No ROM for the NeXT Computer: /roms/Rev_1.0_v41.BIN is not there";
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

}  // namespace

int main() {
  TestWords();
  TestNoStartDisk();
  TestKeys();
  TestClicks();
  return prvsly::test::Finish();
}
