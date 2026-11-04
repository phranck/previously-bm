//
// notifications_test.cpp
//
// Tests the notifications over the NeXT's picture
// (interface/f12/notifications.hpp): each kind's words as the mockup has
// them with what the front end fills in, the admin's with its code on a line
// of its own while unclaimed and without it once claimed, the stack that keeps the newest
// under the others, rewrites one of the same kind and headline in place and
// lets each go after its seconds, where each stands in the NeXT's picture
// with the lines its message wraps into, and the rows the stack covers.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/notifications.hpp"

#include "interface/f12/notification_layout.hpp"
#include "interface/nextstep/window.hpp"

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "f12 notifications";
/// How near a place comes to WebKit's, in pixels: a hundredth, within the
/// three decimals the mockup was measured to.
constexpr float kPlaceTolerance = 0.01F;
/// How near a line's width comes to WebKit's, in pixels.
constexpr float kWidthTolerance = 0.5F;
/// The NeXT's picture's width the mockup was measured at: `1120`.
constexpr float kNextWidth = 1120.0F;
/// Its height: `832` rows.
constexpr int kNextHeight = 832;
/// A narrower picture's width, as a test lays the stack out in.
constexpr float kNarrowWidth = 1024.0F;
/// The admin's address the tests notify of.
constexpr std::string_view kAddress = "http://10.0.0.7/";
/// The admin's claim code the tests notify of while it is unclaimed.
constexpr std::string_view kCode = "87654321";
/// No claim code: the admin has a password.
constexpr std::string_view kClaimed = "";
/// A disk image's path on the card, and the name it shows.
constexpr std::string_view kImagePath = "/previously/disks/nextstep-3.3.img";
/// The drive the Disks panel lists first among the optical drives.
constexpr int kFirstOptical = static_cast<int>(prvsly::next::kFirstOpticalDrive);

/**
 * @brief A request for a notification, as the front end makes one.
 * @param notice Its kind.
 * @param drive The drive, for a missing disk; `PRVSLY_NOTICE_NO_DRIVE` otherwise.
 * @param subject What it fills in.
 * @return The request.
 */
prvsly_notification Request(prvsly_notice notice, int drive, std::string_view subject) {
  return {.notice = notice, .drive = drive, .subject = subject.data(), .code = ""};
}

/**
 * @brief A request for the admin's notification, as the front end makes one.
 * @param address Its address.
 * @param code Its claim code while it is unclaimed; `kClaimed` once it has a password.
 * @return The request.
 */
prvsly_notification AdminRequest(std::string_view address, std::string_view code) {
  return {.notice = PRVSLY_NOTICE_ADMIN, .drive = PRVSLY_NOTICE_NO_DRIVE, .subject = address.data(), .code = code.data()};
}

/**
 * @brief Whether two figures lie within a tolerance of each other.
 * @param got One.
 * @param want The other.
 * @param tolerance How far apart they may be.
 * @return `true` if they are that near.
 */
bool Near(float got, float want, float tolerance) { return std::fabs(got - want) <= tolerance; }

