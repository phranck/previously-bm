//
// notification_front_test.cpp
//
// Tests the notifications' front on the emulator's thread
// (interface/f12/notification_front.h): what it draws into the NeXT's
// picture frame by frame as notifications come and go, read back pixel by
// pixel against the boxes WebKit laid the mockup out in, which rows it has
// the front end copy again, now and after the last one went, a frame
// buffer it can't draw into, and the count of each kind posted that the
// admin's state shows (emulator/previous/machine/state.hpp).
//
// The front's calls to the platform are the board's clock, prvsly_time()
// in host/clock.h, which the Pi's and the desktop's boards define, and whether
// the boot screen stands over the picture, prvsly_front_boot_showing(). This
// test defines both instead: a clock it sets itself, so every second the front
// counts is the test's, and a boot screen it switches on and off.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/front_calls.h"

#include "emulator/previous/machine/state.hpp"
#include "host/clock.h"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/notification_layout.hpp"
#include "interface/f12/notifications.hpp"
#include "interface/nextstep/test_screen.hpp"
#include "interface/nextstep/window.hpp"

#include "core/testing/check.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {

namespace f12 = prvsly::f12;
namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "f12 notification front";
/// The NeXT's picture's width: `1120`.
constexpr int kNextWidth = 1120;
/// Its height: `832` rows.
constexpr int kNextHeight = 832;
/// A picture's height the rows are cut to, shorter than the stack.
constexpr int kShortHeight = 50;
/// One second of the test's clock.
constexpr double kSecond = 1.0;
/// When the test posts Previous's notice, after the admin's: `8.0` seconds, so
/// it outlasts the admin's `10.0` seconds that stand first.
constexpr double kPreviousAfter = 8.0;

/// The time the board's clock gives, in seconds; the test sets it.
double s_Now = 0.0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the stand-in clock, see the file's comment
/// Whether the boot screen stands over the picture; the test sets it.
bool s_BootShowing = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the stand-in boot screen, see the file's comment

/// The NeXT's picture the front draws into: too large for the stack.
using Screen = prvsly::nextstep::testing::TestScreen<kNextWidth, kNextHeight>;

/**
 * @brief The NeXT's picture, white again before each frame, as the screen's
 *        copy would put the NeXT's own pixels back.
 * @return It; one for the whole test, as it is large.
 */
Screen &Fresh() {
  static Screen screen(kit::kWhite);
  std::ranges::fill(screen.pixels, Color565(kit::kWhite));
  return screen;
}

/**
 * @brief Draws one frame as the front end does.
 * @param screen The picture.
 * @return What `prvsly_front_draw_notification()` answers.
 */
int Frame(Screen &screen) { return prvsly_front_draw_notification(screen.pixels.data(), kNextWidth, kNextWidth, kNextHeight); }

/**
 * @brief Asks for one of the mockup's notifications, its sample filled in.
 * @param notice Its kind.
 */
void Notify(prvsly_notice notice) {
  const f12::NotificationWords words = f12::NotificationLayoutOf(notice).words;
  const prvsly_notification notification{.notice = notice, .drive = 0, .subject = words.sample.data(), .code = words.code.data()};
  prvsly_front_notify(&notification);
}

/**
 * @brief The row a box's foot and its shadow reach, as the stack covers it.
 * @param box A notification's frame.
 * @return The row past the shadow's last.
 */
int FootOf(const f12::Box &box) { return f12::Snapped(box).top + f12::Snapped(box).height + prvsly::nextstep::kPanelShadowOffset; }

/**
 * @brief Whether a picture lies at a place where it is opaque, the face
 *        showing where it is clear.
 * @param screen The picture drawn into.
 * @param picture The picture.
 * @param box Where its top left pixel should be.
 * @return Whether every opaque pixel is the picture's, and every clear one the face.
 */
