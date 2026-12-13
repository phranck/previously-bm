/**
 * @file first_start_hostname.cpp
 * @brief The hostname a card's first start takes: see
 *        `first_start_hostname.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/first_start_hostname.hpp"

#include "core/text/yaml_line.hpp"

#include <cstddef>
#include <optional>
#include <span>

namespace prvsly {

namespace {

/// The key of the hostname in `user-data`: `"hostname:"`.
constexpr std::string_view kHostnameKey = "hostname:";

/**
 * @brief Whether a line is the hostname's.
 * @param line A line of `user-data`.
 * @return `true` for a line that is not indented and starts with
 *         `kHostnameKey`, followed by a blank or nothing, as YAML ends a key.
 */
bool IsHostnameLine(const YamlLine &line) {
  if (line.indent != 0 || !line.text.starts_with(kHostnameKey)) {
    return false;
  }
  const std::string_view after = line.text.substr(kHostnameKey.size());
  return after.empty() || kYamlBlanks.find(after.front()) != std::string_view::npos;
}

}  // namespace

FirstStartHostname ChooseFirstStartHostname(std::string_view user_data, bool has_hostname) {
  if (has_hostname) {
    return {};
  }
  for (std::string_view rest = user_data; !rest.empty();) {
    const YamlLine line = TakeYamlLine(rest);
    if (!IsHostnameLine(line)) {
      continue;
    }
    FirstStartHostname found{.choice = FirstStartHostnameChoice::kTake};
    // The value fills all but the last byte, which stays `0` and ends the name.
    const std::optional<std::size_t> size =
        ReadYamlValue(YamlValueAfter(line.text, kHostnameKey), std::span{found.name}.first(PRVSLY_HOSTNAME_LENGTH_MAX));
    // A value with a `0` byte in it ends before its size, and is no hostname either.
    if (!size || found.Name().size() != *size || !prvsly_hostname_valid(found.name.data())) {
      return {.choice = FirstStartHostnameChoice::kInvalid};
    }
    return found;
  }
  return {.choice = FirstStartHostnameChoice::kNone};
}

}  // namespace prvsly
