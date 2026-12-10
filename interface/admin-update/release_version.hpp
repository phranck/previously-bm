/**
 * @file release_version.hpp
 * @brief A release's version as its tag and the build name it, and which of two versions is newer.
 *
 * A release of Previously is tagged `v` and its version, such as `v0.2.0`,
 * and a prerelease carries a suffix after a `-`, such as `v0.2.1-test`
 * (`docs/releasing.md`). The build names the same version without the `v`
 * (`Platform::Version()`, `RELEASE` in `scripts/build/version.py`). A
 * version is read only where it has this form, so a tag or a build that
 * names anything else is never compared. Pure, so `release_version_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_VERSION_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_VERSION_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// What a release's tag has before its version: `"v"`, as `TAG_PREFIX` in `scripts/build/release.py`.
inline constexpr std::string_view kReleaseTagPrefix = "v";

/// The most digits one number of a version has: `9`, so each fits 32 bits.
inline constexpr std::size_t kVersionDigitsMax = 9;

/// The most bytes a prerelease's suffix has: `32`. A longer one is no version.
inline constexpr std::size_t kVersionSuffixBytesMax = 32;

/** @brief A version: three numbers and, for a prerelease, a suffix. */
struct ReleaseVersion {
  std::uint32_t major = 0;  ///< The first number; `0` by default.
  std::uint32_t minor = 0;  ///< The second number; `0` by default.
  std::uint32_t patch = 0;  ///< The third number; `0` by default.
  std::string suffix{};     ///< What follows the `-` of a prerelease, such as `test`; empty by default and for a release.
};

/**
 * @brief Reads a version as a build or a tag names it.
 * @param text `MAJOR.MINOR.PATCH`, each from `1` to `kVersionDigitsMax` decimal digits, followed for a prerelease by `-` and from `1` to `kVersionSuffixBytesMax` ASCII letters, digits, `.` or `-`; a tag has `kReleaseTagPrefix` in front.
 * @return The version; `std::nullopt` for any other text, such as the desktop's `dev`.
 */
[[nodiscard]] std::optional<ReleaseVersion> ReadReleaseVersion(std::string_view text);

/**
 * @brief Whether one version is newer than another.
 *
 * The numbers decide first, in order. With the same numbers, a release is
 * newer than any prerelease of it, as Semantic Versioning orders them, and of
 * two prereleases the suffix that sorts later byte by byte is newer.
 *
 * @param candidate The version that may be newer.
 * @param than The version it is compared with.
 * @return `true` where @p candidate is newer than @p than; `false` where it is the same or older.
 */
[[nodiscard]] bool NewerThan(const ReleaseVersion &candidate, const ReleaseVersion &than);

/**
 * @brief A version as the page shows it and a release's notes head it.
 * @param version Any version.
 * @return `MAJOR.MINOR.PATCH`, with `-` and the suffix for a prerelease, without `kReleaseTagPrefix`.
 */
[[nodiscard]] std::string VersionText(const ReleaseVersion &version);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_VERSION_HPP_
