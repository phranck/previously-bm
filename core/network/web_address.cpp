/**
 * @file web_address.cpp
 * @brief The web UI's address as the screen shows it: see `web_address.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/web_address.hpp"

#include "core/text/span_writer.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

constexpr std::string_view kPortSeparator = ":";  ///< Between the host and a port it names.
constexpr std::string_view kRoot = "/";           ///< The web UI's page, which ends the address.

}  // namespace

std::string_view WebAddress(std::string_view host, std::uint16_t port, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kHttpScheme);
  writer.Append(host);
  if (port != kHttpPort) {
    writer.Append(kPortSeparator);
    writer.AppendUnsigned(port);
  }
  writer.Append(kRoot);
  return writer.Failed() ? std::string_view{} : writer.Written();
}

}  // namespace prvsly
