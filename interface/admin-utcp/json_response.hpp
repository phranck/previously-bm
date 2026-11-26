/**
 * @file json_response.hpp
 * @brief Shared gate, no-input validation and kept JSON responses for the UTCP route sets.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_JSON_RESPONSE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_JSON_RESPONSE_HPP_

#include "core/settings/utcp_open.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

#include <string_view>

namespace prvsly::admin {

/// The reason a UTCP route gives while the `utcp` setting is off: `utcp.unavailable`.
inline constexpr std::string_view kReasonUtcpUnavailable = "utcp.unavailable";

/**
 * @brief Lets a UTCP route answer only while the `utcp` setting is on.
 *
 * Every route of the discovery and the native operations asks this first, so
 * switching the setting off in the F12 menu closes all of them at once. It
 * reads the switch the board and the menu store (`UtcpOpen()` in
 * `core/settings/utcp_open.hpp`), never the settings the menu rewrites on the
 * emulator's core.
 *
 * @param answer Where the refusal goes: `403` with `kReasonUtcpUnavailable` while the setting is off.
 * @return `true` while the setting is on (`PRVSLY_SETTING_UTCP_DEFAULT` before the board stored it); `false` after refusing.
 */
[[nodiscard]] inline bool UtcpAdmits(Answer &answer) {
  if (UtcpOpen()) {
    return true;
  }
  answer.Refuse(http::kStatusForbidden, kReasonUtcpUnavailable);
  return false;
}

/**
 * @brief Whether a request carries no query or body.
 * @param request The request.
 * @return Whether both are empty.
 */
[[nodiscard]] inline bool NoInput(const Request &request) { return request.head->query.empty() && request.body.empty(); }

/**
 * @brief Sends one direct JSON value through a kept body.
 *
 * @tparam WriteValue The callback type.
 * @param answer The answer.
 * @param bodies The available bodies.
 * @param write_value Writes the JSON value.
 */
template <typename WriteValue>
void SendJson(Answer &answer, JsonBodies &bodies, WriteValue write_value) {
  JsonBody *kept = bodies.Take();
  if (kept == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  json::Writer &body = kept->Begin();
  write_value(body);
  if (!kept->Finish()) {
    kept->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetSource(*kept, kJsonContentType);
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_JSON_RESPONSE_HPP_
