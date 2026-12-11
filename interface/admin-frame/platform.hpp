/**
 * @file platform.hpp
 * @brief What the admin asks of the machine it runs on.
 *
 * The device answers from its network name, its build and the hardware random
 * number generator; a test answers from values it sets. The frame reads each
 * through this on every request, so a hostname its owner changes counts at once.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_PLATFORM_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_PLATFORM_HPP_

#include "core/picture/shown_picture.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief What the machine says about itself and its build. */
struct MachineFacts {
  std::string_view model{};        ///< What the machine is, as the Control Board names it (`prvsly_board_name()` on a Pi), such as `Raspberry Pi 5` or `Raspberry Pi CM4`; empty if it does not say. Empty by default.
  std::string_view commit{};       ///< The commit the build was made from, such as `3332c42` or `3332c42-dirty`; empty if unknown. Empty by default.
  std::uint32_t uptime_seconds = 0;  ///< The seconds since the machine started, which `GET /api/pi` answers; `0` by default.
  bool test_build = false;         ///< Whether the build answers the test endpoints; `false` by default.
  std::string_view boot{};         ///< The name of the start the machine is in, new at every start (`boot_name.hpp`); empty if it has none, which the status answers as `null`. Empty by default.
  /// The yields, sleeps and waits for a set event that reached the tasks' scheduler from a core other than the one
  /// its tasks run on, since the machine started. Each is a fault in the kernel, which the scheduler contains and
  /// counts, and the structured state answers the count (`WriteSystemState()`); `0` by default and on a machine
  /// without such a scheduler.
  std::uint32_t secondary_core_scheduler_calls = 0;
  /// The machine's HDMI ports a display is plugged into, a bit for each port: bit `0` for HDMI0, bit `1` for HDMI1,
  /// read anew for every state. The structured state and its events answer them as `kernel.hdmi_displays`, the list
  /// of the ports' numbers (`WriteSystemState()`), so a display plugged in or out is an event. `0`, none, by default,
  /// without a display, and on a machine without HDMI ports.
  std::uint8_t hdmi_displays = 0;
  /// Where the machine sends the NeXT's picture and in which mode's size, read anew for every state. The structured
  /// state and its events answer it as `kernel.picture` (`WriteSystemState()`), so a picture that moves to another
  /// port or another mode is an event. None sent by default, before the first frame, and on a machine whose display
  /// code publishes none.
  ShownPicture picture{};
};

/** @brief What the machine does once the answer that asked for it is out (`Answer::RequestPower()`). */
enum class PowerAction : std::uint8_t {
  kRestart,        ///< It restarts once the NeXT has switched itself off, which it is asked to do first (`POST /api/reboot`); the default.
  kRestartAtOnce,  ///< It restarts at once, and the NeXT is not asked to switch itself off (`POST /api/pi/reboot`).
  kPowerOff,       ///< It switches off once the NeXT has switched itself off, which it is asked to do first where it still runs (`POST /api/pi/poweroff`, which shuts NeXTSTEP down before it asks).
};

/** @brief The machine under the admin. */
class Platform {
public:
  Platform() = default;
  Platform(const Platform &) = delete;
  Platform &operator=(const Platform &) = delete;
  Platform(Platform &&) = delete;
  Platform &operator=(Platform &&) = delete;
  virtual ~Platform() = default;

  /**
   * @brief The machine's hostname.
   * @return The name, which may carry the domain the network gave it, such as
   *         `next5.fritz.box`; empty if the machine has none. The view stays
   *         valid until the next call.
   */
  [[nodiscard]] virtual std::string_view Hostname() const = 0;

  /**
   * @brief The name of the product the build is, which the admin's About panel shows as its title.
   * @return The name, such as `Previously BM`; it stays valid as long as the platform.
   */
  [[nodiscard]] virtual std::string_view Product() const = 0;

  /**
   * @brief The version of the build.
   * @return The version text, such as `1.4.0`; it stays valid as long as the platform.
   */
  [[nodiscard]] virtual std::string_view Version() const = 0;

  /**
   * @brief Where the emulator's configuration is.
   * @return The path; it stays valid as long as the platform.
   */
  [[nodiscard]] virtual std::string_view ConfigPath() const = 0;

  /**
   * @brief Whether the emulator's configuration can be read.
   * @return `true` if it can; `false` if not.
   */
  [[nodiscard]] virtual bool ConfigReadable() const = 0;

  /**
   * @brief Fills a buffer with random bytes, for session identifiers and salts.
   * @param out Where the bytes go; every byte is set on success.
   * @return `false` if the source of randomness failed, and then @p out holds nothing to use.
   */
  [[nodiscard]] virtual bool FillRandom(std::span<std::uint8_t> out) = 0;

  /**
   * @brief What the machine says about itself.
   * @return Its model, its build's commit, its uptime, whether the build is a test build, the name of the start it is in, the calls its scheduler took from another core, the HDMI ports a display is plugged into and where the picture goes; the views stay valid as long as the platform.
   */
  [[nodiscard]] virtual MachineFacts Facts() const = 0;

  /**
   * @brief Restarts the machine or switches it off.
   *
   * The caller has finished the answer that asked for it, so the machine may go down at once; it may also queue the request for its own loop, which writes out what it holds first.
   *
   * @param action `PowerAction::kRestart`, `PowerAction::kRestartAtOnce` or `PowerAction::kPowerOff`, each as its own documentation says.
   */
  virtual void Power(PowerAction action) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_PLATFORM_HPP_
