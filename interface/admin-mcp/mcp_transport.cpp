/**
 * @file mcp_transport.cpp
 * @brief Shared JSON-RPC transport for the admin's MCP endpoint: see `mcp_transport.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-mcp/mcp_transport.hpp"

#include <array>

namespace prvsly::admin {

std::optional<std::string> McpTextOf(const std::optional<json::Value> &value, std::span<char> room) {
  if (!value) {
    return std::nullopt;
  }
  const std::optional<std::size_t> length = value->Text(room);
  return length ? std::optional<std::string>(std::string(room.data(), *length)) : std::nullopt;
}

bool McpWriteId(json::Writer &body, const std::optional<json::Value> &id) {
  if (!id) {
    body.Null();
    return true;
  }
  if (const std::optional<std::int64_t> number = id->Integer()) {
    body.Integer(*number);
    return true;
  }
  std::array<char, kMcpIdBytesMax> text{};
  const std::optional<std::size_t> length = id->Text(text);
  if (!length) {
    return false;
  }
  body.String(std::string_view(text.data(), *length));
  return true;
}

void McpError(Answer &answer, const std::optional<json::Value> &id, std::int64_t code, std::string_view message, int status, McpContext &context) {
  McpEnvelope(answer, id, status, context, "error", [code, message](json::Writer &body) {
    body.BeginObject();
    body.Key("code");
    body.Integer(code);
    body.Key("message");
    body.String(message);
    body.EndObject();
  });
}

}  // namespace prvsly::admin
