/**
 * @file software_covers.hpp
 * @brief The covers of the software catalog kept on the machine: what a kept cover is called, which names belong to an entry, and which pictures are served.
 *
 * The Python admin's `covers.py` keeps a cover as a file named after its
 * entry and the stamp of its address. Fetching a cover belongs to #603; this
 * names and checks what is kept, so `SoftwareRoutes` serves only a cover that
 * is the entry's current one and a picture.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_COVERS_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_COVERS_HPP_

#include "interface/admin-software/software_catalog.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The most bytes of a cover: `262144`, as the Python admin's `LARGEST_COVER`. A larger one is not served.
inline constexpr std::size_t kLargestCoverBytes = std::size_t{256} * 1024;

/// The content type of a JPEG picture: `"image/jpeg"`.
inline constexpr std::string_view kCoverTypeJpeg = "image/jpeg";

/// The content type of a PNG picture: `"image/png"`.
inline constexpr std::string_view kCoverTypePng = "image/png";

/// The content type of a GIF picture: `"image/gif"`.
inline constexpr std::string_view kCoverTypeGif = "image/gif";

/**
 * @brief What kind of picture bytes are, by their first bytes, as the Python admin's `covers.kind_of()`.
 * @param bytes Any bytes.
 * @return `kCoverTypeJpeg`, `kCoverTypePng` or `kCoverTypeGif` (GIF87a and GIF89a); none for bytes that start as no picture of these.
 */
[[nodiscard]] std::optional<std::string_view> CoverKind(std::span<const std::uint8_t> bytes);

/**
 * @brief What an entry's current cover is kept as, as the Python admin's `covers._name()`.
 * @param entry An entry with a cover.
 * @return `<identifier>.<stamp>`, the stamp `CoverStamp()` of its cover.
 */
[[nodiscard]] std::string KeptCoverName(const SoftwareEntry &entry);

/**
 * @brief Whether a kept file is a cover of an entry, any one it had, as the Python admin's `covers.forget()` matches them.
 * @param identifier The entry's identifier.
 * @param name The name of a file among the kept covers.
 * @return `true` for exactly @p identifier, `.`, and `kCoverStampDigits` lowercase hexadecimal digits; an identifier that starts another's, such as `doom` of `doom.2`, matches none of the other's.
 */
[[nodiscard]] bool IsKeptCoverOf(std::string_view identifier, std::string_view name);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_COVERS_HPP_