void TestWords() {
  const f12::Notice unclaimed = f12::NoticeFor(AdminRequest(kAddress, kCode), 0.0);
  Check(unclaimed.headline.View() == "Admin" &&
            unclaimed.message.View() == "http://10.0.0.7/ opens it from any browser on the network.\nAdmin code: 87654321",
        kName, "an unclaimed admin's notification names its address, and its code on a line of its own");
  const f12::Notice claimed = f12::NoticeFor(AdminRequest(kAddress, kClaimed), 0.0);
  Check(claimed.headline.View() == "Admin" && claimed.message.View() == "http://10.0.0.7/ opens it from any browser on the network.",
        kName, "a claimed admin's names its address, and no code");
  const f12::Notice disk = f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, 0, kImagePath), 0.0);
  Check(disk.headline.View() == "SCSI Disk 0" && disk.message.View() == "nextstep-3.3.img is not on the card, so the drive is empty.",
        kName, "a missing disk's names the drive and the image's name without its folder");
  const f12::Notice optical = f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, kFirstOptical, "mo.img"), 0.0);
  Check(optical.headline.View() == "Optical Drive 0", kName, "an optical drive is named as the Disks panel names it");
  const f12::Notice nowhere = f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, PRVSLY_NOTICE_NO_DRIVE,"a.img"), 0.0);
  Check(nowhere.headline.View().empty() && nowhere.message.View().starts_with("a.img "), kName,
        "a drive the list hasn't gets no headline, and still says which image");
  const f12::Notice previous = f12::NoticeFor(Request(PRVSLY_NOTICE_PREVIOUS, PRVSLY_NOTICE_NO_DRIVE,"Error saving config file."), 0.0);
  Check(previous.headline.View() == "Previously" && previous.message.View() == "Error saving config file.", kName,
        "Previous's notice is its own words under the product's name");
  const f12::NotificationWords mockup = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN).words;
  Check(f12::NoticeFor(AdminRequest(mockup.sample, mockup.code), 0.0).message.View() == mockup.message, kName,
        "the mockup's samples give the mockup's words");
  const f12::NotificationWords claimed_mockup = f12::ClaimedAdminLayout().words;
  Check(f12::NoticeFor(AdminRequest(claimed_mockup.sample, kClaimed), 0.0).message.View() == claimed_mockup.message, kName,
        "and the claimed admin's sample the claimed admin's");
}

void TestStack() {
  f12::NotificationStack stack;
  stack.Post(f12::NoticeFor(AdminRequest(kAddress, kCode), 0.0));
  stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_PREVIOUS, PRVSLY_NOTICE_NO_DRIVE,"One."), 1.0));
  Check(stack.Standing().size() == 2 && stack.Standing()[0].notice == PRVSLY_NOTICE_ADMIN, kName,
        "the newest stands under the others");
  stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_PREVIOUS, PRVSLY_NOTICE_NO_DRIVE,"Two."), 2.0));
  Check(stack.Standing().size() == 2 && stack.Standing()[1].message.View() == "Two.", kName,
        "one of the same kind and headline is rewritten in place");
  Check(!stack.Expire(f12::kNotificationSeconds - 0.5), kName, "none goes before its seconds are up");
  Check(stack.Expire(2.0 + f12::kNotificationSeconds) && stack.Standing().size() == 1 && stack.Standing()[0].notice == PRVSLY_NOTICE_ADMIN,
        kName, "each goes once its seconds are up, the one rewritten counting from then");
  Check(stack.Expire(f12::kAdminNotificationSeconds) && stack.Standing().empty(), kName, "and the admin's goes last, once its own seconds are up");
  for (std::size_t drive = 0; drive <= f12::kNotificationsMax; ++drive) {
    stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, static_cast<int>(drive), "x.img"), 0.0));
  }
  Check(stack.Standing().size() == f12::kNotificationsMax && stack.Standing()[0].headline.View() == "SCSI Disk 1", kName,
        "one more than it holds pushes out the oldest");
}

void TestAdminLonger() {
  f12::NotificationStack stack;
  stack.Post(f12::NoticeFor(AdminRequest(kAddress, kCode), 0.0));
  stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_PREVIOUS, PRVSLY_NOTICE_NO_DRIVE, "One."), 0.0));
  Check(stack.Expire(f12::kNotificationSeconds) && stack.Standing().size() == 1 && stack.Standing()[0].notice == PRVSLY_NOTICE_ADMIN,
        kName, "the admin's address stands longer than the others, which go after their 3 s");
  Check(!stack.Expire(9.5) && stack.Standing().size() == 1, kName, "the admin's still stands at 9.5 s");
  Check(stack.Expire(10.0) && stack.Standing().empty(), kName, "and goes at 10 s, once its own seconds are up");
}

