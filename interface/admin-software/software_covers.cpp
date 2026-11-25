/**
 * @file software_covers.cpp
 * @brief The covers of the software catalog kept on the machine: see `software_covers.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/software_covers.hpp"

#include <algorithm>
#include <array>

namespace prvsly::admin {

namespace {

/** @brief The first bytes of a kind of picture. */
struct CoverMagic {
  std::span<const std::uint8_t> start{};  ///< The bytes a picture of the kind starts with; none by default.
  std::string_view type{};                ///< Its content type; empty by default.
};

/// What a JPEG picture starts with: `FF D8 FF`.
constexpr std::array<std::uint8_t, 3> kJpegStart{0xff, 0xd8, 0xff};

/// What a PNG picture starts with: `89 'P' 'N' 'G' 0D 0A 1A 0A`.
constexpr std::array<std::uint8_t, 8> kPngStart{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};

/// What a GIF picture of 1987 starts with: `GIF87a`.
constexpr std::array<std::uint8_t, 6> kGif87Start{'G', 'I', 'F', '8', '7', 'a'};

/// What a GIF picture of 1989 starts with: `GIF89a`.
constexpr std::array<std::uint8_t, 6> kGif89Start{'G', 'I', 'F', '8', '9', 'a'};

/// Every kind of picture a cover may be, as the Python admin's `MAGIC`.
constexpr std::array<CoverMagic, 4> kCoverMagics{{
    {.start = kJpegStart, .type = kCoverTypeJpeg},
    {.start = kPngStart, .type = kCoverTypePng},
    {.start = kGif87Start, .type = kCoverTypeGif},
    {.start = kGif89Start, .type = kCoverTypeGif},
}};

/// Between an identifier and the stamp in a kept cover's name: `'.'`.
constexpr char kStampSeparator = '.';

}  // namespace

std::optional<std::string_view> CoverKind(std::span<const std::uint8_t> bytes) {
  const auto *found = std::ranges::find_if(kCoverMagics, [bytes](const CoverMagic &magic) {
    return bytes.size() >= magic.start.size() && std::ranges::equal(bytes.first(magic.start.size()), magic.start);
  });
  if (found == kCoverMagics.end()) {
    return std::nullopt;
  }
  return found->type;
}

std::string KeptCoverName(const SoftwareEntry &entry) { return entry.identifier + kStampSeparator + CoverStamp(entry.cover); }

bool IsKeptCoverOf(std::string_view identifier, std::string_view name) {
  if (name.size() != identifier.size() + 1 + kCoverStampDigits || !name.starts_with(identifier) || name.at(identifier.size()) != kStampSeparator) {
    return false;
  }
  return std::ranges::all_of(name.substr(identifier.size() + 1), [](char character) { return (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f'); });
}

}  // namespace prvsly::admin
