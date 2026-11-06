/**
 * @file mcp_tools.hpp
 * @brief The admin's MCP tool registry, structured state and control actions.
 *
 * One table drives discovery, argument validation and dispatch, so a tool
 * cannot be advertised without being callable or the other way round.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MCP_MCP_TOOLS_HPP_
#define PRVSLY_INTERFACE_ADMIN_MCP_MCP_TOOLS_HPP_

#include "interface/admin-mcp/mcp_transport.hpp"

namespace prvsly::admin {

/**
 * @brief Returns the tool catalog as a JSON-RPC result.
 * @param answer The HTTP answer.
 * @param id The JSON-RPC request ID.
 * @param context The machine, emulator and response storage.
 */
void ListMcpTools(Answer &answer, const std::optional<json::Value> &id, McpContext &context);

/**
 * @brief Validates and invokes one tool call.
 * @param answer The HTTP answer.
 * @param id The JSON-RPC request ID.
 * @param params The call's `name` and optional `arguments`.
 * @param context The machine, emulator and response storage.
 */
void CallMcpTool(Answer &answer, const std::optional<json::Value> &id, const json::Value &params, McpContext &context);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MCP_MCP_TOOLS_HPP_
