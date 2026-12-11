/**
 * @file utcp_open.hpp
 * @brief Whether the UTCP routes answer, as one switch any core reads.
 *
 * The `utcp` setting (`PRVSLY_SETTING_UTCP`) opens and closes the admin's UTCP
 * routes. The admin answers on its own core while the Control Board, on the
 * emulator's, rewrites the settings, so the admin never reads the setting
 * itself. The board stores the setting here once its settings are read and
 * before the emulator's core starts (`Kernel::StartCard()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`), and the Control Board stores it
 * again whenever it changes the setting (`ApplyChange()` in
 * `interface/f12/front/menu_front.cpp`). `UtcpAdmits()` in
 * `interface/admin-utcp/json_response.hpp` reads it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_UTCP_OPEN_HPP_
#define PRVSLY_CORE_SETTINGS_UTCP_OPEN_HPP_

namespace prvsly {

/**
 * @brief Opens or closes the UTCP routes; any core may call it.
 * @param open `true` lets the routes answer, `false` makes them refuse.
 */
void SetUtcpOpen(bool open);

/**
 * @brief Whether the UTCP routes answer; any core may ask.
 * @return What `SetUtcpOpen()` stored last, or `PRVSLY_SETTING_UTCP_DEFAULT`,
 *         `true`, before it was ever called.
 */
[[nodiscard]] bool UtcpOpen();

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_UTCP_OPEN_HPP_
