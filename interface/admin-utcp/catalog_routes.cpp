/**
 * @file catalog_routes.cpp
 * @brief OpenAPI and UTCP discovery routes: see `catalog_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/catalog_routes.hpp"

#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-utcp/json_response.hpp"
#include "interface/admin-utcp/tool_catalog.hpp"

#include <string_view>

namespace prvsly::admin {

namespace {

/// The UTCP discovery route.
constexpr std::string_view kUtcpPath = "/utcp";
/// The OpenAPI discovery route.
constexpr std::string_view kOpenApiPath = "/openapi.json";

}  // namespace

RouteAccess CatalogRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool discovery = method == http::Method::kGet && (path == kUtcpPath || path == kOpenApiPath);
  return discovery ? RouteAccess::kSession : RouteAccess::kNone;
}

void CatalogRoutes::Handle(const Request &request, Answer &answer) {
  if (!UtcpAdmits(answer)) {
    return;
  }
  if (!NoInput(request)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const Frame &frame = *m_pFrame;
  if (request.head->path == kUtcpPath) {
    SendJson(answer, m_Bodies, [&frame](json::Writer &body) { WriteUtcp(body, frame); });
  } else {
    SendJson(answer, m_Bodies, [&frame](json::Writer &body) { WriteOpenApi(body, frame); });
  }
}

}  // namespace prvsly::admin
