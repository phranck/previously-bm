//
// notification_layout_test.cpp
//
// Tests where the notifications over the NeXT's picture stand
// (interface/f12/notification_layout.hpp): the picture they were measured
// in, each notice's words and sign as the mockup gives them with the sample
// inside its message, the admin's in both its states, and its boxes as
// WebKit laid them out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/notification_layout.hpp"

#include "core/testing/check.hpp"

#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "f12 notification layout";
/// The NeXT's picture's width, which the mockup's page has: `1120`.
constexpr float kNextWidth = 1120.0F;
/// Its height: `832`.
constexpr float kNextHeight = 832.0F;
/// The stack's width in the kit: `300` pixels, `nx-notifications`'s.
constexpr float kStackWidth = 300.0F;
using f12::kMessageLineBreak;

void TestView() {
  const f12::Box view = f12::NotificationView();
  Check(view.width == kNextWidth && view.height == kNextHeight, kName, "the notifications were measured on the NeXT's 1120 by 832");
  const f12::Box stack = f12::NotificationStackBox();
  Check(stack.width == kStackWidth && stack.left + stack.width < view.width && stack.top > 0.0F, kName,
        "the stack stands at the picture's top right, clear of its edges");
}

void TestWords() {
  const f12::NotificationWords admin = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN).words;
  Check(admin.headline == "Admin" && admin.art == "sign-info" && admin.message.starts_with(admin.sample), kName,
        "the admin's notification says what the mockup says, its address first");
  const std::size_t line_break = admin.message.find(kMessageLineBreak);
  Check(!admin.code.empty() && line_break != std::string_view::npos && line_break < admin.message.find(admin.code) &&
            admin.message.ends_with(admin.code),
        kName, "while unclaimed its code ends it, on a line of its own");
  const f12::NotificationWords claimed = f12::ClaimedAdminLayout().words;
  Check(claimed.headline == admin.headline && claimed.art == admin.art && claimed.code.empty() &&
            admin.message.starts_with(claimed.message) && claimed.message.find(kMessageLineBreak) == std::string_view::npos,
        kName, "once claimed it says the same without the code's line");
  const f12::NotificationWords disk = f12::NotificationLayoutOf(PRVSLY_NOTICE_MISSING_DISK).words;
  Check(disk.headline == "SCSI Disk 0" && disk.art == "sign-alert" && disk.message.find(disk.sample) != std::string_view::npos,
        kName, "a missing disk's names its drive and holds the image's name");
  const f12::NotificationWords previous = f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS).words;
  Check(previous.headline == "Previously" && previous.art == "stop" && previous.message == previous.sample, kName,
        "Previous's notice is its own words under the product's name and the stop sign");
}

void TestBoxes() {
  const f12::NotificationLayout &admin = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN);
  const f12::NotificationLayout &claimed = f12::ClaimedAdminLayout();
  const f12::NotificationLayout &previous = f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS);
  Check(admin.frame.width == kStackWidth && admin.frame.top == f12::NotificationStackBox().top, kName,
        "the first notification is the stack's width, at its top");
  Check(admin.lines.size() == 3 && claimed.lines.size() == 2 && previous.lines.size() == 1, kName,
        "the mockup's unclaimed admin message takes three lines, the claimed one two, Previous's one");
  Check(claimed.frame.top == admin.frame.top && claimed.frame.width == admin.frame.width && claimed.frame.height < admin.frame.height &&
            claimed.message.left == admin.message.left && claimed.message.width == admin.message.width,
        kName, "the claimed admin's stands where the unclaimed one does, shorter by the code's line");
  Check(admin.sign.left > admin.frame.left && admin.message.left > admin.sign.left + admin.sign.width &&
            admin.close.left + admin.close.width < admin.frame.left + admin.frame.width,
        kName, "the sign stands at the left, the words beside it, the close button at the right");
}

}  // namespace

int main() {
  TestView();
  TestWords();
  TestBoxes();
  return prvsly::test::Finish();
}
