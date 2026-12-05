/**
 * @file hvs_reach_test.cpp
 * @brief Tests how the HVS's reach is learned once for the board
 *        (`hvs_reach.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/hvs_reach.hpp"

#include "core/testing/check.hpp"

#include <cstdint>
#include <optional>

namespace {

using prvsly::FirmwarePlane;
using prvsly::HvsReach;
using prvsly::LearnReach;
using prvsly::ReachSeen;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "hvs reach";
/// The firmware's framebuffer at its ARM address, as next5 logs it on HDMI0.
constexpr std::uint64_t kFramebuffer = 0x3F400000;
/// The firmware's own plane on HDMI1, a framebuffer of its own, as next5
/// logs it.
constexpr std::uint64_t kOtherPlane = 0x3EC00000;

/** @brief The framebuffer's plane at its ARM address tells direct reach. */
void TestDirect() {
  const std::optional<HvsReach> reach =
      ReachSeen({.plane_address = kFramebuffer, .framebuffer_address = kFramebuffer, .pitches_agree = true});
  Check(reach && !reach->through_framebuffer, kName, "the plane at the framebuffer's address: direct");
}

/** @brief A plane at another address with the same pitch tells reach through the framebuffer. */
void TestThroughFramebuffer() {
  const std::optional<HvsReach> reach =
      ReachSeen({.plane_address = kOtherPlane, .framebuffer_address = kFramebuffer, .pitches_agree = true});
  Check(reach && reach->through_framebuffer && reach->framebuffer_address == kOtherPlane, kName,
        "a plane elsewhere with the same pitch: through the framebuffer at the plane's address");
}

/** @brief A missing address or another pitch tells nothing. */
void TestNothingSeen() {
  Check(!ReachSeen({.plane_address = 0, .framebuffer_address = kFramebuffer, .pitches_agree = true}), kName,
        "no plane: nothing");
  Check(!ReachSeen({.plane_address = kOtherPlane, .framebuffer_address = 0, .pitches_agree = true}), kName,
        "no framebuffer: nothing");
  Check(!ReachSeen({.plane_address = kOtherPlane, .framebuffer_address = kFramebuffer, .pitches_agree = false}),
        kName, "another pitch: nothing");
}

/**
 * @brief The console's picture moved to HDMI1 keeps the direct reach HDMI0
 *        told at the start, though the firmware's own plane on HDMI1 sits
 *        elsewhere with the same pitch.
 */
void TestMoveKeepsReach() {
  std::optional<HvsReach> learned;
  const HvsReach start =
      LearnReach(learned, {.plane_address = kFramebuffer, .framebuffer_address = kFramebuffer, .pitches_agree = true});
  const HvsReach moved =
      LearnReach(learned, {.plane_address = kOtherPlane, .framebuffer_address = kFramebuffer, .pitches_agree = true});
  Check(!start.through_framebuffer && !moved.through_framebuffer, kName,
        "the console moved to HDMI1: still direct, as HDMI0 told");
}

/** @brief Reach through the framebuffer keeps the first output's address on the other output. */
void TestThroughKeepsAddress() {
  std::optional<HvsReach> learned;
  static_cast<void>(
      LearnReach(learned, {.plane_address = kOtherPlane, .framebuffer_address = kFramebuffer, .pitches_agree = true}));
  const HvsReach moved =
      LearnReach(learned, {.plane_address = kFramebuffer, .framebuffer_address = kFramebuffer, .pitches_agree = true});
  Check(moved.through_framebuffer && moved.framebuffer_address == kOtherPlane, kName,
        "through the framebuffer: the address the first output told");
}

/** @brief A screen without the framebuffer neither learns nor uses the board's reach. */
void TestSecondScreen() {
  std::optional<HvsReach> learned;
  const HvsReach second =
      LearnReach(learned, {.plane_address = kOtherPlane, .framebuffer_address = 0, .pitches_agree = false});
  Check(!second.through_framebuffer && !learned, kName, "the second display: from the heap, nothing learned");
  learned = HvsReach{.through_framebuffer = true, .framebuffer_address = kOtherPlane};
  const HvsReach later =
      LearnReach(learned, {.plane_address = kOtherPlane, .framebuffer_address = 0, .pitches_agree = false});
  Check(!later.through_framebuffer, kName, "the second display: from the heap whatever the board learned");
}

/** @brief An output that tells nothing leaves the reach to the next. */
void TestLearnedLater() {
  std::optional<HvsReach> learned;
  const HvsReach cold =
      LearnReach(learned, {.plane_address = 0, .framebuffer_address = kFramebuffer, .pitches_agree = false});
  Check(!cold.through_framebuffer && !learned, kName, "a port started cold: direct, nothing learned");
  static_cast<void>(
      LearnReach(learned, {.plane_address = kOtherPlane, .framebuffer_address = kFramebuffer, .pitches_agree = true}));
  Check(learned && learned->through_framebuffer, kName, "the next output that tells decides");
}

}  // namespace

int main() {
  TestDirect();
  TestThroughFramebuffer();
  TestNothingSeen();
  TestMoveKeepsReach();
  TestThroughKeepsAddress();
  TestSecondScreen();
  TestLearnedLater();
  return prvsly::test::Finish();
}
