/**
 * @file host_platform.hpp
 * @brief The desktop as the machine under the admin: its hostname, its build, and its operating system's source of randomness.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PLATFORM_HPP_
#define PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PLATFORM_HPP_

#include "interface/admin-frame/boot_name.hpp"
#include "interface/admin-frame/platform.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace prvsly::desktop {

/// The bytes the hostname is read into: `256`, which holds any hostname the host's `gethostname()` gives.
inline constexpr std::size_t kHostnameBytesMax = 256;

/// The most bytes one request to the operating system's source of randomness may ask for: `256`, the limit of `getentropy()`.
inline constexpr std::size_t kRandomBytesMax = 256;

/** @brief The machine the desktop simulator runs on, as the admin sees it. */
class HostPlatform final : public admin::Platform {
public:
  /**
   * @brief A platform that reads a configuration file at a path, and draws the name of this start of the simulator from the operating system's source of randomness (`boot_name.hpp`).
   * @param config_path Where the emulator's configuration is; `ConfigReadable()` asks whether it opens. It is not read otherwise.
   */
  explicit HostPlatform(std::string config_path) : m_ConfigPath(std::move(config_path)) { m_Boot.Draw(*this); }

  /**
   * @brief The host's name.
   * @return What `gethostname()` gives, read at every call; empty if it fails. The view stays valid until the next call.
   */
  [[nodiscard]] std::string_view Hostname() const override;

  /**
   * @brief The name of the product the build is.
   * @return `PRVSLY_PRODUCT` where the build defines it (`version.mk`), and `Previously` where it does not.
   */
  [[nodiscard]] std::string_view Product() const override;

  /**
   * @brief The version of the build.
   * @return `PRVSLY_VERSION` where the build defines it, and `dev` where it does not.
   */
  [[nodiscard]] std::string_view Version() const override;

  /**
   * @brief Where the configuration is.
   * @return The path the platform was made with.
   */
  [[nodiscard]] std::string_view ConfigPath() const override { return m_ConfigPath; }

  /**
   * @brief Whether the configuration can be read.
   * @return `true` if the file at the path opens for reading.
   */
  [[nodiscard]] bool ConfigReadable() const override;

  /**
   * @brief Fills a buffer from the operating system's source of randomness.
   * @param out Where the bytes go, at most `kRandomBytesMax`.
   * @return `false` if @p out is larger than that or the call fails.
   */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) override;

  /**
   * @brief What the simulator says about itself.
   * @return Its name as the model, `PRVSLY_COMMIT` where the build defines it and `dev` where it does not, the seconds since the platform was made, no test build, and the name of this start drawn when the platform was made.
   */
  [[nodiscard]] admin::MachineFacts Facts() const override;

  /**
   * @brief Does nothing: the simulator is a program, with no machine under it to restart or switch off.
   * @param action What the machine was asked to do, which nothing does.
   */
  void Power([[maybe_unused]] admin::PowerAction action) override {}

private:
  std::chrono::steady_clock::time_point m_Started = std::chrono::steady_clock::now();  ///< When the platform was made.
  std::string m_ConfigPath;                          ///< Where the configuration is.
  mutable std::array<char, kHostnameBytesMax> m_Hostname{};  ///< The hostname as last read; zeros at the start.
  admin::BootName m_Boot;                            ///< The name of this start of the simulator; empty until the constructor has drawn it.
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_ADMIN_HOST_PLATFORM_HPP_
