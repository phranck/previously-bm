//
// notification_picture_test.cpp
//
// Tests the notifications drawn into the NeXT's picture
// (interface/f12/notification_picture.hpp) against the boxes WebKit laid the
// mockup out in (docs/f12-mockup/layout.json): each one's frame, its close
// button, its sign, its headline and every line of its message where the
// mockup has them, at the NeXT's own 1120 by 832, its shadow beside it, and
// nothing outside the stack; and the claimed admin's, which has no code line.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/notification_picture.hpp"

#include "interface/f12/menu_layout.hpp"
#include "interface/f12/notification_layout.hpp"
#include "interface/f12/notifications.hpp"
#include "interface/nextstep/test_screen.hpp"
#include "interface/nextstep/window.hpp"

#include "core/testing/check.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

namespace {

namespace f12 = prvsly::f12;
namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "f12 notification picture";
/// The NeXT's picture's width: `1120`.
constexpr int kNextWidth = 1120;
/// Its height: `832` rows.
constexpr int kNextHeight = 832;
/// The columns the ink of a line of text may end off where WebKit's words
/// end: `1`, a smoothed glyph's edge.
constexpr int kInkSlack = 1;
/// The mockup's three notifications, from the top, the admin's unclaimed.
constexpr std::array kMockup{PRVSLY_NOTICE_ADMIN, PRVSLY_NOTICE_MISSING_DISK, PRVSLY_NOTICE_PREVIOUS};

/// The NeXT's picture, white, the tests draw on: too large for the stack.
using Screen = prvsly::nextstep::testing::TestScreen<kNextWidth, kNextHeight>;

/**
 * @brief The NeXT's picture with the mockup's three notifications drawn into it.
 * @return It; one for the whole test, as it is large.
 */
const Screen &Drawn() {
  static Screen screen(kit::kWhite);
  static bool drawn = false;
  if (!drawn) {
    drawn = true;
    f12::NotificationStack stack;
    for (const prvsly_notice notice : kMockup) {
      const f12::NotificationWords words = f12::NotificationLayoutOf(notice).words;
      stack.Post(f12::NoticeFor({.notice = notice, .drive = 0, .subject = words.sample.data(), .code = words.code.data(), .line = ""}, 0.0));
    }
    f12::DrawNotifications(screen.canvas, stack.Standing());
  }
  return screen;
}

/**
 * @brief The NeXT's picture with the claimed admin's notification alone drawn
 *        into it, as the mockup's page shows it with `?claimed`.
 * @return It; one for the whole test, as it is large.
 */
const Screen &DrawnClaimed() {
  static Screen screen(kit::kWhite);
  static bool drawn = false;
  if (!drawn) {
    drawn = true;
    const f12::NotificationWords words = f12::ClaimedAdminLayout().words;
    const f12::Notice notice = f12::NoticeFor(
        {.notice = PRVSLY_NOTICE_ADMIN, .drive = PRVSLY_NOTICE_NO_DRIVE, .subject = words.sample.data(), .code = "", .line = ""}, 0.0);
    f12::DrawNotifications(screen.canvas, std::span{&notice, 1});
  }
  return screen;
}

/**
 * @brief Whether every line of a notification's message ends in the picture
 *        where WebKit's words of that line end.
 * @param screen The picture drawn into.
 * @param layout The mockup's notification, where it stands in the picture.
 * @return `true` if each line's ink reaches its line's rows and ends within
 *         `kInkSlack` and a pixel of WebKit's words.
 */
bool LinesEndWhereWebKitsDo(const Screen &screen, const f12::NotificationLayout &layout) {
  const Rect room = f12::Snapped(layout.message);
  bool lines = true;
  for (const f12::Box &line : layout.lines) {
    const Rect words = f12::Snapped(line);
    // Only the line's own rows: the next line's ascenders reach into them.
    const prvsly::nextstep::testing::Ink ink =
        screen.InkIn({.left = words.left - kInkSlack, .top = words.top, .width = room.width + (2 * kInkSlack), .height = words.height},
                     Color565(kit::kLight), Color565(kit::kBlack));
    lines = lines && ink.bottom >= words.top && std::abs(ink.right - (words.left + words.width - 1)) <= kInkSlack + 1;
  }
  return lines;
}

/**
 * @brief Whether a picture lies at a place where it is opaque, the face
 *        showing through where it is clear.
 * @param screen The picture drawn into.
 * @param picture The picture.
 * @param top_left Where its top left pixel should be.
 * @return Whether every opaque pixel is the picture's, and every clear one the face.
 */
bool HoldsOverFace(const Screen &screen, const kit::Picture &picture, prvsly::nextstep::Point top_left) {
  for (int down = 0; down < picture.height; ++down) {
    for (int across = 0; across < picture.width; ++across) {
      const std::uint32_t pixel = picture.pixels[(static_cast<std::size_t>(down) * static_cast<std::size_t>(picture.width)) +
                                                 static_cast<std::size_t>(across)];
      const std::uint32_t opacity = pixel >> kit::kPictureAlphaShift;
      const std::uint16_t want = opacity == 0 ? Color565(kit::kLight) : Color565(pixel);
      if ((opacity == 0 || opacity == prvsly::nextstep::kChannelMask) && screen.At(top_left.column + across, top_left.row + down) != want) {
        return false;
      }
    }
  }
  return true;
}

void TestFrames() {
  const Screen &screen = Drawn();
  bool frames = true;
  bool closes = true;
  for (const prvsly_notice notice : kMockup) {
    const f12::NotificationLayout &layout = f12::NotificationLayoutOf(notice);
    const Rect frame = f12::Snapped(layout.frame);
    const int right = frame.left + frame.width - 1;
    const int bottom = frame.top + frame.height - 1;
    frames = frames && screen.At(frame.left, frame.top) == Color565(kit::kBlack) && screen.At(right, bottom) == Color565(kit::kBlack) &&
             screen.At(frame.left + kit::kFrameLine, bottom - kit::kFrameLine) == Color565(kit::kLight) &&
             screen.At(right + 1, bottom + 1) != Color565(kit::kWhite);
    const Rect close = f12::Snapped(layout.close);
    closes = closes && screen.Holds(kit::kWbtnClose, {.column = close.left, .row = close.top});
  }
  Check(frames, kName, "each frame stands where WebKit stacked it, its face light and its shadow beside it");
  Check(closes, kName, "each close button stands where the mockup has it");
  Check(screen.At(0, 0) == Color565(kit::kWhite) &&
            screen.At(f12::Snapped(f12::NotificationStackBox()).left - 1, kit::kFrameLine * 20) == Color565(kit::kWhite),
        kName, "nothing is drawn outside the stack");
}

void TestSigns() {
  const Screen &screen = Drawn();
  const Rect info = f12::Snapped(f12::NotificationLayoutOf(PRVSLY_NOTICE_ADMIN).sign);
  const Rect stop = f12::Snapped(f12::NotificationLayoutOf(PRVSLY_NOTICE_PREVIOUS).sign);
  const Rect alert = f12::Snapped(f12::NotificationLayoutOf(PRVSLY_NOTICE_MISSING_DISK).sign);
  Check(HoldsOverFace(screen, kit::kSignInfo, {.column = info.left, .row = info.top}), kName,
        "the admin's notification wears the information sign where the mockup has it");
  Check(HoldsOverFace(screen, kit::kSignAlert, {.column = alert.left, .row = alert.top}), kName,
        "a missing disk's wears the alert sign, the pixels of the PNG file the mockup shows");
  Check(HoldsOverFace(screen, kit::kStop, {.column = stop.left, .row = stop.top}), kName,
        "Previous's wears the stop sign");
}

void TestWords() {
  const Screen &screen = Drawn();
  bool headlines = true;
  bool lines = true;
  for (const prvsly_notice notice : kMockup) {
    const f12::NotificationLayout &layout = f12::NotificationLayoutOf(notice);
    const Rect headline = f12::Snapped(layout.headline);
    const prvsly::nextstep::testing::Ink bold = screen.InkIn(headline, Color565(kit::kLight), Color565(kit::kBlack));
    headlines = headlines && bold.top > headline.top && bold.bottom < headline.top + headline.height &&
                std::abs(bold.left - headline.left) <= kInkSlack + 1;
    lines = lines && LinesEndWhereWebKitsDo(screen, layout);
  }
  Check(headlines, kName, "each headline stands in the box WebKit set it in");
  Check(lines, kName, "each line of a message ends where WebKit's words end, the unclaimed admin's code line among them");
}

void TestClaimedAdmin() {
  const Screen &screen = DrawnClaimed();
  const f12::NotificationLayout &claimed = f12::ClaimedAdminLayout();
  const Rect frame = f12::Snapped(claimed.frame);
  Check(screen.At(frame.left, frame.top) == Color565(kit::kBlack) &&
            screen.At(frame.left + frame.width - 1, frame.top + frame.height - 1) == Color565(kit::kBlack),
        kName, "a claimed admin's notification stands in the frame WebKit gives it, shorter by the code's line");
  Check(LinesEndWhereWebKitsDo(screen, claimed), kName, "and draws its two lines where WebKit's words end");
}

}  // namespace

int main() {
  TestFrames();
  TestSigns();
  TestWords();
  TestClaimedAdmin();
  return prvsly::test::Finish();
}
