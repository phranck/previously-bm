/**
 * @file mode_order.hpp
 * @brief The order of a port's video mode and the picture on it:
 *        `ModeOrder`.
 *
 * A port the kernel takes runs the mode the firmware chose, which may be
 * one the picture can't be shown in, such as 640x480 on a display whose
 * EDID the firmware didn't read. With a driver that sets the mode, the
 * port's own mode is set first and the picture placed after it; a picture
 * the HVS still can't show waits for that mode rather than giving the port
 * up. The Pi's kernel keeps one (`Pi4Video` in
 * `boards/raspberry-pi/picture/video_output.cpp`).
 *
 * Pure, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_MODE_ORDER_HPP_
#define PRVSLY_CORE_PICTURE_MODE_ORDER_HPP_

namespace prvsly {

/** @brief What happens to a picture the HVS can't show in the port's mode. */
enum class PictureMiss {
  /// The kernel's driver keeps the port and shows no picture until the
  /// port's own mode is set, and the picture is placed again then.
  WaitForMode,
  /// The firmware's framebuffer shows the picture from then on.
  UseFramebuffer,
};

/**
 * @brief Whether a port's mode is still to be set before its picture.
 *
 * Due from `PortTaken()` until `ModeSet()` with a driver that sets modes,
 * never with one that keeps the firmware's mode.
 */
class ModeOrder {
public:
  /**
   * @brief An order for a driver, with no port taken yet.
   * @param sets_modes `true` for a driver that sets the video mode
   *        (`video_driver=kms`); `false` for one on the firmware's mode.
   */
  constexpr explicit ModeOrder(bool sets_modes) : m_bSetsModes(sets_modes) {}

  /** @brief A port was taken, in the mode it runs: its own mode is due. */
  constexpr void PortTaken() { m_bModeDue = m_bSetsModes; }

  /** @brief The port's mode was set, or setting it was tried: none is due. */
  constexpr void ModeSet() { m_bModeDue = false; }

  /**
   * @brief Whether the port's mode is still to be set.
   * @return `true` from `PortTaken()` until `ModeSet()` with a driver that
   *         sets modes; `false` otherwise.
   */
  [[nodiscard]] constexpr bool ModeDue() const { return m_bModeDue; }

  /**
   * @brief What happens to a picture the HVS can't show.
   * @return `PictureMiss::WaitForMode` while the port's mode is due;
   *         `PictureMiss::UseFramebuffer` once it was set, or with a driver
   *         on the firmware's mode, since no other mode comes.
   */
  [[nodiscard]] constexpr PictureMiss Miss() const {
    return m_bModeDue ? PictureMiss::WaitForMode : PictureMiss::UseFramebuffer;
  }

private:
  bool m_bSetsModes = false;  ///< Whether the driver sets modes; `false` by default.
  /// Whether the port's mode is still to be set; `false` until a port is
  /// taken.
  bool m_bModeDue = false;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_MODE_ORDER_HPP_
