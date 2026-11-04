/**
 * @file mouse.hpp
 * @brief The USB mice, as one mouse for the emulator.
 *
 * Circle presents all USB mice as one device and calls its status handler
 * from the USB interrupt on core 0, which adds up how far it moved; the
 * emulator on core 1 takes the sums. The sums, the buttons and whether a
 * mouse is there are atomic. The mouse comes and goes at task level on
 * core 0.
 *
 * Source: Circle, `include/circle/input/mouse.h` (`TMouseStatusHandlerEx`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_INPUT_MOUSE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_INPUT_MOUSE_HPP_

#include "core/input/mouse_motion.hpp"

#include <circle/devicenameservice.h>
#include <circle/input/mouse.h>

#include <atomic>

namespace input {

/**
 * @brief The USB mouse.
 *
 * The kernel holds one (`Kernel::GetMouse()` in
 * `boards/raspberry-pi/kernel/pi_kernel.hpp`), which `prvsly_mouse_read()`
 * reads on core 1 (`boards/raspberry-pi/kernel/host_entry.cpp`); a test
 * build adds the web UI's mouse to it there.
 */
class Mouse {
public:
  Mouse() = default;
  Mouse(const Mouse &) = delete;
  Mouse &operator=(const Mouse &) = delete;
  Mouse(Mouse &&) = delete;
  Mouse &operator=(Mouse &&) = delete;
  ~Mouse() = default;

  /**
   * @brief Takes the mouse if it was plugged in since the last call; core 0,
   *        task level.
   *
   * The kernel calls it as it launches the emulator, and again each time
   * USB's plug and play finds a change (`Kernel::Run`). A mouse found is
   * logged as `"Mouse connected"`.
   *
   * @param names Circle's device names, where the mouse appears as
   *        `"mouse1"`.
   */
  void Attach(CDeviceNameService &names);

  /**
   * @brief The movement since the last call, and the buttons held; core 1.
   * @return The movement in the mouse's counts, which starts again from `0`,
   *         and the buttons, bit `0` left, `1` right, `2` middle; all `0`
   *         before a mouse is plugged in and no buttons after it is gone.
   */
  [[nodiscard]] MouseMotion Take();

  /**
   * @brief Whether a mouse is plugged in; any core.
   * @return `true` from `Attach()` finding one until it is gone; `false`
   *         otherwise. `prvsly_mouse_read()` answers it, and without a mouse
   *         the emulator moves nothing; a test build always has the web UI's.
   */
  [[nodiscard]] bool Connected() const;

private:
  /**
   * @brief The mouse's report; the USB interrupt on core 0.
   * @param buttons The buttons held, as Circle's `MOUSE_BUTTON_*` bits; only
   *        left, right and middle, `kMouseButtons`, are kept, the two side
   *        buttons are not.
   * @param dx Its movement rightwards since its last report, `-127` to `127`
   *        (`MOUSE_DISPLACEMENT_MIN` and `MOUSE_DISPLACEMENT_MAX`), negative
   *        leftwards; added to what `Take()` has not taken.
   * @param dy Its movement downwards, likewise, negative upwards.
   * @param wheel Its wheel's movement, which the NeXT's mouse hasn't; left
   *        aside.
   * @param context The `Mouse`.
   */
  static void StatusHandler(unsigned buttons, int dx, int dy, int wheel, void *context);

  /**
   * @brief The mouse is gone; core 0. It is no longer connected, its buttons
   *        are let go, and the next `Attach()` looks for one again.
   * @param device The mouse, left aside.
   * @param context The `Mouse`.
   */
  static void RemovedHandler(CDevice *device, void *context);

  /// The mouse, or `nullptr`, the start, while there is none; core 0 at task
  /// level only.
  CMouseDevice *m_pDevice = nullptr;
  /// Whether there is one; `false` at the start.
  std::atomic<bool> m_bConnected{false};
  /// Rightwards since the last `Take()`, in the mouse's counts, any `int`;
  /// `0` at the start.
  std::atomic<int> m_nDx{0};
  /// Downwards since then, likewise; `0` at the start.
  std::atomic<int> m_nDy{0};
  /// The buttons held, within `kMouseButtons`; `0`, none, at the start and
  /// once the mouse is gone.
  std::atomic<unsigned> m_nButtons{0};
};

}  // namespace input

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_INPUT_MOUSE_HPP_
