/**
 * @file release_version.cpp
 * @brief A release's version, read and compared: see `release_version.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/release_version.hpp"

#include "core/numbers/whole_number.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <tuple>

namespace prvsly::admin {

namespace {

/// What parts the three numbers of a version.
constexpr char kNumberSeparator = '.';

/// What parts a prerelease's suffix from the numbers.
constexpr char kSuffixSeparator = '-';

/// How many numbers a version has: `3`.
constexpr std::size_t kVersionNumbers = 3;

/**
 * @brief Whether a byte may stand in a prerelease's suffix.
 * @param byte Any byte.
 * @return `true` for an ASCII letter or digit, `.` and `-`.
 */
bool SuffixByte(char byte) { return std::isalnum(static_cast<unsigned char>(byte)) != 0 || byte == kNumberSeparator || byte == kSuffixSeparator; }

/**
 * @brief Reads one number of a version.
 * @param digits The digits, alone.
 * @return The number; none unless @p digits is from `1` to `kVersionDigitsMax` decimal digits.
 */
std::optional<std::uint32_t> VersionNumber(std::string_view digits) {
  const bool all_digits = std::ranges::all_of(digits, [](char byte) { return std::isdigit(static_cast<unsigned char>(byte)) != 0; });
  if (digits.empty() || digits.size() > kVersionDigitsMax || !all_digits) {
    return std::nullopt;
  }
  return WholeNumber<std::uint32_t>(digits);
}

}  // namespace

std::optional<ReleaseVersion> ReadReleaseVersion(std::string_view text) {
  if (text.starts_with(kReleaseTagPrefix)) {
    text.remove_prefix(kReleaseTagPrefix.size());
  }
  ReleaseVersion version{};
  const std::size_t dash = text.find(kSuffixSeparator);
  if (dash != std::string_view::npos) {
    const std::string_view suffix = text.substr(dash + 1);
    if (suffix.empty() || suffix.size() > kVersionSuffixBytesMax || !std::ranges::all_of(suffix, SuffixByte)) {
      return std::nullopt;
    }
    version.suffix = std::string{suffix};
    text = text.substr(0, dash);
  }
  std::array<std::uint32_t, kVersionNumbers> numbers{};
  for (std::size_t index = 0; index < kVersionNumbers; ++index) {
    const bool last = index + 1 == kVersionNumbers;
    const std::size_t end = last ? text.size() : text.find(kNumberSeparator);
    if (end == std::string_view::npos) {
      return std::nullopt;
    }
    const std::optional<std::uint32_t> number = VersionNumber(text.substr(0, end));
    if (!number) {
      return std::nullopt;
    }
    numbers.at(index) = *number;
    text = last ? std::string_view{} : text.substr(end + 1);
  }
  version.major = std::get<0>(numbers);
  version.minor = std::get<1>(numbers);
  version.patch = std::get<2>(numbers);
  return version;
}

bool NewerThan(const ReleaseVersion &candidate, const ReleaseVersion &than) {
  const auto numbers = [](const ReleaseVersion &version) { return std::tie(version.major, version.minor, version.patch); };
  if (numbers(candidate) != numbers(than)) {
    return numbers(candidate) > numbers(than);
  }
  if (candidate.suffix.empty() || than.suffix.empty()) {
    return candidate.suffix.empty() && !than.suffix.empty();
  }
  return candidate.suffix > than.suffix;
}

std::string VersionText(const ReleaseVersion &version) {
  std::string text = std::to_string(version.major) + kNumberSeparator + std::to_string(version.minor) + kNumberSeparator + std::to_string(version.patch);
  if (!version.suffix.empty()) {
    text += kSuffixSeparator;
    text += version.suffix;
  }
  return text;
}

}  // namespace prvsly::admin
