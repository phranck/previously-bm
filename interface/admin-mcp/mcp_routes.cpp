/**
 * @file mcp_routes.cpp
 * @brief The Model Context Protocol endpoint: see `mcp_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-mcp/mcp_routes.hpp"

#include "core/settings/settings.h"
#include "core/text/any_case.hpp"
#include "host/settings.h"
#include "interface/admin-mcp/mcp_tools.hpp"
#include "interface/admin-mcp/mcp_transport.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The one MCP route.
constexpr std::string_view kMcpPath = "/api/mcp";
/// The only MCP protocol version this adapter speaks.
constexpr std::string_view kProtocolVersion = "2025-11-25";
/// The HTTP header that carries the negotiated MCP version.
constexpr std::string_view kProtocolHeader = "MCP-Protocol-Version";
/// The HTTP header that lists the response types a client accepts.
constexpr std::string_view kAcceptHeader = "Accept";
/// The HTTP header that declares the request body's media type.
constexpr std::string_view kContentTypeHeader = "Content-Type";
/// The JSON media type required in `Accept` and `Content-Type`.
constexpr std::string_view kApplicationJson = "application/json";
/// The SSE media type a client must accept even though this server offers no stream.
constexpr std::string_view kEventStream = "text/event-stream";
/// The bytes of the JSON-RPC version string, with room for a future one.
constexpr std::size_t kJsonRpcVersionBytesMax = 8;
/// The bytes of an MCP protocol version string, with room for a future one.
constexpr std::size_t kProtocolVersionBytesMax = 32;
/// The bytes of an implementation version string.
constexpr std::size_t kImplementationVersionBytesMax = 64;
/// HTTP Accepted, used for a notification with no response body.
constexpr int kStatusAccepted = 202;
/// HTTP Bad Request, used for invalid MCP transport headers and notifications.
constexpr int kStatusBadRequest = 400;
/// HTTP Method Not Allowed, used because GET offers no SSE stream.
constexpr int kStatusMethodNotAllowed = 405;
/// The failure reason for MCP on a release build or with `mcp=0`.
constexpr std::string_view kReasonMcpUnavailable = "mcp.unavailable";
/// The failure reason for GET without an SSE stream.
constexpr std::string_view kReasonMcpNoStream = "mcp.no-stream";

/** @brief Removes ASCII spaces and horizontal tabs from both ends. @param text The input. @return The trimmed view. */
std::string_view Trim(std::string_view text) {
  const std::size_t first = text.find_first_not_of(" \t");
  if (first == std::string_view::npos) {
    return {};
  }
  const std::size_t last = text.find_last_not_of(" \t");
  return text.substr(first, last - first + 1);
}

/** @brief Whether an Accept value contains one complete media type. @param accept The header value. @param wanted The media type. @return Whether it is listed. */
bool Accepts(std::string_view accept, std::string_view wanted) {
  while (!accept.empty()) {
    const std::size_t comma = accept.find(',');
    const std::string_view item = Trim(accept.substr(0, comma));
    const std::size_t parameters = item.find(';');
    if (EqualAnyCase(Trim(item.substr(0, parameters)), wanted)) {
      return true;
    }
    if (comma == std::string_view::npos) {
      return false;
    }
    accept.remove_prefix(comma + 1);
  }
  return false;
}

/** @brief Whether the request carries all MCP transport headers. @param request The request. @param initialize Whether this is initialization. @return Whether they are valid. */
bool ValidTransport(const Request &request, bool initialize) {
  const std::string_view accept = request.head->Header(kAcceptHeader).value_or(std::string_view{});
  const std::string_view content_type = request.head->Header(kContentTypeHeader).value_or(std::string_view{});
  const std::size_t parameters = content_type.find(';');
  const bool json = EqualAnyCase(Trim(content_type.substr(0, parameters)), kApplicationJson);
  const bool version = initialize || request.head->Header(kProtocolHeader) == kProtocolVersion;
  return json && Accepts(accept, kApplicationJson) && Accepts(accept, kEventStream) && version;
}

/** @brief Whether a JSON-RPC ID is a whole number or a bounded string. @param id The ID value. @return Whether it is valid. */
bool ValidId(const std::optional<json::Value> &id) {
  if (!id) {
    return false;
  }
  if (id->Integer()) {
    return true;
  }
  std::array<char, kMcpIdBytesMax> text{};
  return id->Text(text).has_value();
}

/** @brief Writes an initialization result. @param body The writer inside `result`. @param version The admin version. */
void WriteInitialization(json::Writer &body, std::string_view version) {
  body.BeginObject();
  body.Key("protocolVersion");
  body.String(kProtocolVersion);
  body.Key("capabilities");
  body.BeginObject();
  body.Key("tools");
  body.BeginObject();
  body.Key("listChanged");
  body.Bool(false);
  body.EndObject();
  body.EndObject();
  body.Key("serverInfo");
  body.BeginObject();
  body.Key("name");
  body.String("previously-admin");
  body.Key("version");
  body.String(version);
  body.EndObject();
  body.Key("instructions");
  body.String("Use get_system_state before actions. Acceptance means a request is queued, not that NeXTSTEP reached the Workspace.");
  body.EndObject();
}

