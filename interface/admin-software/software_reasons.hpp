/**
 * @file software_reasons.hpp
 * @brief The reasons the answers about the software catalog give, as the Python admin's `software.py` names them and `admin/interface/answers.d.ts` lists them.
 *
 * Each answer is `200` where it went through and `409` where it did not, and
 * carries the values `answers.d.ts` names beside its reason. The page turns
 * each into a sentence from its catalog (`reasons.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_REASONS_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_REASONS_HPP_

#include <string_view>

namespace prvsly::admin {

/// An entry was kept, added or changed: answered `200` with `name`.
inline constexpr std::string_view kReasonSoftwareKept = "software.kept";

/// An entry was taken out of the catalog: answered `200` with `name`.
inline constexpr std::string_view kReasonSoftwareRemoved = "software.removed";

/// A shipped entry is as it was shipped again: answered `200` with `name`.
inline constexpr std::string_view kReasonSoftwareRestored = "software.restored";

/// An entry breaks the rules of its fields: answered `409` with `fields`, the names of those fields in the order of `kSoftwareFieldNames`.
inline constexpr std::string_view kReasonSoftwareRefused = "software.refused";

/// What was sent is no object with exactly the fields an entry is sent with: answered `409`.
inline constexpr std::string_view kReasonSoftwareNotAnEntry = "software.not-an-entry";

/// The name of a new entry gives the identifier of one listed or removed already: answered `409` with `name`.
inline constexpr std::string_view kReasonSoftwareNameTaken = "software.name-taken";

/// No entry of the catalog has the identifier a request gave: answered `409` with `asked`.
inline constexpr std::string_view kReasonSoftwareNoSuch = "software.no-such";

/// The identifier a request gave is no shipped entry's, so there is nothing to bring back: answered `409` with `asked`.
inline constexpr std::string_view kReasonSoftwareNotShipped = "software.not-shipped";

/// The file of changes is there and cannot be read, or breaks its format, so nothing in it is changed: answered `409` with `detail`.
inline constexpr std::string_view kReasonSoftwareNotReadable = "software.not-readable";

/// The file of changes could not be written, or would be larger than the admin keeps: answered `409` with `detail`.
inline constexpr std::string_view kReasonSoftwareCouldNotWrite = "software.could-not-write";

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_REASONS_HPP_
