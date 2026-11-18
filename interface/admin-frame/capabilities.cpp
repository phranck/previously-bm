/**
 * @file capabilities.cpp
 * @brief What the shared interface may offer on this admin: see `capabilities.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/capabilities.hpp"

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyCapabilities = "capabilities";  ///< The member the status and the setup answer the object as.
constexpr std::string_view kKeyTerminal = "terminal";          ///< Whether the admin has a terminal.
constexpr std::string_view kKeySetup = "setup";                ///< Whether the admin takes the Installer's requests.

}  // namespace

bool Capabilities::Terminal() const { return IsRegistered(m_Sets, http::Method::kGet, kPathTerminal); }

bool Capabilities::Setup() const { return IsRegistered(m_Sets, http::Method::kPost, kPathSetup); }

void Capabilities::WriteMember(json::Writer &body) const {
  body.Key(kKeyCapabilities);
  body.BeginObject();
  body.Key(kKeyTerminal);
  body.Bool(Terminal());
  body.Key(kKeySetup);
  body.Bool(Setup());
  body.EndObject();
}

}  // namespace prvsly::admin
