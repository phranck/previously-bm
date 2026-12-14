/**
 * @file release_sums.hpp
 * @brief The digest a release's `SHA256SUMS` lists for one of its files.
 *
 * `SHA256SUMS` holds one line per signed asset, its SHA-256 as 64 lowercase hex
 * digits, two spaces and its name, as `sha256sum` writes it
 * (`docs/releasing.md`). It is read as strictly as `read_sums()` in
 * `scripts/build/release.py` reads it, which checks every release before it
 * is published: a line of any other form, or a name listed twice, makes the
 * whole file unreadable. Pure, so `release_sums_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SUMS_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SUMS_HPP_

#include "interface/admin-crypto/sha256.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The name of a release's list of digests: `"SHA256SUMS"`, as `SUMS_NAME` in `scripts/build/release.py`.
inline constexpr std::string_view kReleaseSumsName = "SHA256SUMS";

/// The name of the signature of that list: `"SHA256SUMS.sig"`, as `SIGNATURE_NAME` in `scripts/build/release.py`.
inline constexpr std::string_view kReleaseSignatureName = "SHA256SUMS.sig";

/// The most bytes a release's `SHA256SUMS` has: `4096`, room for both kernels and their boot archive.
inline constexpr std::size_t kReleaseSumsBytesMax = 4096;

/// The most bytes its signature has: `256`, more than the DER form of an ECDSA P-256 signature, which is at most 72.
inline constexpr std::size_t kReleaseSignatureBytesMax = 256;

/**
 * @brief The digest `SHA256SUMS` lists for a file.
 * @param sums The whole file: lines, each ending in a line feed, the last one possibly without.
 * @param name The file's name, such as `previously-pi5.img`.
 * @return Its digest; `std::nullopt` where the file does not list @p name, has a line that is not 64 lowercase hex digits, two spaces and a name without `/` or white space, or lists a name twice.
 */
[[nodiscard]] std::optional<crypto::Sha256Digest> ListedDigest(std::string_view sums, std::string_view name);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_SUMS_HPP_
