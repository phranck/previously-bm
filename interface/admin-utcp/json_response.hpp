/**
 * @file json_response.hpp
 * @brief Shared no-input validation and kept JSON responses for the UTCP route sets.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_JSON_RESPONSE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_JSON_RESPONSE_HPP_

#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"

namespace prvsly::admin {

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
