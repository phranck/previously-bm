/**
 * @file origin.cpp
 * @brief The host and origin rules: see `origin.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/origin.hpp"

#include "core/network/ip_text.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kLocalhost = "localhost";   ///< The name every machine has for itself.
constexpr std::string_view kLocalSuffix = ".local";    ///< Under it the machine answers to its short name.
constexpr std::string_view kScheme = "http://";        ///< The scheme of the admin's own page.
constexpr char kPortSeparator = ':';                   ///< Between a host and its port.
constexpr char kDomainSeparator = '.';                 ///< Between the labels of a name.
constexpr char kBracketOpen = '[';                     ///< Opens an IPv6 address in a host.
constexpr char kBracketClose = ']';                    ///< Closes it.
constexpr std::size_t kPortDigitsMax = 5;              ///< The most digits of a port.
constexpr std::size_t kSeparatorBytes = 1;             ///< The width of a bracket or a colon.

/** @brief The name or address of a host, and whether it is an address. */
struct HostName {
  std::string_view name;      ///< The name or address without brackets and port; empty by default.
  bool is_address = false;    ///< Whether it is an IPv4 or IPv6 address; `false` by default.
};

/**
 * @brief Whether the text after a name is nothing or a port.
 * @param rest What follows the name or the closing bracket.
 * @return `true` for nothing, or for `:` and one to five digits that make a port from `1` to `65535`.
 */
bool IsPortOrNothing(std::string_view rest) {
  if (rest.empty()) {
    return true;
  }
  if (rest.front() != kPortSeparator) {
    return false;
  }
  rest.remove_prefix(kSeparatorBytes);
  const std::optional<std::uint16_t> port = rest.size() <= kPortDigitsMax ? WholeNumber<std::uint16_t>(rest) : std::nullopt;
  return port && *port != 0;
}

/**
 * @brief Splits a `Host` header into its name and port, and checks both.
 * @param host The header's value.
 * @return The name, or `std::nullopt` if the header is no name or address with a port or none.
 */
std::optional<HostName> ReadHost(std::string_view host) {
  if (host.starts_with(kBracketOpen)) {
    const std::size_t close = host.find(kBracketClose);
    if (close == std::string_view::npos || !IsPortOrNothing(host.substr(close + kSeparatorBytes))) {
      return std::nullopt;
    }
    const std::string_view address = host.substr(kSeparatorBytes, close - kSeparatorBytes);
    return IsIpv6Text(address) ? std::optional<HostName>{{.name = address, .is_address = true}} : std::nullopt;
  }
  const std::size_t port = host.find(kPortSeparator);
  const std::string_view name = host.substr(0, port);
  if (port != std::string_view::npos && !IsPortOrNothing(host.substr(port))) {
    return std::nullopt;
  }
  return HostName{.name = name, .is_address = IsIpv4Text(name)};
}

/**
 * @brief Whether a name is this machine's short name under `.local`.
 * @param name Any name.
 * @param short_name The hostname up to its first dot.
 * @return `true` for @p short_name and `.local` joined, in any case.
 */
bool IsShortNameUnderLocal(std::string_view name, std::string_view short_name) {
  return EqualAnyCase(name.substr(0, short_name.size()), short_name) && EqualAnyCase(name.substr(short_name.size()), kLocalSuffix);
}

}  // namespace

bool NamesThisMachine(std::string_view host, std::string_view hostname) {  // NOLINT(bugprone-easily-swappable-parameters): what the request names and what the machine is called
  const std::optional<HostName> read = ReadHost(host);
  if (!read) {
    return false;
  }
  if (read->is_address || EqualAnyCase(read->name, kLocalhost)) {
    return true;
  }
  const std::string_view short_name = hostname.substr(0, hostname.find(kDomainSeparator));
  return !short_name.empty() && (EqualAnyCase(read->name, hostname) || EqualAnyCase(read->name, short_name) ||
                                 IsShortNameUnderLocal(read->name, short_name));
}

bool FromThisPage(std::string_view origin, std::string_view host) {
  return !host.empty() && origin.starts_with(kScheme) && EqualAnyCase(origin.substr(kScheme.size()), host);
}

}  // namespace prvsly::admin
