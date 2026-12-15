/**
 * @file release_list.cpp
 * @brief The releases of Previously on GitHub, as the admin reads them: see `release_list.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/release_list.hpp"

#include "core/text/utf8.hpp"
#include "interface/admin-fetch/web_address.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-update/release_sums.hpp"

#include <algorithm>
#include <memory>
#include <utility>

namespace prvsly::admin {

namespace {

using json::Kind;
using json::Value;

constexpr std::string_view kKeyDraft = "draft";                ///< A release's member that says whether it is a draft.
constexpr std::string_view kKeyPrerelease = "prerelease";      ///< Its member that says whether it is a prerelease.
constexpr std::string_view kKeyTag = "tag_name";               ///< Its member that holds its tag.
constexpr std::string_view kKeyBody = "body";                  ///< Its member that holds its notes as Markdown.
constexpr std::string_view kKeyAssets = "assets";              ///< Its member that lists its files.
constexpr std::string_view kKeyName = "name";                  ///< A file's member that holds its name.
constexpr std::string_view kKeySize = "size";                  ///< A file's member that holds its bytes.
constexpr std::string_view kKeyAddress = "browser_download_url";  ///< A file's member that holds where it is downloaded from.

/**
 * @brief Whether a member is `true`.
 * @param member A member's value; none where it is not there.
 * @return `true` only for the JSON `true`.
 */
bool IsTrue(const std::optional<Value> &member) { return member && member->GetKind() == Kind::kTrue; }

/**
 * @brief Notes cut to `kReleaseNotesBytesMax`, at the start of a character.
 * @param notes The notes as GitHub keeps them.
 * @return @p notes where they fit; their first bytes up to the last character that ends within the limit otherwise.
 */
std::string CutNotes(std::string notes) {
  if (notes.size() <= kReleaseNotesBytesMax) {
    return notes;
  }
  std::size_t end = kReleaseNotesBytesMax;
  while (end > 0 && IsContinuationByte(notes.at(end))) {
    --end;
  }
  notes.resize(end);
  return notes;
}

/**
 * @brief One of a release's files, checked.
 * @param asset An element of the release's `assets`.
 * @param bytes_max The most bytes that file may have.
 * @return Its address and size where the address is one `ReleaseAddress()` takes and the size is from `1` to @p bytes_max; none otherwise.
 */
std::optional<ReleaseAsset> CheckedAsset(const Value &asset, std::uint64_t bytes_max) {
  std::optional<std::string> address = json::TextOf(asset.Member(kKeyAddress));
  const std::optional<Value> size_member = asset.Member(kKeySize);
  const std::optional<std::int64_t> size = size_member ? size_member->Integer() : std::nullopt;
  if (!address || !ReleaseAddress(*address) || !size || *size <= 0 || static_cast<std::uint64_t>(*size) > bytes_max) {
    return std::nullopt;
  }
  return ReleaseAsset{.address = std::move(*address), .size = static_cast<std::uint64_t>(*size)};
}

/**
 * @brief Reads the files of a release that an install needs.
 * @param assets The release's `assets`.
 * @param kernel_name This board's kernel.
 * @param release Where they go.
 */
void ReadAssets(const Value &assets, std::string_view kernel_name, Release &release) {
  for (std::size_t position = 0; position < assets.Size(); ++position) {
    const std::optional<Value> asset = assets.At(position);
    if (!asset || asset->GetKind() != Kind::kObject) {
      continue;
    }
    const std::optional<std::string> name = json::TextOf(asset->Member(kKeyName));
    if (!name) {
      continue;
    }
    if (!kernel_name.empty() && *name == kernel_name) {
      release.kernel = CheckedAsset(*asset, kKernelBytesMax);
    } else if (*name == kBootArchiveName) {
      release.boot = release.boot_listed ? std::nullopt : CheckedAsset(*asset, kBootArchiveBytesMax);
      release.boot_listed = true;
    } else if (*name == kReleaseSumsName) {
      release.sums = CheckedAsset(*asset, kReleaseSumsBytesMax);
    } else if (*name == kReleaseSignatureName) {
      release.signature = CheckedAsset(*asset, kReleaseSignatureBytesMax);
    }
  }
}

/**
 * @brief Reads one release of the list.
 * @param entry An element of the list.
 * @param reading This board's kernel, and whether prereleases count.
 * @return The release where it counts; none for a draft, a prerelease that does not count, and an entry whose tag names no version.
 */
std::optional<Release> ReadRelease(const Value &entry, const ReleaseReading &reading) {
  if (entry.GetKind() != Kind::kObject || IsTrue(entry.Member(kKeyDraft))) {
    return std::nullopt;
  }
  const bool prerelease = IsTrue(entry.Member(kKeyPrerelease));
  if (prerelease && !reading.prereleases) {
    return std::nullopt;
  }
  const std::optional<std::string> tag = json::TextOf(entry.Member(kKeyTag));
  std::optional<ReleaseVersion> version = tag && tag->starts_with(kReleaseTagPrefix) ? ReadReleaseVersion(*tag) : std::nullopt;
  if (!version) {
    return std::nullopt;
  }
  Release release{.version = std::move(*version), .notes = CutNotes(json::TextOf(entry.Member(kKeyBody)).value_or(std::string{})), .prerelease = prerelease};
  if (const std::optional<Value> assets = entry.Member(kKeyAssets); assets && assets->GetKind() == Kind::kArray) {
    ReadAssets(*assets, reading.kernel_name, release);
  }
  return release;
}

}  // namespace

bool ReleaseAddress(std::string_view address) {
  const std::optional<fetch::WebAddress> parts = fetch::ReadWebAddress(address);
  return parts.has_value() && fetch::HostAllowed(parts->host, kReleaseHosts);
}

std::optional<std::vector<Release>> ReadReleaseList(std::string_view body, const ReleaseReading &reading) {
  // About 2 megabytes of nodes, so the table lives on the heap.
  const auto document = std::make_unique<json::DocumentOf<kReleaseListNodesMax>>();
  if (!document->Parse(body, kReleaseListStringBytesMax)) {
    return std::nullopt;
  }
  const Value root = document->Root();
  if (root.GetKind() != Kind::kArray) {
    return std::nullopt;
  }
  std::vector<Release> releases{};
  for (std::size_t position = 0; position < root.Size(); ++position) {
    if (const std::optional<Value> entry = root.At(position)) {
      if (std::optional<Release> release = ReadRelease(*entry, reading)) {
        releases.push_back(std::move(*release));
      }
    }
  }
  std::ranges::stable_sort(releases, [](const Release &left, const Release &right) { return NewerThan(left.version, right.version); });
  return releases;
}

}  // namespace prvsly::admin
