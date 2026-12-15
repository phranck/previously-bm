/**
 * @file release_list.hpp
 * @brief The releases of Previously on GitHub, as the admin reads them from GitHub's list: their versions, their notes, and where this board's kernel, `SHA256SUMS` and its signature are.
 *
 * The admin asks `kReleaseListAddress` and reads the answer here. Every
 * field is somebody else's value, so each is checked before it counts, as
 * the Python admin's `release.py` checks its answer: a release that is a
 * draft, or whose tag names no version (`ReadReleaseVersion()`), is left
 * out; a prerelease is left out unless the build is a test build; an asset's
 * address has to be an https address on `kReleaseHosts`, and its size within
 * what that file can be. An asset that fails is treated as missing, which a
 * release without it offers nothing to install. Notes longer than
 * `kReleaseNotesBytesMax` are cut rather than refused, as the Python admin's
 * `LONGEST_NOTES` cuts them. Pure, so `release_list_test.cpp` tests it on
 * the host with a copy of GitHub's own answer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_LIST_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_LIST_HPP_

#include "interface/admin-fetch/allowed_hosts.hpp"
#include "interface/admin-update/release_version.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// Where GitHub lists the releases of `phranck/previously-bm`, newest first, `kReleasesPerPage` of them: the repository `REPOSITORY` in `scripts/build/release.py` names.
inline constexpr std::string_view kReleaseListAddress = "https://api.github.com/repos/phranck/previously-bm/releases?per_page=16";

/// How many releases the list holds: `16`, the number in `kReleaseListAddress`. The notes of an older release are not offered.
inline constexpr std::size_t kReleasesPerPage = 16;

/// What the list is asked for as: GitHub's own media type, as the Python admin's `HEADERS` asks it.
inline constexpr std::string_view kReleaseListAccept = "application/vnd.github+json";

/// The hosts the list and the files of a release may come from: GitHub's API, `github.com`, which a file's address names, and `githubusercontent.com` with every host below it, which GitHub redirects a download to, as the Python admin's `HOSTS` allows them.
inline constexpr std::array kReleaseHosts{fetch::AllowedHost{.name = "api.github.com"}, fetch::AllowedHost{.name = "github.com"},
                                         fetch::AllowedHost{.name = "githubusercontent.com", .below = true}};

/// The most bytes of the list: `4194304`, 4 MiB, as the Python admin's `LARGEST_LIST`. One release with its notes and files is about 32 KiB.
inline constexpr std::uint64_t kReleaseListBytesMax = std::uint64_t{4} * 1024 * 1024;

/// The most values the list holds, every array, object, key and string counted: `65536`. One release with eight files is about 820, so `kReleasesPerPage` of them with twice the files fit.
inline constexpr std::size_t kReleaseListNodesMax = 65536;

/// The most bytes of one string of the list as written, escapes included: `524288`, 512 KiB, several times the 125000 characters GitHub allows a release's notes.
inline constexpr std::size_t kReleaseListStringBytesMax = std::size_t{512} * 1024;

/// The most bytes of a release's notes that are kept: `65536`, as the Python admin's `LONGEST_NOTES`. Longer notes are cut at a character's start.
inline constexpr std::size_t kReleaseNotesBytesMax = std::size_t{64} * 1024;

/// The signed archive made by scripts/build/boot_archive.py.
inline constexpr std::string_view kBootArchiveName = "previously-boot.tar";
/// Limit transfer time and the work of checking a boot archive to 8 MiB.
inline constexpr std::uint64_t kBootArchiveBytesMax = std::uint64_t{8} * 1024 * 1024;

/** @brief One file of a release, where it is checked. */
struct ReleaseAsset {
  std::string address{};   ///< Where it is downloaded from: an https address on `kReleaseHosts`; empty by default.
  std::uint64_t size = 0;  ///< Its bytes, as GitHub states them, from `1` to the most that file may have; `0` by default.
};

/** @brief One published release, as the admin reads it. */
struct Release {
  ReleaseVersion version{};                ///< The version its tag names; `0.0.0` by default.
  std::string notes{};                     ///< Its notes as Markdown, at most `kReleaseNotesBytesMax` bytes; empty by default and where it has none.
  bool prerelease = false;                 ///< Whether GitHub marks it as a prerelease; `false` by default.
  std::optional<ReleaseAsset> kernel{};    ///< This board's kernel; none by default and where it is missing or fails its check.
  bool boot_listed = false;                ///< Distinguishes a legacy update from a malformed or duplicate archive.
  std::optional<ReleaseAsset> boot{};      ///< Present only for one acceptable archive.
  std::optional<ReleaseAsset> sums{};      ///< Its `SHA256SUMS`; none by default and where it is missing or fails its check.
  std::optional<ReleaseAsset> signature{}; ///< Its `SHA256SUMS.sig`; none by default and where it is missing or fails its check.
};

/** @brief How the list is read on this machine. */
struct ReleaseReading {
  std::string_view kernel_name{};  ///< The name of this board's kernel among a release's files, such as `previously-pi5.img`; empty by default, which finds none.
  bool prereleases = false;        ///< Whether prereleases count: `true` on a test build, which a test release is published for; `false`, the default, on a release build.
};

/**
 * @brief Reads GitHub's list of releases.
 * @param body The answer to `kReleaseListAddress`.
 * @param reading This board's kernel, and whether prereleases count.
 * @return The releases that count, newest version first, a release before its own prereleases; none where the answer is no JSON array within the limits above.
 */
[[nodiscard]] std::optional<std::vector<Release>> ReadReleaseList(std::string_view body, const ReleaseReading &reading);

/**
 * @brief Whether an address is one a release's file may be downloaded from.
 * @param address Any text.
 * @return `true` where `fetch::ReadWebAddress()` reads it and its host is one of `kReleaseHosts`.
 */
[[nodiscard]] bool ReleaseAddress(std::string_view address);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_LIST_HPP_
