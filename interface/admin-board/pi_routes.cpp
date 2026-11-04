/**
 * @file pi_routes.cpp
 * @brief The routes about the board: see `pi_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/pi_routes.hpp"

#include "interface/admin-board/notifications.hpp"
#include "interface/admin-board/pi_readings.hpp"

#include <array>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathPi = "/api/pi";                          ///< `GET`: how the board is doing.
constexpr std::string_view kPathNotifications = "/api/notifications";    ///< `GET`: what is worth saying about it.

}  // namespace

RouteAccess PiRoutes::AccessOf(http::Method method, std::string_view path) const {
  if (method == http::Method::kGet && (path == kPathPi || path == kPathNotifications)) {
    return RouteAccess::kPublic;
  }
  return RouteAccess::kNone;
}

void PiRoutes::Handle(const Request &request, Answer &answer) {
  const PiReadings readings = ReadPi(*m_pPlatform, *m_pBoard);
  if (request.head->path == kPathPi) {
    WritePi(answer.Body(), readings);
    return;
  }
  std::array<Notification, kNotificationsMax> notifications{};
  const std::size_t count = WorthSaying(readings, notifications);
  WriteNotifications(answer.Body(), std::span<const Notification>(notifications).first(count));
}

}  // namespace prvsly::admin
