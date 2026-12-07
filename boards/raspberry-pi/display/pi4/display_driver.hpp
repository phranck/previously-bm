/**
 * @file display_driver.hpp
 * @brief The Pi 4 direct display driver's picture.
 *
 * Two buffers in the ARM's memory below 1 GB, shown in turn on the
 * BCM2711's HVS (`display_core.hpp`). A plane whose line buffer would take
 * more than 28 Ki words (`kLbmWordsMax` in `display_driver.cpp`) isn't
 * shown, and the picture falls back to the framebuffer.
 *
 * Source: Circle, `include/circle/bcm2835.h`: `BUS_ADDRESS()`, the address
 * the VideoCore sees memory at.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_DISPLAY_DRIVER_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_DISPLAY_DRIVER_HPP_

#include "boards/raspberry-pi/display/pi4/list_entry.hpp"
#include "boards/raspberry-pi/display/pi4/hvs_output.hpp"
#include "boards/raspberry-pi/display/pi4/mode_setting.hpp"
#include "boards/raspberry-pi/display/display_core.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/** @brief The Pi 4's picture on its HDMI port. */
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
   * Each picture has its own buffers on the heap, which the HVS reads at
   * their bus addresses, and its own list region and line buffer (`Hvs`).
   *
   * @return `true`.
   */
  [[nodiscard]] static bool CanShowSecond() { return true; }

private:
  std::optional<Buffers> Allocate(std::size_t words) override;
  [[nodiscard]] bool Fits(const Plane &plane) const override;
  [[nodiscard]] Address HvsAddress(std::span<const std::uint32_t> buffer) const override;
};

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_DISPLAY_DRIVER_HPP_
