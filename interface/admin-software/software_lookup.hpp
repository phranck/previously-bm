/**
 * @file software_lookup.hpp
 * @brief Filling in a software entry from an archive.org address, as the Python admin's `lookup.py` does: the address read, the item's metadata asked for, the file it names chosen, and the thumbnail of the item's cover fetched.
 *
 * Somebody who found a package on archive.org has its address and nothing
 * else. `LookUpSoftware()` reads `/details/<item>` or `/download/<item>` and
 * a file after it, asks `https://archive.org/metadata/<item>`, and fills the
 * entry's name, address, kind, size, digest, description and cover from what
 * archive.org says, each one only where it passes its rule. The file's name
 * is matched against the item's own list rather than used as given, so
 * nothing typed into the address reaches a request but the item's
 * identifier. Every request goes through `fetch::Fetch()` to the archive's
 * hosts only (`fetch::kArchiveHosts`) and carries no cookie and no credential.
 *
 * The metadata is read with the admin's strict JSON reader, which refuses a
 * duplicate key, more than `json::kDepthMax` levels and more than
 * `kMetadataNodesMax` values, where Python's `json.loads()` takes them; such
 * an answer is `lookup.unreadable`. Logic only, so `software_lookup_test.cpp`
 * tests it on the host with a transport of its own and the answers
 * archive.org gave, kept in `testdata/`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_LOOKUP_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_LOOKUP_HPP_

#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// How long archive.org may stay silent during a lookup: `20` seconds, as the Python admin's `lookup.TIMEOUT_SECONDS`.
inline constexpr unsigned kLookupSilenceSeconds = 20;

/// The most bytes of archive.org's answer about one item: `4194304`, as the Python admin's `LONGEST_ANSWER`. A longer one is `lookup.unreadable`.
inline constexpr std::uint64_t kLookupAnswerBytesMax = std::uint64_t{4} * 1024 * 1024;

/// The most values the metadata of one item may hold, every array, object, key and string counted: `131072`, room for an item of several thousand files.
inline constexpr std::size_t kMetadataNodesMax = 131072;

/// The most bytes a floppy disk image has: `2949120`, 2.88 MB, as the Python admin's `LARGEST_FLOPPY_BYTES`. A file no larger is no CD, whatever archive.org calls it.
inline constexpr std::int64_t kLargestFloppyBytes = 2'949'120;

/// Where archive.org describes an item, before its identifier: `"https://archive.org/metadata/"`, as the Python admin's `ArchiveOrg.METADATA`.
inline constexpr std::string_view kArchiveMetadataPrefix = "https://archive.org/metadata/";

/// What the lookup asks archive.org's answers to be: `"application/json"`.
inline constexpr std::string_view kLookupAccept = "application/json";

/** @brief One file of an item, as the choice of file shows it (`answers.d.ts`'s `LookupFile`). */
struct LookupFile {
  std::string name{};                  ///< Its name in the item; empty by default.
  std::optional<std::int64_t> size{};  ///< What it weighs where archive.org states a size that passes, written `null` otherwise; none by default.
  std::string_view kind{};             ///< `kKindDisc` or `kKindFile`; empty by default.
  std::string address{};               ///< Where it is downloaded from; empty by default.
};

/** @brief The fields of an entry a lookup fills, each optional one only where its value passes its rule. */
struct LookupFields {
  std::string name{};                       ///< What the entry is called, from the file's name; empty by default.
  std::string address{};                    ///< Where the file is downloaded from; empty by default.
  std::string_view kind{};                  ///< `kKindDisc` or `kKindFile`; empty by default.
  std::string_view algorithm{};             ///< The digest's algorithm, always `sha1`, which archive.org states for every file; empty by default.
  std::optional<std::int64_t> size{};       ///< What the file weighs, from `1` to `kSoftwareBytesMax`; none by default.
  std::optional<std::string> digest{};      ///< Its SHA-1 in `40` lowercase hexadecimal digits; none by default.
  std::optional<std::string> description{}; ///< The item's description as plain text, at most `kDescriptionCodePointsMax` code points; none by default.
  std::optional<std::string> cover{};       ///< The address of the thumbnail of the item's cover; none by default.
};

/** @brief What a lookup answers, as the Python admin's `look_up()`. */
struct LookupResult {
  std::string_view reason{};      ///< One of the `kReasonLookup...` reasons; empty by default.
  LookupFields fields{};          ///< For `lookup.found`: the fields filled; empty by default.
  std::string page{};             ///< For `lookup.found`: the item's page on archive.org; empty by default.
  std::string picture{};          ///< For `lookup.found` with a cover: the thumbnail as a `data:` address; empty by default, where there is none.
  std::vector<LookupFile> files{};  ///< For `lookup.choose`: the files worth having; none by default.
  std::string_view value_key{};   ///< The member the reason carries beside it: `host`, `item`, `file` or `detail`; empty by default, for none.
  std::string value{};            ///< That member's text; empty by default.
};

/**
 * @brief Whether a lookup went through.
 * @param result What `LookUpSoftware()` answered.
 * @return `true` for `lookup.found` and `lookup.choose`, which are answered `200`; `false` for every refusal, answered `409`.
 */
[[nodiscard]] bool LookupFound(const LookupResult &result);

/**
 * @brief What an entry for a file is called, as the Python admin's `_name_of()`.
 * @param file_name The file's name in its item, which may hold `/`.
 * @return Its last step without its suffix, every `_` a space, every run of white space one space, cut to `kNameCodePointsMax` code points.
 */
[[nodiscard]] std::string EntryNameOf(std::string_view file_name);

/**
 * @brief Fills in an entry from an address, or offers the files to choose from.
 *
 * Asks nothing for an address it refuses. Otherwise asks archive.org for the
 * item's metadata, and for the thumbnail of its cover where the address names
 * one file; a cover that cannot be had leaves the entry without one.
 *
 * @param transport The board's DNS and TLS.
 * @param address What was sent as `address`; none where it is no string.
 * @return What to answer.
 */
[[nodiscard]] LookupResult LookUpSoftware(fetch::Transport &transport, const std::optional<std::string> &address);

/**
 * @brief Writes a lookup's answer as the Python admin's `_look_up_software()`: `ok`, `reason`, and the values the reason carries.
 * @param writer A writer at a value's place.
 * @param result What `LookUpSoftware()` answered.
 */
void WriteLookupAnswer(json::Writer &writer, const LookupResult &result);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_LOOKUP_HPP_
