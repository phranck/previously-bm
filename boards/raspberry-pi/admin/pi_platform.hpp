/**
 * @file pi_platform.hpp
 * @brief The Pi as the machine under the admin: its network name, its build, the emulator's configuration file, and the hardware random number generator.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_PLATFORM_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_PLATFORM_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-frame/boot_name.hpp"
#include "interface/admin-frame/platform.hpp"

#include <circle/bcmrandom.h>
#include <circle/net/netconfig.h>

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/// The most characters of the network name: `63`, the longest label the DNS allows. A hostname is at most 30 characters, and the responder adds at most 3 to it.
inline constexpr std::size_t kNetworkNameMax = 63;

/// The bytes the network name is joined with its domain in: `317`, a name of up to `kNetworkNameMax` characters, a dot, and a domain of up to `NET_DOMAIN_NAME_MAX` characters, Circle's limit in `CNetConfig`.
inline constexpr std::size_t kQualifiedNameBytesMax = kNetworkNameMax + 1 + NET_DOMAIN_NAME_MAX;

/** @brief The Pi, as the admin sees it. */
class PiPlatform final : public admin::Platform {
public:
  /** @brief Finds the emulator's configuration path, which is in the `root` setting's folder, so the settings have to be loaded, and draws the name of this start of the Pi from the hardware random number generator (`boot_name.hpp`). */
  PiPlatform();

  /**
   * @brief The network name, under the domain DHCP gave.
   * @return What `NetworkName()` gives, without `".local"`, a dot and the domain name of the network's configuration, such as `next5.fritz.box`; the name alone while DHCP has given no domain. It is the name the router knows the Pi by. The view stays valid until the next call.
   */
  [[nodiscard]] std::string_view Hostname() const override;

  /**
   * @brief The name of the product the build is.
   * @return `PRVSLY_PRODUCT`.
   */
  [[nodiscard]] std::string_view Product() const override;

  /**
   * @brief The version of the build.
   * @return `PRVSLY_VERSION`.
   */
  [[nodiscard]] std::string_view Version() const override;

  /**
   * @brief Where the emulator's configuration is.
   * @return `PRVSLY_NEXT_CONFIG_FILE` in the `root` setting's folder, such as `/previous.cfg` with the default root, or `SD:/next/previous.cfg` with a root that names a volume, as it was when the platform was made; empty if that path does not fit `card::kPathBytes`.
   */
  [[nodiscard]] std::string_view ConfigPath() const override { return m_ConfigPath.data(); }

  /**
   * @brief Whether the emulator's configuration can be read.
   * @return `true` if the card has a file there.
   */
  [[nodiscard]] bool ConfigReadable() const override;

  /**
   * @brief Fills a buffer from the hardware random number generator.
   * @param out Where the bytes go, any size.
   * @return `true`; the generator waits until it has a number.
   */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) override;

  /**
   * @brief What the Pi says about itself.
   * @return Circle's name for the model, `PRVSLY_COMMIT`, the seconds since the Pi started, whether `PRVSLY_TEST_API` is on, the name of this start drawn when the platform was made, and the yields, sleeps and waits for a set event Circle's scheduler took from a core other than 0 (`CScheduler::GetSecondaryCoreCalls()`).
   */
  [[nodiscard]] admin::MachineFacts Facts() const override;

  /**
   * @brief Asks the emulator's loop to restart the Pi or switch it off, which writes the disk images out first.
   * @param action `PowerAction::kRestart` and `PowerAction::kPowerOff` ask through `prvsly_next_request_power()`, which asks a NeXT that runs to switch itself off first; `PowerAction::kRestartAtOnce` asks through `prvsly_next_request_restart_at_once()`, which does not ask the NeXT.
   */
  void Power(admin::PowerAction action) override;

private:
  std::array<char, card::kPathBytes> m_ConfigPath{};  ///< The emulator's configuration path and its NUL; all `0` until the constructor has run.
  mutable std::array<char, kQualifiedNameBytesMax> m_Hostname{};  ///< The name `Hostname()` last joined with the domain; all `0` until then. Only the admin's task calls `Hostname()`.
  CBcmRandomNumberGenerator m_Random;                 ///< The hardware random number generator.
  admin::BootName m_Boot;                             ///< The name of this start of the Pi; empty until the constructor has drawn it.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_PLATFORM_HPP_
