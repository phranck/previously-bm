/**
 * @file mcp_transport.hpp
 * @brief Shared JSON-RPC transport for the admin's MCP endpoint.
 *
 * Holds the dependencies one request needs, reads bounded strings, writes
 * JSON-RPC envelopes and reports protocol errors. Tool definitions and
 * execution live in `mcp_tools.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MCP_MCP_TRANSPORT_HPP_
#define PRVSLY_INTERFACE_ADMIN_MCP_MCP_TRANSPORT_HPP_

#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The JSON-RPC version every MCP request and response uses.
inline constexpr std::string_view kMcpJsonRpcVersion = "2.0";
/// The largest method or tool name the adapter reads.
inline constexpr std::size_t kMcpNameBytesMax = 128;
/// The largest JSON-RPC string ID the adapter returns.
inline constexpr std::size_t kMcpIdBytesMax = 128;

/// JSON-RPC parse error.
inline constexpr std::int64_t kMcpParseError = -32700;
/// JSON-RPC invalid request.
inline constexpr std::int64_t kMcpInvalidRequest = -32600;
/// JSON-RPC method not found.
inline constexpr std::int64_t kMcpMethodNotFound = -32601;
/// JSON-RPC invalid parameters.
inline constexpr std::int64_t kMcpInvalidParams = -32602;

/** @brief The dependencies and response storage of one MCP request. */
struct McpContext {
  Platform &platform;          ///< The kernel facts and version.
  EmulatorSource &emulator;    ///< The running NeXT.
  JsonBodies &bodies;          ///< The JSON-RPC responses still going out.
  std::span<char> scratch;     ///< Space for a serialized tool payload.
};

/**
 * @brief Reads a bounded JSON string.
 * @param value The value, or none when absent.
 * @param room The character buffer.
 * @return The string, or none for another type or excess length.
 */
[[nodiscard]] std::optional<std::string> McpTextOf(const std::optional<json::Value> &value, std::span<char> room);

/**
 * @brief Writes a validated JSON-RPC ID.
 * @param body The response writer.
 * @param id The ID, or none for `null`.
 * @return Whether it was written.
 */
bool McpWriteId(json::Writer &body, const std::optional<json::Value> &id);

/**
 * @brief Writes one JSON-RPC envelope with a result or error member.
 * @param answer The HTTP answer.
 * @param id The request ID, or none for `null`.
 * @param status The HTTP status.
 * @param context The response bodies.
 * @param member `result` or `error`.
 * @param write_member Writes the member's value.
 * @tparam WriteMember The callback type.
 */
template <typename WriteMember>
void McpEnvelope(Answer &answer, const std::optional<json::Value> &id, int status, McpContext &context, std::string_view member, WriteMember write_member) {
  JsonBody *kept = context.bodies.Take();
  if (kept == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  json::Writer &body = kept->Begin();
  body.BeginObject();
  body.Key("jsonrpc");
  body.String(kMcpJsonRpcVersion);
  body.Key("id");
  const bool id_written = McpWriteId(body, id);
  body.Key(member);
  write_member(body);
  body.EndObject();
  if (!id_written || !kept->Finish()) {
    kept->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetStatus(status);
  answer.SetSource(*kept, kJsonContentType);
}

/**
 * @brief Writes a JSON-RPC error.
 * @param answer The answer.
 * @param id The request ID, or none for `null`.
 * @param code The error code.
 * @param message The error text.
 * @param status The HTTP status.
 * @param context The response bodies.
 */
void McpError(Answer &answer, const std::optional<json::Value> &id, std::int64_t code, std::string_view message, int status, McpContext &context);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MCP_MCP_TRANSPORT_HPP_
