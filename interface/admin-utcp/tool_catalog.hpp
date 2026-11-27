/**
 * @file tool_catalog.hpp
 * @brief One catalog of native admin operations for OpenAPI and UTCP.
 *
 * The catalog holds every operation of every build. Both documents list only
 * the ones whose route the admin's frame serves (`Frame::Serves()`), so a
 * release, which has no `TestRoutes`, lists none of the test loop's.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_

#include "interface/admin-frame/frame.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief The JSON types an operation argument can have. */
enum class SchemaType : std::uint8_t {
  kString,   ///< A UTF-8 string.
  kInteger,  ///< A whole number.
  kBoolean,  ///< `true` or `false`.
};

/** @brief Where an operation's arguments go in its native HTTP request. */
enum class InputLocation : std::uint8_t {
  kNone,      ///< The operation accepts no arguments.
  kQuery,     ///< Arguments become URL query parameters.
  kJsonBody,  ///< One `body` argument becomes the JSON request body in UTCP.
};

/** @brief One bounded argument in an operation's input schema. */
struct InputSpec {
  std::string_view name{};                       ///< The argument's name.
  std::string_view description{};                ///< What the argument does.
  SchemaType type = SchemaType::kString;         ///< Its JSON type.
  bool required = false;                         ///< Whether a caller must supply it.
  std::span<const std::string_view> choices{};   ///< The allowed string values, or empty for no enum.
  std::int64_t minimum = 0;                      ///< The smallest integer value, used for integers.
  std::int64_t maximum = 0;                      ///< The largest integer value, used for integers.
  std::size_t max_length = 0;                    ///< The largest string length, or `0` for no declared limit.
  std::string_view pattern{};                    ///< The string's regular expression, or empty for none.
};

/** @brief One native admin operation and everything both discovery formats describe. */
struct ToolSpec {
  std::string_view name{};                              ///< The unique operation name.
  std::string_view description{};                       ///< What the operation does.
  http::Method method = http::Method::kGet;             ///< The native HTTP method.
  std::string_view path{};                              ///< The native HTTP path.
  RouteAccess access = RouteAccess::kSession;           ///< Who may call the existing route.
  InputLocation input_location = InputLocation::kNone;  ///< Where arguments go.
  std::span<const InputSpec> inputs{};                  ///< The bounded input properties.
  std::string_view event_kind{};                        ///< The kind of the events an operation that streams sends, such as `state`, which makes its UTCP call template `sse` and its OpenAPI answer `text/event-stream`; empty for an operation answered once over HTTP, which is the default.
};

/**
 * @brief Writes the UTCP manual: every operation of the catalog the frame serves, in the catalog's order.
 * @param body The destination.
 * @param frame The admin's frame, asked for each operation's method and path (`Frame::Serves()`).
 */
void WriteUtcp(json::Writer &body, const Frame &frame);

/**
 * @brief Writes the OpenAPI 3.1 document: every operation of the catalog the frame serves, in the catalog's order.
 * @param body The destination.
 * @param frame The admin's frame, asked for each operation's method and path (`Frame::Serves()`).
 */
void WriteOpenApi(json::Writer &body, const Frame &frame);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_
