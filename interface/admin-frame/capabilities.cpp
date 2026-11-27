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
constexpr std::string_view kKeySoftware = "software";          ///< Whether the admin has the software catalog.
constexpr std::string_view kKeyDimensionRom = "dimension_rom"; ///< Whether the admin has the bundled NeXTdimension ROM.
constexpr std::string_view kKeySetup = "setup";                ///< The jobs the Installer may ask for.

}  // namespace

bool Capabilities::Terminal() const { return IsRegistered(m_Sets, http::Method::kGet, kPathTerminal); }

bool Capabilities::Software() const { return IsRegistered(m_Sets, http::Method::kGet, kPathSoftware); }

bool Capabilities::DimensionRom() const { return IsRegistered(m_Sets, http::Method::kGet, kPathDimensionRom); }

std::span<const std::string_view> Capabilities::SetupJobs() const {
  for (const Routes *routes : m_Sets) {
    if (routes->AccessOf(http::Method::kPost, kPathSetup) != RouteAccess::kNone) {
      return routes->SetupJobs();
    }
  }
  return {};
}

void Capabilities::WriteMember(json::Writer &body) const {
  body.Key(kKeyCapabilities);
  body.BeginObject();
  body.Key(kKeyTerminal);
  body.Bool(Terminal());
  body.Key(kKeySoftware);
  body.Bool(Software());
  body.Key(kKeyDimensionRom);
  body.Bool(DimensionRom());
  body.Key(kKeySetup);
  body.BeginArray();
  for (const std::string_view job : SetupJobs()) {
    body.String(job);
  }
  body.EndArray();
  body.EndObject();
}

}  // namespace prvsly::admin