void TestRestart() {
  f12::NotificationStack stack;
  stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, 1, kImagePath), 2.1));
  stack.Restart(8.1);
  Check(!stack.Expire(8.1 + f12::kNotificationSeconds - 0.5) && stack.Standing().size() == 1, kName,
        "a notification counts its seconds from a restart, so one posted under the boot screen stands once the picture returns");
  Check(stack.Expire(8.1 + f12::kNotificationSeconds) && stack.Standing().empty(), kName, "and goes once those seconds are up");
}

void TestClaimedInPlace() {
  f12::NotificationStack stack;
  stack.Post(f12::NoticeFor(AdminRequest(kAddress, kCode), 0.0));
  stack.Post(f12::NoticeFor(AdminRequest(kAddress, kClaimed), 1.0));
  Check(stack.Standing().size() == 1 && stack.Standing()[0].message.View().find(kCode) == std::string_view::npos, kName,
        "the admin's notification once claimed rewrites the unclaimed one in place");
}

/**
 * @brief A request for one of the mockup's notifications, its samples filled in.
 * @param notice Its kind.
 * @return The request, for the drive of row `0` where it is a missing disk's.
 */
prvsly_notification MockupRequest(prvsly_notice notice) {
  const f12::NotificationWords words = f12::NotificationLayoutOf(notice).words;
  return {.notice = notice, .drive = 0, .subject = words.sample.data(), .code = words.code.data()};
}

void TestPlaces() {
  f12::NotificationStack stack;
  for (const prvsly_notice notice : {PRVSLY_NOTICE_ADMIN, PRVSLY_NOTICE_MISSING_DISK, PRVSLY_NOTICE_PREVIOUS}) {
    stack.Post(f12::NoticeFor(MockupRequest(notice), 0.0));
  }
  std::array<f12::NotificationPlace, f12::kNotificationsMax> places{};
  const std::size_t count = f12::PlacesOf(stack.Standing(), kNextWidth, places);
  bool measured = count == 3;
  for (std::size_t at = 0; at < count && at < 3; ++at) {
    const f12::NotificationLayout &layout = f12::NotificationLayoutOf(stack.Standing()[at].notice);
    const f12::Box &frame = places.at(at).frame;
    measured = measured && Near(frame.left, layout.frame.left, kPlaceTolerance) && Near(frame.top, layout.frame.top, kPlaceTolerance) &&
               Near(frame.width, layout.frame.width, kPlaceTolerance) && Near(frame.height, layout.frame.height, kPlaceTolerance) &&
               places.at(at).lines == layout.lines.size();
  }
  Check(measured, kName, "the mockup's three stand where WebKit stacks them, their messages wrapped into as many lines");
  std::array<std::string_view, f12::kMessageLinesMax> lines{};
  const f12::NotificationLayout &admin = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN);
  const std::size_t wrapped = f12::MessageLines(stack.Standing()[0], lines);
  bool as_wide = wrapped == admin.lines.size();
  for (std::size_t at = 0; as_wide && at < wrapped; ++at) {
    as_wide = Near(f12::MessageLineWidth(lines.at(at)), admin.lines[at].width, kWidthTolerance);
  }
  for (std::size_t probe = 0; probe < wrapped; ++probe) { std::fprintf(stderr, "PROBE %zu [%.*s]\n", probe, static_cast<int>(lines[probe].size()), lines[probe].data()); }
  Check(as_wide && lines[0] == "http://10.0.0.159/ opens it from any" && lines.at(wrapped - 1) == "Admin code: 12345678", kName,
        "a message wraps where WebKit wraps it, each line as wide, and its line break starts the code's line");
  f12::PlacesOf(stack.Standing(), kNarrowWidth, places);
  Check(Near(kNarrowWidth - (places[0].frame.left + places[0].frame.width), kNextWidth - (admin.frame.left + admin.frame.width),
             kPlaceTolerance),
        kName, "in a narrower picture the stack keeps its distance from the right edge");
}

