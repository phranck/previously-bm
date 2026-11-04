/**
 * @file pi_routes.hpp
 * @brief The routes about the board underneath: `GET /api/pi` and `GET /api/notifications`.
 *
 * Both only read, say nothing the windows they feed do not already show to
 * anybody who reaches the admin, and are open as the Python service's are. The
 * frame refuses a request for a name that is not this machine's before they
 * see it, which keeps a page that points its own name at this machine from
 * reading them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_BOARD_PI_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_BOARD_PI_ROUTES_HPP_

#include "interface/admin-board/board_source.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"

#include <string_view>

namespace prvsly::admin {

/** @brief The set of routes about the board. */
class PiRoutes final : public Routes {
public:
  /**
   * @brief The routes over a machine and its board.
   * @param platform The machine, for its version, model and uptime; it outlives the set.
   * @param board The board, for the rest; it outlives the set.
   */
  PiRoutes(const Platform &platform, const BoardSource &board) : m_pPlatform(&platform), m_pBoard(&board) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kPublic` for `GET /api/pi` and `GET /api/notifications`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: what `WritePi()` or `WriteNotifications()` write.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  const Platform *m_pPlatform;  ///< The machine; never null.
  const BoardSource *m_pBoard;  ///< The board; never null.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_BOARD_PI_ROUTES_HPP_
