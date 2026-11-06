/**
 * @file mcp_routes.hpp
 * @brief The Model Context Protocol endpoint for structured machine state and recovery.
 *
 * Accepts one JSON-RPC object per authenticated POST to `/api/mcp`, using the
 * current platform, emulator and Next settings, never screenshot bytes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MCP_MCP_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_MCP_MCP_ROUTES_HPP_

#include "interface/admin-emulator/emulator_source.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"

#include <array>
#include <cstddef>

namespace prvsly::admin {

/** @brief The admin's MCP adapter. */
class McpRoutes final : public Routes {
public:
  /**
   * @brief Creates the adapter over the current machine and emulator.
   * @param platform The kernel facts and version.
   * @param emulator The running NeXT.
   */
  McpRoutes(Platform &platform, EmulatorSource &emulator);

  /**
   * @brief POST and GET need an admin session; GET is refused because no SSE stream is offered.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for `/api/mcp`, `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Handles one JSON-RPC request or notification.
   * @param request The request and its single JSON object body.
   * @param answer The JSON-RPC response or error.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /// The bytes of one serialized tool payload before the same payload is written as structured content: `8192`.
  static constexpr std::size_t kToolTextBytes = 8192;

  Platform *m_pPlatform = nullptr;        ///< The kernel facts and version; never null after construction.
  EmulatorSource *m_pEmulator = nullptr;  ///< The running NeXT; never null after construction.
  JsonBodies m_Bodies;          ///< The JSON-RPC responses still going out; none held at the start.
  std::array<char, kToolTextBytes> m_ToolText{};  ///< The serialized tool payload used as text content; all `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MCP_MCP_ROUTES_HPP_
