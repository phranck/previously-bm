/**
 * @file fixed_platform.hpp
 * @brief A machine for tests and the simulator: its answers are set, and its randomness can be made to fail.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_PLATFORM_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_PLATFORM_HPP_

#include "interface/admin-frame/platform.hpp"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// How a `FixedPlatform`'s source of randomness behaves.
enum class RandomMode : std::uint8_t {
  kWorking,  ///< Every draw differs from the one before; the default.
  kStuck,    ///< Every draw is the same bytes, as a source that stopped does.
  kFailing,  ///< `FillRandom()` fails.
};

/** @brief A machine whose answers a test sets. */
class FixedPlatform final : public Platform {
public:
  /// What `Facts()` gives as the boot until `SetBoot()` sets another: `32` lower-case hexadecimal digits, as a platform draws one (`kBootNameBytes` in `boot_name.hpp`).
  static constexpr std::string_view kBoot = "00112233445566778899aabbccddeeff";

  /**
   * @brief The hostname.
   * @return What `SetHostname()` set; `next5` by default.
   */
  [[nodiscard]] std::string_view Hostname() const override { return m_Hostname; }

  /**
   * @brief The name of the product.
   * @return `Test Product`.
   */
  [[nodiscard]] std::string_view Product() const override { return kProduct; }

  /**
   * @brief The version of the build.
   * @return `1.2.3-test`.
   */
  [[nodiscard]] std::string_view Version() const override { return kVersion; }

  /**
   * @brief Where the configuration is.
   * @return `/previously.cfg`.
   */
  [[nodiscard]] std::string_view ConfigPath() const override { return kConfigPath; }

  /**
   * @brief Whether the configuration can be read.
   * @return What `SetConfigReadable()` set; `true` by default.
   */
  [[nodiscard]] bool ConfigReadable() const override { return m_bConfigReadable; }

  /**
   * @brief Fills a buffer as the mode says.
   * @param out Where the bytes go.
   * @return `false` in mode `kFailing`; `true` otherwise.
   */
  [[nodiscard]] bool FillRandom(std::span<std::uint8_t> out) override {
    if (m_Mode == RandomMode::kFailing) {
      return false;
    }
    std::uint64_t state = m_Mode == RandomMode::kStuck ? kStuckState : m_nState;
    for (std::uint8_t &byte : out) {
      state = state * kMultiplier + kIncrement;
      byte = static_cast<std::uint8_t>(state >> kShift);
    }
    if (m_Mode == RandomMode::kWorking) {
      m_nState = state;
    }
    return true;
  }

  /**
   * @brief What the machine says about itself.
   * @return `kModel`, `kCommit`, `kUptimeSeconds`, a test build, the boot `SetBoot()` set, `kBoot` by default, and
   *         the HDMI ports `SetHdmiDisplays()` set, none by default, and the picture `SetPicture()` set, none sent by
   *         default.
   */
  [[nodiscard]] MachineFacts Facts() const override {
    return {.model = kModel,
            .commit = kCommit,
            .uptime_seconds = kUptimeSeconds,
            .test_build = true,
            .boot = m_Boot,
            .hdmi_displays = m_HdmiDisplays,
            .picture = m_Picture};
  }

  /**
   * @brief Sets the name of the start the machine is in, as a restart changes it.
   * @param boot The name; it outlives the platform. Empty for a machine that names none.
   */
  void SetBoot(std::string_view boot) { m_Boot = boot; }

  /**
   * @brief Sets the HDMI ports a display is plugged into, as plugging one in or out changes them.
   * @param ports A bit for each port, as `MachineFacts::hdmi_displays` has them; `0`, none, by default.
   */
  void SetHdmiDisplays(std::uint8_t ports) { m_HdmiDisplays = ports; }

  /**
   * @brief Sets where the picture goes, as a display taken or a mode set changes it.
   * @param picture Its port and mode's size, as `MachineFacts::picture` has them; none sent by default.
   */
  void SetPicture(const ShownPicture &picture) { m_Picture = picture; }

  /**
   * @brief Records the request; nothing goes down.
   * @param action What the machine was asked to do.
   */
  void Power(PowerAction action) override { m_Powered.push_back(action); }

  /**
   * @brief What the machine was asked to do, in order.
   * @return Each action given to `Power()`; none at the start.
   */
  [[nodiscard]] const std::vector<PowerAction> &Powered() const { return m_Powered; }

  /**
   * @brief Sets the hostname.
   * @param hostname The name, which may carry a domain; it outlives the platform.
   */
  void SetHostname(std::string_view hostname) { m_Hostname = hostname; }

  /**
   * @brief Sets whether the configuration can be read.
   * @param readable `true` for a configuration that reads, the default; `false` for one that does not.
   */
  void SetConfigReadable(bool readable) { m_bConfigReadable = readable; }

  /**
   * @brief Sets how the source of randomness behaves.
   * @param mode One of `RandomMode`; `kWorking` by default.
   */
  void SetRandom(RandomMode mode) { m_Mode = mode; }

private:
  static constexpr std::string_view kProduct = "Test Product";     ///< What `Product()` answers.
  static constexpr std::string_view kVersion = "1.2.3-test";       ///< What `Version()` answers.
  static constexpr std::string_view kConfigPath = "/previously.cfg";  ///< What `ConfigPath()` answers.
  static constexpr std::string_view kModel = "Test Machine";            ///< What `Facts()` gives as the model.
  static constexpr std::string_view kCommit = "abc1234";                ///< What `Facts()` gives as the commit.
  static constexpr std::uint32_t kUptimeSeconds = 42;                   ///< What `Facts()` gives as the uptime.
  static constexpr std::uint64_t kMultiplier = 6364136223846793005ULL;  ///< Knuth's multiplier of a linear congruential generator.
  static constexpr std::uint64_t kIncrement = 1442695040888963407ULL;   ///< Its increment.
  static constexpr std::uint64_t kStuckState = 12345;                   ///< Where every draw of a stuck source starts.
  static constexpr unsigned kShift = 56;                                ///< Takes the top byte of the generator's state, whose low bits repeat.

  std::string_view m_Hostname = "next5";    ///< The hostname.
  std::string_view m_Boot = kBoot;          ///< The name of the start; `kBoot` by default.
  std::uint8_t m_HdmiDisplays = 0;          ///< The HDMI ports with a display, a bit each; `0`, none, by default.
  ShownPicture m_Picture{};                 ///< Where the picture goes; none sent by default.
  bool m_bConfigReadable = true;            ///< Whether the configuration reads; `true` by default.
  RandomMode m_Mode = RandomMode::kWorking; ///< How the randomness behaves; `kWorking` by default.
  std::uint64_t m_nState = 1;               ///< The generator's state; `1` at the start.
  std::vector<PowerAction> m_Powered{};     ///< The actions asked for, in order; none at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_PLATFORM_HPP_
