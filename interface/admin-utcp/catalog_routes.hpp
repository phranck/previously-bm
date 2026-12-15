/**
 * @file catalog_routes.hpp
 * @brief Session-protected OpenAPI and UTCP discovery and Cockpit operations.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_

#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"

namespace prvsly::admin {

/** @brief The admin's OpenAPI and UTCP discovery routes, registered in every build, which list the operations the admin's frame serves. */
class CatalogRoutes final : public Routes {
public:
  /**
   * @brief Discovery over the admin's frame.
   * @param frame The frame that holds this set among its own, asked which operations it serves (`Frame::Serves()`) only while a request is answered, so it may be made after the set. It outlives the set.
   */
  explicit CatalogRoutes(const Frame &frame) : m_pFrame(&frame) {}

  /**
   * @brief Names the discovery documents and Cockpit operations.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for discovery and Cockpit routes, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Dispatches discovery and conditional Cockpit operations.
   * @param request The request, with a JSON body only for a Cockpit action.
   * @param answer The JSON response or refusal.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  const Frame *m_pFrame;  ///< The admin's frame, from the constructor; never null.
  JsonBodies m_Bodies;    ///< The discovery responses still going out; none held at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_
