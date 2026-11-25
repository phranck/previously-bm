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

/// An address names a file of an archive.org item, or an item with one file worth having: answered `200` with `fields`, `page`, and `picture` where `fields` has a cover.
inline constexpr std::string_view kReasonLookupFound = "lookup.found";

/// An address names an item with several files worth having: answered `200` with `files` to choose one from.
inline constexpr std::string_view kReasonLookupChoose = "lookup.choose";

/// What was sent is no https address with a host, or longer than `kAddressBytesMax`: answered `409`.
inline constexpr std::string_view kReasonLookupNotAnAddress = "lookup.not-an-address";

/// The address is on a host no adapter reads, which is any host but `archive.org` and `www.archive.org`: answered `409` with `host`.
inline constexpr std::string_view kReasonLookupNoAdapter = "lookup.no-adapter";

/// The address names no archive.org item, `/details/<item>` or `/download/<item>`: answered `409`.
inline constexpr std::string_view kReasonLookupNotAnItem = "lookup.not-an-item";

/// archive.org holds no such item: answered `409` with `item`.
inline constexpr std::string_view kReasonLookupNoSuchItem = "lookup.no-such-item";

/// The item holds no file worth having by the name the address gives: answered `409` with `file`.
inline constexpr std::string_view kReasonLookupNoSuchFile = "lookup.no-such-file";

/// The item holds no file worth having at all: answered `409` with `item`.
inline constexpr std::string_view kReasonLookupNothingToOffer = "lookup.nothing-to-offer";

/// archive.org could not be asked, or answered with an error: answered `409` with `detail`.
inline constexpr std::string_view kReasonLookupUnreachable = "lookup.unreachable";

/// archive.org's answer is no item's metadata, or longer than `kLookupAnswerBytesMax`: answered `409`.
inline constexpr std::string_view kReasonLookupUnreadable = "lookup.unreadable";

/// A download began: answered `200` with `name`.
inline constexpr std::string_view kReasonDownloadStarted = "download.started";

/// No entry of the catalog has the identifier the request gave: answered `409`.
inline constexpr std::string_view kReasonDownloadNoSuchEntry = "download.no-such-entry";

/// The entry is no CD image: answered `409` with `name`.
inline constexpr std::string_view kReasonDownloadNotADisc = "download.not-a-disc";

/// The entry's address is no https address, or the address or a redirect reached a host it may not: answered `409` with `name`, and a download's outcome.
inline constexpr std::string_view kReasonDownloadNotAllowed = "download.not-allowed";

/// The entry's image is downloaded already: answered `409` with `name`.
inline constexpr std::string_view kReasonDownloadAlreadyThere = "download.already-there";

/// The card has less room than the entry's size: answered `409` with `name`, `size` and `free`.
inline constexpr std::string_view kReasonDownloadNoRoom = "download.no-room";

/// A download runs already: answered `409` with `name`, the entry it downloads.
inline constexpr std::string_view kReasonDownloadBusy = "download.busy";

/// A download's outcome: the image is whole and kept, with `name`.
inline constexpr std::string_view kReasonDownloadFinished = "download.finished";

/// A download's outcome: the answer was not the entry's size, with `name`, `size` and `got`.
inline constexpr std::string_view kReasonDownloadWrongSize = "download.wrong-size";

/// A download's outcome: the answer was not the entry's digest, with `name`.
inline constexpr std::string_view kReasonDownloadWrongDigest = "download.wrong-digest";

/// A download's outcome: the host could not be asked, answered with an error, or the card could not write the image, with `name`.
inline constexpr std::string_view kReasonDownloadFailed = "download.failed";

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_REASONS_HPP_