void TestClaimedPlace() {
  const f12::NotificationLayout &claimed = f12::ClaimedAdminLayout();
  const f12::Notice notice = f12::NoticeFor(AdminRequest(claimed.words.sample, kClaimed), 0.0);
  std::array<f12::NotificationPlace, 1> places{};
  f12::PlacesOf(std::span{&notice, 1}, kNextWidth, places);
  Check(places[0].lines == claimed.lines.size() && Near(places[0].frame.top, claimed.frame.top, kPlaceTolerance) &&
            Near(places[0].frame.height, claimed.frame.height, kPlaceTolerance),
        kName, "a claimed admin's notification stands as WebKit lays it out, without the code's line");
}

void TestRows() {
  f12::NotificationStack stack;
  std::array<f12::NotificationPlace, f12::kNotificationsMax> places{};
  Check(f12::RowsCovered({}, kNextHeight).count == 0, kName, "no notification covers no rows");
  for (const prvsly_notice notice : {PRVSLY_NOTICE_ADMIN, PRVSLY_NOTICE_MISSING_DISK, PRVSLY_NOTICE_PREVIOUS}) {
    stack.Post(f12::NoticeFor(MockupRequest(notice), 0.0));
  }
  const std::size_t count = f12::PlacesOf(stack.Standing(), kNextWidth, places);
  const prvsly_rows rows = f12::RowsCovered(std::span{places}.first(count), kNextHeight);
  const f12::Box last = f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS).frame;
  const int foot = static_cast<int>(std::lround(last.top + last.height)) + prvsly::nextstep::kPanelShadowOffset;
  Check(rows.first == static_cast<int>(std::lround(f12::NotificationStackBox().top)) && rows.first + rows.count == foot, kName,
        "the stack covers its rows from the first one's top to the last one's shadow");
  const prvsly_rows cut = f12::RowsCovered(std::span{places}.first(count), foot - 10);
  Check(cut.first + cut.count == foot - 10, kName, "and no row below the picture's foot");
  const prvsly_rows together = f12::RowsTogether({.first = 8, .count = 100}, {.first = 20, .count = 200});
  Check(together.first == 8 && together.count == 212, kName, "two sets of rows cover the rows from the higher top to the lower foot");
  const prvsly_rows one = f12::RowsTogether({.first = 30, .count = 0}, {.first = 8, .count = 100});
  Check(one.first == 8 && one.count == 100 && f12::RowsTogether({}, {}).count == 0, kName, "an empty set adds nothing");
}

void TestHowMany() {
  f12::NotificationStack stack;
  for (std::size_t drive = 0; drive < f12::kNotificationsMax; ++drive) {
    stack.Post(f12::NoticeFor(Request(PRVSLY_NOTICE_MISSING_DISK, static_cast<int>(drive), "nextstep-3.3.img"), 0.0));
  }
  std::array<f12::NotificationPlace, f12::kNotificationsMax> places{};
  const std::size_t count = f12::PlacesOf(stack.Standing(), kNextWidth, places);
  const f12::Box &last = places.at(count - 1).frame;
  const float gap = places[1].frame.top - (places[0].frame.top + places[0].frame.height);
  Check(places[0].lines == 2 && last.top + last.height <= static_cast<float>(kNextHeight) &&
            last.top + last.height + gap + places[0].frame.height > static_cast<float>(kNextHeight),
        kName, "as many two-line notifications as it holds stand in the NeXT's 832 rows, and one more wouldn't");
}

}  // namespace

int main() {
  TestWords();
  TestStack();
  TestRestart();
  TestAdminLonger();
  TestClaimedInPlace();
  TestPlaces();
  TestClaimedPlace();
  TestRows();
  TestHowMany();
  return prvsly::test::Finish();
}
