/**
 * @file mode_order_test.cpp
 * @brief Tests the order of a port's video mode and the picture on it
 *        (`mode_order.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/mode_order.hpp"

#include "core/testing/check.hpp"

namespace {

using prvsly::ModeOrder;
using prvsly::PictureMiss;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "mode order";
/// A driver that sets the video mode: `true`, as `video_driver=kms`.
constexpr bool kSetsModes = true;
/// A driver on the firmware's mode: `false`, as `video_driver=hvs`.
constexpr bool kFirmwareModes = false;

/** @brief A port taken by a driver that sets modes gets its mode before the picture. */
void TestModeBeforePicture() {
  ModeOrder order{kSetsModes};
  order.PortTaken();
  Check(order.ModeDue(), kName, "a port just taken runs the firmware's mode: its own is set before the picture");
  order.ModeSet();
  Check(!order.ModeDue(), kName, "once its mode is set, the picture is placed");
  order.PortTaken();
  Check(order.ModeDue(), kName, "another port taken: its mode is due again");
}

/** @brief A driver on the firmware's mode sets none. */
void TestFirmwareMode() {
  ModeOrder order{kFirmwareModes};
  order.PortTaken();
  Check(!order.ModeDue(), kName, "the firmware's mode stays: no mode is due");
}

/** @brief A picture the mode can't show waits for the port's own mode. */
void TestPictureWaitsForMode() {
  ModeOrder order{kSetsModes};
  order.PortTaken();
  Check(order.Miss() == PictureMiss::WaitForMode, kName,
        "a picture the firmware's mode can't show waits for the port's own mode, the driver stays");
  order.ModeSet();
  Check(order.Miss() == PictureMiss::UseFramebuffer, kName,
        "a picture the port's own mode can't show goes to the framebuffer");
}

/** @brief Without a mode to come, a picture that doesn't fit goes to the framebuffer at once. */
void TestNoModeToWaitFor() {
  ModeOrder order{kFirmwareModes};
  order.PortTaken();
  Check(order.Miss() == PictureMiss::UseFramebuffer, kName,
        "on the firmware's mode no other mode comes: the framebuffer shows the picture");
}

}  // namespace

int main() {
  TestModeBeforePicture();
  TestFirmwareMode();
  TestPictureWaitsForMode();
  TestNoModeToWaitFor();
  return prvsly::test::Finish();
}