/** @brief Whether initialization parameters have the required MCP shape. @param params The parameters. @return Whether they are valid. */
bool ValidInitialization(const std::optional<json::Value> &params) {
  constexpr std::array<std::string_view, 3> allowed{"protocolVersion", "capabilities", "clientInfo"};
  constexpr std::array<std::string_view, 6> client_allowed{"name", "title", "version", "description", "icons", "websiteUrl"};
  if (!params || !params->OnlyMembers(allowed)) {
    return false;
  }
  std::array<char, kProtocolVersionBytesMax> protocol_text{};
  const std::optional<std::string> protocol = McpTextOf(params->Member("protocolVersion"), protocol_text);
  const std::optional<json::Value> capabilities = params->Member("capabilities");
  const std::optional<json::Value> client = params->Member("clientInfo");
  if (!protocol || !capabilities || capabilities->GetKind() != json::Kind::kObject || !client || !client->OnlyMembers(client_allowed)) {
    return false;
  }
  std::array<char, kMcpNameBytesMax> name{};
  std::array<char, kImplementationVersionBytesMax> version{};
  if (!McpTextOf(client->Member("name"), name) || !McpTextOf(client->Member("version"), version)) {
    return false;
  }
  for (const std::string_view key : {std::string_view("title"), std::string_view("description"), std::string_view("websiteUrl")}) {
    if (client->Member(key)) {
      std::array<char, json::kStringBytesMax> text{};
      if (!McpTextOf(client->Member(key), text)) {
        return false;
      }
    }
  }
  const std::optional<json::Value> icons = client->Member("icons");
  return !icons || icons->GetKind() == json::Kind::kArray;
}

/** @brief Handles one request after session authentication. @param request The request. @param answer The answer. @param context The machine, emulator and response storage. */
void HandleMcp(const Request &request, Answer &answer, McpContext &context) {
  if (!context.platform.Facts().test_build ||
      !prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_MCP, nullptr), PRVSLY_SETTING_MCP_DEFAULT)) {
    answer.Refuse(http::kStatusForbidden, kReasonMcpUnavailable);
    return;
  }
  if (request.head->method == http::Method::kGet) {
    answer.Refuse(kStatusMethodNotAllowed, kReasonMcpNoStream);
    return;
  }
  json::Document document;
  if (!document.Parse(request.body)) {
    McpError(answer, std::nullopt, kMcpParseError, "Parse error", http::kStatusOk, context);
    return;
  }
  const json::Value root = document.Root();
  constexpr std::array<std::string_view, 4> envelope{"jsonrpc", "id", "method", "params"};
  std::array<char, kJsonRpcVersionBytesMax> version_text{};
  std::array<char, kMcpNameBytesMax> method_text{};
  const std::optional<std::string> version = McpTextOf(root.Member("jsonrpc"), version_text);
  const std::optional<std::string> method = McpTextOf(root.Member("method"), method_text);
  const std::optional<json::Value> id = root.Member("id");
  if (root.GetKind() != json::Kind::kObject || !root.OnlyMembers(envelope) || version != kMcpJsonRpcVersion || !method || (id && !ValidId(id))) {
    McpError(answer, id && ValidId(id) ? id : std::nullopt, kMcpInvalidRequest, "Invalid Request", http::kStatusOk, context);
    return;
  }
  if (!id) {
    if (!ValidTransport(request, *method != "initialize") || !method->starts_with("notifications/")) {
      answer.SetStatus(kStatusBadRequest);
      return;
    }
    if (*method == "notifications/initialized") {
      const std::optional<json::Value> params = root.Member("params");
      if (params && (params->GetKind() != json::Kind::kObject || params->Size() != 0)) {
        answer.SetStatus(kStatusBadRequest);
        return;
      }
    }
    answer.SetStatus(kStatusAccepted);
    return;
  }
  if (!ValidTransport(request, *method == "initialize")) {
    McpError(answer, id, kMcpInvalidRequest, "Invalid MCP transport headers", kStatusBadRequest, context);
    return;
  }
  if (*method == "initialize") {
    if (!ValidInitialization(root.Member("params"))) {
      McpError(answer, id, kMcpInvalidParams, "Invalid initialize parameters", http::kStatusOk, context);
      return;
    }
    McpEnvelope(answer, id, http::kStatusOk, context, "result", [&context](json::Writer &body) { WriteInitialization(body, context.platform.Version()); });
    return;
  }
  if (*method == "tools/list") {
    const std::optional<json::Value> params = root.Member("params");
    constexpr std::array<std::string_view, 1> allowed{"cursor"};
    if (params && !params->OnlyMembers(allowed)) {
      McpError(answer, id, kMcpInvalidParams, "Invalid tools/list parameters", http::kStatusOk, context);
      return;
    }
    if (params && params->Member("cursor")) {
      std::array<char, kMcpNameBytesMax> cursor{};
      const std::optional<std::string> value = McpTextOf(params->Member("cursor"), cursor);
      if (!value || !value->empty()) {
        McpError(answer, id, kMcpInvalidParams, "Unknown cursor", http::kStatusOk, context);
        return;
      }
    }
    ListMcpTools(answer, id, context);
    return;
  }
  if (*method == "tools/call") {
    const std::optional<json::Value> params = root.Member("params");
    if (!params || params->GetKind() != json::Kind::kObject) {
      McpError(answer, id, kMcpInvalidParams, "Invalid tools/call parameters", http::kStatusOk, context);
      return;
    }
    CallMcpTool(answer, id, *params, context);
    return;
  }
  McpError(answer, id, kMcpMethodNotFound, "Method not found", http::kStatusOk, context);
}

}  // namespace

McpRoutes::McpRoutes(Platform &platform, EmulatorSource &emulator) : m_pPlatform(&platform), m_pEmulator(&emulator) {}

RouteAccess McpRoutes::AccessOf(http::Method method, std::string_view path) const {
  return path == kMcpPath && (method == http::Method::kPost || method == http::Method::kGet) ? RouteAccess::kSession : RouteAccess::kNone;
}

void McpRoutes::Handle(const Request &request, Answer &answer) {
  McpContext context{.platform = *m_pPlatform, .emulator = *m_pEmulator, .bodies = m_Bodies, .scratch = m_ToolText};
  HandleMcp(request, answer, context);
}

}  // namespace prvsly::admin
