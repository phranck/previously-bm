/**
 * @file boot_name.hpp
 * @brief The name of a start of the machine: new at every start, so the admin's page can tell that the machine has restarted.
 *
 * The status answers it as `boot` (`machine_routes.hpp`), where the Python
 * admin answers the Linux kernel's `boot_id` (`boot()` in
 * `admin/previously/pi.py` in phranck/previously), and the page waits for it
 * to change after a restart of the board (`admin/interface/app/system.js`).
 * The test loop tells a restart the same way (`tests/pi/testloop.py`).
 *
 * Neither the Pi nor the desktop simulator keeps anything from one start to
 * the next that could name a start. So a platform draws the name from its
 * source of randomness once, when it is made, which on the Pi is once for
 * every start of the kernel (`AdminTask::Run()` makes the admin once) and on
 * the desktop once for every start of the program.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_BOOT_NAME_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_BOOT_NAME_HPP_

#include "core/text/hex_text.hpp"
#include "interface/admin-frame/platform.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/// The random bytes a boot's name is drawn from: `16`, as many as the Linux kernel's `boot_id` holds.
inline constexpr std::size_t kBootBytes = 16;

/// The characters of a boot's name: `32`, `kHexDigitsPerByte` lower-case hexadecimal digits for each of the `kBootBytes`.
inline constexpr std::size_t kBootNameBytes = kBootBytes * kHexDigitsPerByte;

/** @brief The name of the start a platform is in. */
class BootName {
public:
  /**
   * @brief Draws the name from a platform's source of randomness.
   *
   * Called once, by the platform that is made for the start; drawing again
   * would name the same start twice.
   *
   * @param platform The platform, whose `Platform::FillRandom()` gives the bytes.
   */
  void Draw(Platform &platform) {
    std::array<std::uint8_t, kBootBytes> bytes{};
    m_bDrawn = platform.FillRandom(bytes) && WriteHex(bytes, m_Text);
  }

  /**
   * @brief The name.
   * @return `kBootNameBytes` lower-case hexadecimal digits once `Draw()` worked; empty before it and where the source of randomness failed, which the status answers as `null`. The view stays valid as long as the name.
   */
  [[nodiscard]] std::string_view View() const { return m_bDrawn ? std::string_view(m_Text.data(), m_Text.size()) : std::string_view{}; }

private:
  std::array<char, kBootNameBytes> m_Text{};  ///< The digits; all `0` until `Draw()` worked.
  bool m_bDrawn = false;                      ///< Whether `Draw()` worked; `false` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_BOOT_NAME_HPP_
