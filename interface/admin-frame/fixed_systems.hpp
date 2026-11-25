/**
 * @file fixed_systems.hpp
 * @brief Installed systems whose answers a test sets, for the routes that ask whether a system is on the machine and which one it boots.
 *
 * The status (`ConfigurationRoutes`) and the software catalog
 * (`SoftwareRoutes`) ask an `InstalledSystems`; on the machine the disks'
 * routes answer. Their host tests set the answers here instead.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_SYSTEMS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_SYSTEMS_HPP_

#include "interface/admin-frame/installed_systems.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief A machine whose systems a test sets. */
class FixedSystems final : public InstalledSystems {
public:
  /**
   * @brief Whether a system's disk is on the machine.
   * @return What `here` holds.
   */
  [[nodiscard]] bool AnySystemHere() override { return here; }

  /**
   * @brief The system the machine boots.
   * @return What `booted` holds.
   */
  [[nodiscard]] std::optional<std::string_view> BootedSystem() override { return booted; }

  bool here = false;                          ///< Whether a system's disk is on the machine; `false` by default.
  std::optional<std::string_view> booted{};   ///< The identifier of the system the machine boots, such as `nextstep-3.3`; none by default, a machine that boots none.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_FIXED_SYSTEMS_HPP_
