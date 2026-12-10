/**
 * @file imager_network.cpp
 * @brief The Wi-Fi network Raspberry Pi Imager wrote onto a card: see
 *        `imager_network.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/imager_network.hpp"

#include "core/text/yaml_line.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly {

namespace {

/// The key whose lines below hold the access points: `"access-points:"`.
constexpr std::string_view kAccessPoints = "access-points:";
/// The key of an access point's password: `"password:"`.
constexpr std::string_view kPasswordKey = "password:";
/// The key of the country Imager 2 writes: `"regulatory-domain:"`.
constexpr std::string_view kCountryKey = "regulatory-domain:";

}  // namespace

std::optional<ImagerWifi> ImagerWifi::Read(std::string_view text, std::string_view command_line_country) {  // NOLINT(bugprone-easily-swappable-parameters): the file, then the country of the command line, as `imager_network.hpp` documents
  ImagerWifi wifi;
  std::optional<std::size_t> access_points;  // the indent of `access-points:` while its first point is looked for
  std::optional<std::size_t> point;          // the indent of the first point's name while its lines are read
  bool named = false;
  bool country_read = false;
  for (std::string_view rest = text; !rest.empty();) {
    const YamlLine line = TakeYamlLine(rest);
    if (line.text.empty()) {
      continue;
    }
    if (point && line.indent <= *point) {
      point.reset();
    }
    if (line.text.starts_with(kCountryKey) && !country_read) {
      const std::optional<std::size_t> size = ReadYamlValue(YamlValueAfter(line.text, kCountryKey), wifi.m_Country);
      wifi.m_nCountry = size.value_or(0);
      country_read = true;
    } else if (point && line.text.starts_with(kPasswordKey)) {
      const std::optional<std::size_t> size = ReadYamlValue(YamlValueAfter(line.text, kPasswordKey), wifi.m_Password);
      if (!size) {
        return std::nullopt;
      }
      wifi.m_nPassword = *size;
    } else if (access_points && line.indent > *access_points && line.text.back() == kYamlKeyEnd) {
      const std::optional<std::size_t> size = ReadYamlValue(line.text.substr(0, line.text.size() - 1), wifi.m_Name);
      if (!size || *size == 0) {
        return std::nullopt;
      }
      wifi.m_nName = *size;
      named = true;
      point = line.indent;
      access_points.reset();
    } else if (line.text == kAccessPoints && !named) {
      access_points = line.indent;
    }
  }
  if (!named) {
    return std::nullopt;
  }
  if (wifi.m_nCountry == 0 && command_line_country.size() <= wifi.m_Country.size()) {
    std::ranges::copy(command_line_country, wifi.m_Country.begin());
    wifi.m_nCountry = command_line_country.size();
  }
  return wifi;
}

WifiConfig ImagerWifi::Config() const {
  return {.name = {m_Name.data(), m_nName},
          .password = {m_Password.data(), m_nPassword},
          .country = m_nCountry == 0 ? kWifiCountryDefault : std::string_view{m_Country.data(), m_nCountry}};
}

}  // namespace prvsly
