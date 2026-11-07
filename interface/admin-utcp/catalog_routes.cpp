/**
 * @file catalog_routes.cpp
 * @brief OpenAPI and UTCP discovery routes: see `catalog_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-utcp/catalog_routes.hpp"

#include "core/settings/settings.h"
#include "host/settings.h"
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
/// The failure reason when UTCP is switched off.
constexpr std::string_view kReasonUtcpUnavailable = "utcp.unavailable";

}  // namespace

RouteAccess CatalogRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool discovery = method == http::Method::kGet && (path == kUtcpPath || path == kOpenApiPath);
  return discovery ? RouteAccess::kSession : RouteAccess::kNone;
}

void CatalogRoutes::Handle(const Request &request, Answer &answer) {
  if (!prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_UTCP, nullptr), PRVSLY_SETTING_UTCP_DEFAULT)) {
    answer.Refuse(http::kStatusForbidden, kReasonUtcpUnavailable);
    return;
  }
  if (!NoInput(request)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (request.head->path == kUtcpPath) {
    SendJson(answer, m_Bodies, [](json::Writer &body) { WriteUtcp(body); });
  } else {
    SendJson(answer, m_Bodies, [](json::Writer &body) { WriteOpenApi(body); });
  }
}

}  // namespace prvsly::admin
