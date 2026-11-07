/**
 * @file catalog_routes.hpp
 * @brief Session-protected OpenAPI and UTCP discovery from the shared tool catalog.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_

#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"

namespace prvsly::admin {

/** @brief The admin's OpenAPI and UTCP discovery routes, registered only in a test build. */
class CatalogRoutes final : public Routes {
public:
  /**
   * @brief Names the discovery documents.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for `/utcp` and `/openapi.json`, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Writes one discovery document from the shared catalog.
   * @param request The request, which must have no query or body.
   * @param answer The JSON response or refusal.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  JsonBodies m_Bodies;  ///< The discovery responses still going out; none held at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_CATALOG_ROUTES_HPP_
