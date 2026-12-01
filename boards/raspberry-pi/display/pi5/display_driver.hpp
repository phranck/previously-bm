/**
 * @file display_driver.hpp
 * @brief The Pi 5 direct display driver's picture.
 *
 * Two buffers shown in turn on the BCM2712's HVS (`display_core.hpp`), each
 * starting 4 KB from the last (`kBufferAlignBytes` in `display_driver.cpp`).
 *
 * The buffers are in the ARM's memory when the HVS reads the firmware's
 * framebuffer at its ARM address; otherwise they are carved out of the
 * firmware's framebuffer (no longer shown), at the same offsets from the
 * address the firmware's plane gives the HVS. The log says which, with
 * the HVS's stepping and both addresses and pitches.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DISPLAY_DRIVER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DISPLAY_DRIVER_HPP_

#include "boards/raspberry-pi/display/pi5/list_entry.hpp"
#include "boards/raspberry-pi/display/pi5/hvs_output.hpp"
#include "boards/raspberry-pi/display/pi5/mode_setting.hpp"
#include "boards/raspberry-pi/display/display_core.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/** @brief The Pi 5's picture on its HDMI port. */
class Display final : public DisplayCore<Hvs, Plane, ModeSetter> {
public:
  Display() = default;
  Display(const Display &) = delete;
  Display &operator=(const Display &) = delete;
  Display(Display &&) = delete;
  Display &operator=(Display &&) = delete;
  ~Display() = default;

  /**
   * @brief Whether a second display may show a picture beside this one's,
   *        on the other HDMI output.
   *
   * Only with the pictures in memory: in the framebuffer, both would carve
   * their buffers out of the same one.
   *
   * @return `true` once `Attach()` found the pictures go in memory; `false`
   *         with them in the framebuffer, and before `Attach()`.
   */
  [[nodiscard]] bool CanShowSecond() const { return m_bAttachedOnce && !m_bPool; }

private:
  void Attached() override;
  std::optional<Buffers> Allocate(std::size_t words) override;
  [[nodiscard]] bool Fits(const Plane &plane) const override;
  [[nodiscard]] Address HvsAddress(std::span<const std::uint32_t> buffer) const override;

  /// Whether the buffers are in the framebuffer: `true` when the firmware's
  /// plane is the framebuffer at another address than the ARM's; `false` at
  /// the start and otherwise, and they come from the heap.
  bool m_bPool = false;
  /// The framebuffer's start, as the HVS reads it; `0` at the start.
  std::uint64_t m_nPoolAddress = 0;
  /// Whether `Attached()` ran, so `m_bPool` says where the pictures go;
  /// `false` at the start.
  bool m_bAttachedOnce = false;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_DISPLAY_DRIVER_HPP_
