/**
 * @file hvs_reach.hpp
 * @brief How the HVS reads the pictures' memory, learned once for the board
 *        from the firmware's plane: `ReachSeen()`, `LearnReach()`.
 *
 * The Pi 5's HVS reads the ARM's memory either at the ARM's own addresses or
 * only through the firmware's framebuffer, at another address. The kernel
 * tells which from the plane the firmware shows on the output it takes: where
 * that plane is the framebuffer, its address is the framebuffer's as the HVS
 * reads it. Only the output the firmware shows its framebuffer on has such a
 * plane. On the Pi 5 the firmware shows a framebuffer of its own on the other
 * output, at another address with the same pitch, which would read as the
 * framebuffer seen through another address. So the first output that tells
 * decides for the board, and every later output keeps it.
 * `kms::Display::Attached()` in `boards/raspberry-pi/display/pi5/display_driver.cpp`
 * asks it.
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_HVS_REACH_HPP_
#define PRVSLY_CORE_PICTURE_HVS_REACH_HPP_

#include <cstdint>
#include <optional>

namespace prvsly {

/** @brief How the HVS reads the pictures' memory. */
struct HvsReach {
  /// Whether the HVS reads the pictures only through the firmware's
  /// framebuffer, so they are carved out of it; `false`, by default, where it
  /// reads the ARM's memory at the ARM's addresses.
  bool through_framebuffer = false;
  /// The framebuffer's start as the HVS reads it, where `through_framebuffer`
  /// holds; `0`, by default, otherwise.
  std::uint64_t framebuffer_address = 0;
};

/** @brief What the kernel finds on an output as it takes it. */
struct FirmwarePlane {
  /// The address the firmware's plane on the output gives the HVS; `0`, by
  /// default, where the output shows no plane.
  std::uint64_t plane_address = 0;
  /// The ARM's address of the firmware's framebuffer; `0`, by default, where
  /// the screen taking the output has none, as the cube's second display.
  std::uint64_t framebuffer_address = 0;
  /// Whether the plane's pitch is the framebuffer's; `false` by default.
  bool pitches_agree = false;
};

/**
 * @brief What one output tells about the HVS's reach.
 * @param plane What the output shows.
 * @return Direct reach where the plane is at the framebuffer's ARM address;
 *         reach through the framebuffer at the plane's address where the
 *         address differs; `std::nullopt` where either address is missing or
 *         the pitches differ, so the plane is not the framebuffer.
 */
constexpr std::optional<HvsReach> ReachSeen(const FirmwarePlane &plane) {
  if (plane.plane_address == 0 || plane.framebuffer_address == 0 || !plane.pitches_agree) {
    return std::nullopt;
  }
  if (plane.plane_address == plane.framebuffer_address) {
    return HvsReach{};
  }
  return HvsReach{.through_framebuffer = true, .framebuffer_address = plane.plane_address};
}

/**
 * @brief The reach a screen taking an output uses, learned once for the
 *        board.
 * @param learned The board's reach, `std::nullopt` until an output told it;
 *        set here from @p plane where it is still unset and @p plane tells.
 * @param plane What the output shows.
 * @return Direct reach for a screen without the framebuffer, which takes its
 *         buffers from the heap; otherwise @p learned, and direct reach while
 *         no output told.
 */
constexpr HvsReach LearnReach(std::optional<HvsReach> &learned, const FirmwarePlane &plane) {
  if (plane.framebuffer_address == 0) {
    return {};
  }
  if (!learned) {
    learned = ReachSeen(plane);
  }
  return learned.value_or(HvsReach{});
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_HVS_REACH_HPP_
