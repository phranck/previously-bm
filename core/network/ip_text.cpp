/**
 * @file ip_text.cpp
 * @brief The IP address readers: see `ip_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/ip_text.hpp"

#include "core/numbers/whole_number.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly {

namespace {

constexpr char kIpv4Separator = '.';                    ///< Between the numbers of an IPv4 address.
constexpr std::size_t kIpv4Numbers = 4;                 ///< How many numbers an IPv4 address has.
constexpr std::size_t kIpv4DigitsMax = 3;               ///< The most digits of one of them.
constexpr char kIpv6Separator = ':';                    ///< Between the groups of an IPv6 address.
constexpr std::string_view kIpv6Compression = "::";     ///< Stands for the groups left out.
constexpr std::size_t kIpv6Groups = 8;                  ///< How many groups an IPv6 address has.
constexpr std::size_t kIpv6GroupDigitsMax = 4;          ///< The most hexadecimal digits of one group.
constexpr std::size_t kIpv4Groups = 2;                  ///< How many groups an IPv4 address takes in an IPv6 one.
constexpr unsigned kBitsPerNumber = 8;                  ///< The bits one number of an IPv4 address takes.
constexpr std::uint32_t kNumberMask = 0xFF;             ///< Selects the bits of one number.

/**
 * @brief Whether a text is a number of an IPv4 address.
 * @param text One part between the dots.
 * @return `true` for one to three digits, no leading `0` unless it is `0`, and a value of at most `255`.
 */
bool IsIpv4Number(std::string_view text) {
  const bool leading_zero = text.size() > 1 && text.front() == '0';
  return text.size() <= kIpv4DigitsMax && !leading_zero && WholeNumber<std::uint8_t>(text).has_value();
}

/**
 * @brief Whether a text is one group of an IPv6 address.
 * @param text One part between the colons.
 * @return `true` for one to four hexadecimal digits.
 */
bool IsIpv6Group(std::string_view text) {
  return text.size() <= kIpv6GroupDigitsMax && WholeNumber<std::uint16_t>(text, kHexadecimalBase).has_value();
}

/**
 * @brief How many groups a part of an IPv6 address has.
 * @param part The groups between two ends of the address or its `::`, joined by `:`; empty for none.
 * @param ends_address Whether the part is the address's last, which may close with an IPv4 address.
 * @return The groups, which an IPv4 address counts as two; `std::nullopt` if any is no group.
 */
std::optional<std::size_t> CountGroups(std::string_view part, bool ends_address) {
  if (part.empty()) {
    return 0;
  }
  std::size_t groups = 0;
  while (true) {
    const std::size_t separator = part.find(kIpv6Separator);
    const std::string_view group = part.substr(0, separator);
    if (separator == std::string_view::npos && ends_address && group.find(kIpv4Separator) != std::string_view::npos) {
      return IsIpv4Text(group) ? std::optional<std::size_t>{groups + kIpv4Groups} : std::nullopt;
    }
    if (!IsIpv6Group(group)) {
      return std::nullopt;
    }
    ++groups;
    if (separator == std::string_view::npos) {
      return groups;
    }
    part.remove_prefix(separator + 1);
  }
}

}  // namespace

void AppendIpv4(SpanWriter &out, std::uint32_t address) {
  for (std::size_t index = 0; index < kIpv4Numbers; ++index) {
    if (index > 0) {
      out.Append(std::string_view(&kIpv4Separator, 1));
    }
    const unsigned shift = static_cast<unsigned>(kIpv4Numbers - 1 - index) * kBitsPerNumber;
    out.AppendUnsigned((address >> shift) & kNumberMask);
  }
}

bool IsIpv4Text(std::string_view text) {
  std::size_t numbers = 0;
  while (true) {
    const std::size_t separator = text.find(kIpv4Separator);
    if (!IsIpv4Number(text.substr(0, separator))) {
      return false;
    }
    ++numbers;
    if (separator == std::string_view::npos) {
      return numbers == kIpv4Numbers;
    }
    text.remove_prefix(separator + 1);
  }
}

bool IsIpv6Text(std::string_view text) {
  const std::size_t compression = text.find(kIpv6Compression);
  if (compression == std::string_view::npos) {
    return CountGroups(text, true) == kIpv6Groups;
  }
  const std::optional<std::size_t> before_groups = CountGroups(text.substr(0, compression), false);
  const std::optional<std::size_t> after_groups = CountGroups(text.substr(compression + kIpv6Compression.size()), true);
  return before_groups && after_groups && *before_groups + *after_groups < kIpv6Groups;
}

}  // namespace prvsly