bool HoldsOverFace(const Screen &screen, const kit::Picture &picture, const Rect &box) {
  for (int down = 0; down < picture.height; ++down) {
    for (int across = 0; across < picture.width; ++across) {
      const std::uint32_t pixel = picture.pixels[(static_cast<std::size_t>(down) * static_cast<std::size_t>(picture.width)) +
                                                 static_cast<std::size_t>(across)];
      const std::uint32_t opacity = pixel >> kit::kPictureAlphaShift;
      const std::uint16_t want = opacity == 0 ? Color565(kit::kLight) : Color565(pixel);
      if ((opacity == 0 || opacity == prvsly::nextstep::kChannelMask) && screen.At(box.left + across, box.top + down) != want) {
        return false;
      }
    }
  }
  return true;
}

void TestNothing() {
  Screen &screen = Fresh();
  prvsly_front_notify(nullptr);
  const prvsly_rows rows = prvsly_front_notification_rows(kNextHeight);
  Check(Frame(screen) == 0 && rows.count == 0 && screen.At(kNextWidth - 1, 0) == Color565(kit::kWhite), kName,
        "with nothing notified, nothing is drawn and no row is copied again");
}

void TestComing() {
  s_Now = 0.0;
  Notify(PRVSLY_NOTICE_ADMIN);
  Screen &first = Fresh();
  const f12::NotificationLayout &admin = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN);
  const Rect frame = f12::Snapped(admin.frame);
  Check(Frame(first) == 1 && first.At(frame.left, frame.top) == Color565(kit::kBlack) &&
            HoldsOverFace(first, kit::kSignInfo, f12::Snapped(admin.sign)) &&
            first.Holds(kit::kWbtnClose, {.column = f12::Snapped(admin.close).left, .row = f12::Snapped(admin.close).top}),
        kName, "a notification is drawn into the NeXT's picture where the mockup has it, its sign and close button with it");
  const prvsly_rows one = prvsly_front_notification_rows(kNextHeight);
  Check(one.first == frame.top && one.first + one.count == FootOf(admin.frame), kName, "and its rows are copied again");

  s_Now = kPreviousAfter;
  Notify(PRVSLY_NOTICE_PREVIOUS);
  Screen &second = Fresh();
  const f12::NotificationLayout &previous = f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS);
  // Previous's stands second here, where the mockup's missing disk stands.
  const f12::Box under = f12::NotificationLayoutOf(PRVSLY_NOTICE_MISSING_DISK).frame;
  const f12::Box previous_under{.left = under.left, .top = under.top, .width = previous.frame.width, .height = previous.frame.height};
  const Rect sign_under = f12::Snapped({.left = previous.sign.left, .top = previous.sign.top - previous.frame.top + under.top,
                                        .width = previous.sign.width, .height = previous.sign.height});
  Check(Frame(second) == 1 && HoldsOverFace(second, kit::kSignInfo, f12::Snapped(admin.sign)) &&
            HoldsOverFace(second, kit::kStop, sign_under),
        kName, "a later one stands under it");
  const prvsly_rows two = prvsly_front_notification_rows(kNextHeight);
  Check(two.first == frame.top && two.first + two.count == FootOf(previous_under), kName, "and the rows reach its shadow");
}

void TestGoing() {
  s_Now = f12::kAdminNotificationSeconds;
  Screen &screen = Fresh();
  const f12::NotificationLayout &admin = f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN);
  const f12::Box under = f12::NotificationLayoutOf(PRVSLY_NOTICE_MISSING_DISK).frame;
  const f12::NotificationLayout &previous = f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS);
  const f12::Box was{.left = under.left, .top = under.top, .width = previous.frame.width, .height = previous.frame.height};
  const Rect sign_top = f12::Snapped({.left = previous.sign.left, .top = previous.sign.top - previous.frame.top + admin.frame.top,
                                      .width = previous.sign.width, .height = previous.sign.height});
  Check(Frame(screen) == 1 && HoldsOverFace(screen, kit::kStop, sign_top), kName,
        "once its seconds are up the first goes, and the one under it moves to the top");
  const prvsly_rows rows = prvsly_front_notification_rows(kNextHeight);
  Check(rows.first + rows.count == FootOf(was), kName, "the rows the moved one stood on are copied again too");

  s_Now = kPreviousAfter + f12::kNotificationSeconds;
  Screen &empty = Fresh();
  const f12::Box top{.left = admin.frame.left, .top = admin.frame.top, .width = previous.frame.width, .height = previous.frame.height};
  Check(Frame(empty) == 1 && empty.At(f12::Snapped(top).left, f12::Snapped(top).top) == Color565(kit::kWhite) &&
            prvsly_front_notification_rows(kNextHeight).first + prvsly_front_notification_rows(kNextHeight).count == FootOf(top),
        kName, "when the last goes, nothing is drawn and its rows are copied again once");
  Check(Frame(Fresh()) == 0 && prvsly_front_notification_rows(kNextHeight).count == 0, kName, "and then the front rests");
}

