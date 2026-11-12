/**
 * @file tool_catalog.hpp
 * @brief One catalog of native admin operations for OpenAPI and UTCP.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_
#define PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_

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
  bool native = false;                                  ///< Whether `SystemRoutes` dispatches the operation.
  std::string_view event_kind{};                        ///< The kind of the events an operation that streams sends, such as `state`, which makes its UTCP call template `sse` and its OpenAPI answer `text/event-stream`; empty for an operation answered once over HTTP, which is the default.
};

/**
 * @brief Returns the approved operations.
 * @return The catalog in discovery order.
 */
[[nodiscard]] std::span<const ToolSpec> Tools();

/**
 * @brief Writes the UTCP manual from `Tools()`.
 * @param body The destination.
 */
void WriteUtcp(json::Writer &body);

/**
 * @brief Writes the OpenAPI 3.1 document from `Tools()`.
 * @param body The destination.
 */
void WriteOpenApi(json::Writer &body);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UTCP_TOOL_CATALOG_HPP_
