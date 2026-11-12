/**
 * @file system_routes.hpp
 * @brief Native HTTP endpoints for structured machine state and Previous control.
 *
 * Exposes the current platform, emulator and Next settings directly as JSON,
 * with the counters the NeXT's speed is measured by and whether the F12 menu
 * shows (`emulator/previous/machine/state.hpp`), never screenshot bytes or a
 * second protocol envelope. Every build offers these routes while the `utcp`
 * setting is enabled.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_

#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"

namespace prvsly::admin {

/** @brief The admin's native structured-state and Previous-control routes. */
class SystemRoutes final : public Routes {
public:
  /**
   * @brief Creates the routes over the current machine and emulator.
   * @param platform The kernel facts and version.
   * @param emulator The running NeXT.
   */
  SystemRoutes(Platform &platform, EmulatorSource &emulator);

  /**
   * @brief Names the session-protected native operations.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for a native operation, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Handles one native state or control request.
   * @param request The request and, for a drive change, its JSON object body.
   * @param answer The direct JSON response or refusal.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  Platform *m_pPlatform = nullptr;        ///< The kernel facts and version; never null after construction.
  EmulatorSource *m_pEmulator = nullptr;  ///< The running NeXT; never null after construction.
  JsonBodies m_Bodies;                    ///< The JSON responses still going out; none held at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_SYSTEM_ROUTES_HPP_