void TestCut() {
  s_Now = 0.0;
  Notify(PRVSLY_NOTICE_ADMIN);
  Screen &screen = Fresh();
  Check(prvsly_front_draw_notification(nullptr, kNextWidth, kNextWidth, kNextHeight) == 0 &&
            prvsly_front_draw_notification(screen.pixels.data(), kNextWidth - 1, kNextWidth, kNextHeight) == 0 &&
            prvsly_front_draw_notification(screen.pixels.data(), kNextWidth, 0, kNextHeight) == 0,
        kName, "a frame buffer it can't draw into is left alone");
  Check(Frame(screen) == 1, kName, "and the next it can draws");
  const prvsly_rows cut = prvsly_front_notification_rows(kShortHeight);
  Check(cut.first + cut.count == kShortHeight && prvsly_front_notification_rows(-1).count == 0, kName,
        "no row past the picture's foot is copied again");
  s_Now = f12::kAdminNotificationSeconds;
  static_cast<void>(Frame(Fresh()));
}

void TestUnderBootScreen() {
  s_BootShowing = true;
  s_Now = 0.0;
  Notify(PRVSLY_NOTICE_PREVIOUS);
  for (double now = 0.0; now <= 10.0; now += kSecond) {
    s_Now = now;
    static_cast<void>(Frame(Fresh()));
  }
  s_BootShowing = false;
  s_Now = 11.0;
  Check(Frame(Fresh()) == 1, kName, "a notification posted under the boot screen is not gone when the boot screen goes, its seconds counted from its last frame under it");
  s_Now = 10.0 + f12::kNotificationSeconds - 0.5;
  Check(Frame(Fresh()) == 1, kName, "it stands for its seconds once the picture is back");
  s_Now = 10.0 + f12::kNotificationSeconds;
  Check(Frame(Fresh()) == 1 && Frame(Fresh()) == 0, kName, "and goes when they are up, its rows copied again once");
}

/** @brief Each notification asked for is counted with its kind for the admin's state, and a call without one is not. */
void TestCounted() {
  const prvsly::machine::NotificationCounts before = prvsly::machine::NotificationsPosted();
  Notify(PRVSLY_NOTICE_ADMIN);
  prvsly_front_notify(nullptr);
  const prvsly::machine::NotificationCounts after = prvsly::machine::NotificationsPosted();
  Check(after.admin == before.admin + 1 && after.missing_disk == before.missing_disk && after.previous == before.previous,
        kName, "a notification asked for is counted with its kind, and a call without one is not");
}

}  // namespace

/**
 * @brief The board's clock, as the test sets it (`host/clock.h`).
 * @return The test's time, in seconds.
 */
extern "C" double prvsly_time() { return s_Now; }

/**
 * @brief Whether the boot screen stands, as the test sets it
 *        (`emulator/previous/machine/front_calls.h`).
 * @return `1` while it stands, else `0`.
 */
extern "C" int prvsly_front_boot_showing(void) { return s_BootShowing ? 1 : 0; }

int main() {
  TestNothing();
  TestComing();
  TestGoing();
  TestCut();
  TestUnderBootScreen();
  TestCounted();
  return prvsly::test::Finish();
}
