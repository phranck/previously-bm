/**
 * @file installed_systems.hpp
 * @brief What the machine has been set up with: the emulator, and whether a system's disk is on it.
 *
 * The status says it in `ready` (`ConfigurationRoutes::WriteStatus()` in
 * `interface/admin-machine/configuration_routes.hpp`), as the Python admin's
 * `Handler._ready()` does, and the page opens the Installer on a machine
 * that is not set up (`admin/interface/app/status.js`). The routes that know
 * the card answer whether a system's disk is there (`DiskRoutes` in
 * `interface/admin-disks/disk_routes.hpp`), so the routes of the
 * configuration ask them through this and know nothing of the card.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_INSTALLED_SYSTEMS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_INSTALLED_SYSTEMS_HPP_

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// Whether the emulator is on the machine: `true` for every admin there is, because the Pi's kernel has Previous linked in and the desktop simulator drives its stand-in. `GET /api/setup` answers it as `emulator.here` (`setup_fields.cpp`), the status as `ready.emulator`.
inline constexpr bool kEmulatorInstalled = true;

/** @brief Whether a system's disk is on the machine, and which system the machine boots. */
class InstalledSystems {
public:
  InstalledSystems() = default;
  InstalledSystems(const InstalledSystems &) = delete;
  InstalledSystems &operator=(const InstalledSystems &) = delete;
  InstalledSystems(InstalledSystems &&) = delete;
  InstalledSystems &operator=(InstalledSystems &&) = delete;
  virtual ~InstalledSystems() = default;

  /**
   * @brief Whether any system the admin knows has its disk on the machine.
   * @return `true` once one has; `false` if none has, which is a machine nothing has been installed on.
   */
  [[nodiscard]] virtual bool AnySystemHere() = 0;

  /**
   * @brief The system whose disk the machine boots, which decides the software the File Viewer offers (`interface/admin-software/software_routes.hpp`) and what `GET /api/software` answers as `booted`.
   * @return The identifier of the known system whose disk is the one the machine boots, a view of the table of systems that stays valid; none if the machine boots no disk, or one that is no known system's.
   */
  [[nodiscard]] virtual std::optional<std::string_view> BootedSystem() = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_INSTALLED_SYSTEMS_HPP_
