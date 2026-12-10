/**
 * @file release_sums.cpp
 * @brief The digest a release's `SHA256SUMS` lists for a file: see `release_sums.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/release_sums.hpp"

#include "core/text/hex_text.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>

namespace prvsly::admin {

namespace {

/// What ends a line of the file.
constexpr char kLineEnd = '\n';

/// What stands between a digest and its name: two spaces, as `sha256sum` writes it.
constexpr std::string_view kNameSeparator = "  ";

/// What a name never holds: a folder's separator.
constexpr char kFolderSeparator = '/';

/// The digits a digest is written with: `64`.
constexpr std::size_t kDigestDigits = crypto::kSha256Bytes * kHexDigitsPerByte;

/**
 * @brief Whether a name is one a line may list.
 * @param name The text after the two spaces.
 * @return `true` for a name of at least one byte without `/` and without ASCII white space.
 */
bool ListableName(std::string_view name) {
  return !name.empty() && std::ranges::none_of(name, [](char byte) { return byte == kFolderSeparator || std::isspace(static_cast<unsigned char>(byte)) != 0; });
}

}  // namespace

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): the file's text, then the name it is searched for, as the declaration in release_sums.hpp names them.
std::optional<crypto::Sha256Digest> ListedDigest(std::string_view sums, std::string_view name) {
  std::optional<crypto::Sha256Digest> found{};
  std::set<std::string, std::less<>> names{};
  while (!sums.empty()) {
    const std::size_t end = sums.find(kLineEnd);
    const std::string_view line = sums.substr(0, end);
    sums = end == std::string_view::npos ? std::string_view{} : sums.substr(end + 1);
    crypto::Sha256Digest digest{};
    if (line.size() <= kDigestDigits + kNameSeparator.size() || !ReadHex(line.substr(0, kDigestDigits), digest) ||
        line.substr(kDigestDigits, kNameSeparator.size()) != kNameSeparator) {
      return std::nullopt;
    }
    const std::string_view listed = line.substr(kDigestDigits + kNameSeparator.size());
    if (!ListableName(listed) || !names.emplace(listed).second) {
      return std::nullopt;
    }
    if (listed == name) {
      found = digest;
    }
  }
  return found;
}

}  // namespace prvsly::admin
