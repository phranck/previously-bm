/**
 * @file software_catalog.hpp
 * @brief The software catalog: what an entry is and the rules of its fields, the shipped list, the file of changes laid over it, and what saving, removing and bringing back an entry make of that file.
 *
 * The Python admin's `software.py` keeps the catalog, and this reads and
 * writes it the same way. The shipped list is fixed; what is changed on the
 * machine lives in one file, `{"version": 1, "entries": [...], "removed":
 * [...]}`: the entries added or edited, in the order they were first written,
 * and the identifiers of the shipped entries removed. The catalog as the
 * machine lists it is the shipped list with those changes laid over it
 * (`MergedSoftware()`).
 *
 * Logic only: the file's text comes from a `SoftwareStore` and goes back to
 * it in `SoftwareRoutes`, so `software_catalog_test.cpp` tests every rule on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_CATALOG_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_CATALOG_HPP_

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/** @brief The fields of an entry, in the order the Python admin's `Entry` has them, which is the order a refusal names them in. */
enum class SoftwareField : std::uint8_t {
  kIdentifier,   ///< What a request names it by and what a downloaded file is called.
  kName,         ///< What it is called, one line.
  kDescription,  ///< What it is, any text without control characters but line breaks.
  kGroup,        ///< Which of `kSoftwareGroups` it is in.
  kVersion,      ///< Its version as the software writes it, or empty.
  kSystems,      ///< The identifiers of the systems of `kKnownSystems` it runs on.
  kAddress,      ///< Where it is downloaded from.
  kSize,         ///< What the file there weighs, in bytes.
  kAlgorithm,    ///< Which of `kDigestAlgorithms` its digest is.
  kDigest,       ///< The file's digest in lowercase hexadecimal.
  kKind,         ///< `kKindDisc` or `kKindFile`.
  kCover,        ///< The address of a thumbnail of its cover on archive.org, or empty.
};

/// How many fields an entry has: `12`, `SoftwareField::kIdentifier` to `SoftwareField::kCover`.
inline constexpr std::size_t kSoftwareFieldCount = 12;

/// The name of each field, in the order of `SoftwareField`, as JSON carries it and a refusal's `fields` names it.
inline constexpr std::array<std::string_view, kSoftwareFieldCount> kSoftwareFieldNames{
    "identifier", "name", "description", "group", "version", "systems", "address", "size", "algorithm", "digest", "kind", "cover",
};

/**
 * @brief The name of a field, as JSON carries it.
 * @param field The field.
 * @return Its name in `kSoftwareFieldNames`.
 */
[[nodiscard]] std::string_view NameOf(SoftwareField field);

/// Which fields of an entry a rule finds wrong, one bit for each `SoftwareField`; none set by default.
using SoftwareFields = std::bitset<kSoftwareFieldCount>;

/** @brief A group an entry can be in, and the folder of the File Viewer it is shown in. */
struct SoftwareGroup {
  std::string_view identifier{};  ///< What an entry names it by, such as `developer`; empty by default.
  std::string_view folder{};      ///< The name of its folder, shown as it is in every language, such as `Developer`; empty by default.
};

/// Every group, in the order the Software folder lists them, as the Python admin's `FOLDERS`.
inline constexpr std::array<SoftwareGroup, 4> kSoftwareGroups{{
    {.identifier = "developer", .folder = "Developer"},
    {.identifier = "tools", .folder = "Tools"},
    {.identifier = "applications", .folder = "Applications"},
    {.identifier = "games", .folder = "Games"},
}};

/// The `kind` of a CD image, which goes into the machine's CD-ROM drive: `"disc"`.
inline constexpr std::string_view kKindDisc = "disc";

/// The `kind` of a file of any other kind: `"file"`.
inline constexpr std::string_view kKindFile = "file";

/** @brief A digest an entry can be checked with. */
struct DigestAlgorithm {
  std::string_view name{};  ///< What an entry names it by, such as `sha1`; empty by default.
  std::size_t digits = 0;   ///< How many lowercase hexadecimal digits its digest has; `0` by default.
};

/// The digests an entry can be checked with, as the Python admin's `DIGEST_DIGITS`: SHA-1, which archive.org states for every file, with `40` digits, and SHA-256 with `64`.
inline constexpr std::array<DigestAlgorithm, 2> kDigestAlgorithms{{
    {.name = "sha1", .digits = 40},
    {.name = "sha256", .digits = 64},
}};

/// The most characters of an identifier: `64`, a first one of `a` to `z` or `0` to `9` and up to `63` more that may also be `.` or `-`.
inline constexpr std::size_t kIdentifierCharactersMax = 64;

/// The most code points of a name: `80`, one line of a window.
inline constexpr std::size_t kNameCodePointsMax = 80;

/// The most code points of a version: `40`.
inline constexpr std::size_t kVersionCodePointsMax = 40;

/// The most code points of a description: `500`.
inline constexpr std::size_t kDescriptionCodePointsMax = 500;

/// The most bytes of an address: `2048`.
inline constexpr std::size_t kAddressBytesMax = 2048;

/// The most bytes an entry may say it weighs: `1000000000`, more than any CD holds.
inline constexpr std::int64_t kSoftwareBytesMax = 1'000'000'000;

/// The step of an archive.org path that downloads a file: `"download"`, as in `/download/<item>/<file>`.
inline constexpr std::string_view kArchiveDownloadStep = "download";

/// The step of an archive.org path that describes an item: `"details"`, as in `/details/<item>`.
inline constexpr std::string_view kArchiveDetailsStep = "details";

/// Where an archive.org item is described, before its name: `"https://archive.org/details/"`, as the Python admin's `ARCHIVE_PAGE`.
inline constexpr std::string_view kArchivePagePrefix = "https://archive.org/details/";

/// Where an archive.org item's files are downloaded, before the item's name: `"https://archive.org/download/"`.
inline constexpr std::string_view kArchiveDownloadPrefix = "https://archive.org/download/";

/// Where the page asks for an entry's cover: `"/api/software/cover"`.
inline constexpr std::string_view kCoverRoute = "/api/software/cover";

/// The query parameter of the cover route that names the entry: `"entry"`.
inline constexpr std::string_view kCoverQueryEntry = "entry";

/// The query parameter of the cover route that carries the cover's stamp: `"v"`. The route does not read it; it makes a changed cover a new address.
inline constexpr std::string_view kCoverQueryStamp = "v";

/// How many hexadecimal digits a cover's stamp has: `12`, the first of the SHA-256 of its address.
inline constexpr std::size_t kCoverStampDigits = 12;

/// What the file of changes says about its format: `1`, the Python admin's `FILE_VERSION`. A read does not check it, as the Python admin's does not.
inline constexpr std::int64_t kSoftwareFileVersion = 1;

/// The most entries the file of changes holds: `256`. A file with more is unreadable, and a change that would make more is not written.
inline constexpr std::size_t kSoftwareEntriesMax = 256;

/// The most identifiers of removed entries the file of changes holds: `256`, kept like `kSoftwareEntriesMax`.
inline constexpr std::size_t kSoftwareRemovedMax = 256;

/// The most bytes of the file of changes: `4194304`. A store reads no more, and a change that would make it larger is not written.
inline constexpr std::size_t kSoftwareFileBytesMax = std::size_t{4} * 1024 * 1024;

/// Why the file of changes is unreadable where it is no catalog at all: `"not a software catalog"`.
inline constexpr std::string_view kDetailNotACatalog = "not a software catalog";

/// Why the file of changes is unreadable where an entry in it breaks a rule: `"an entry breaks its rules"`.
inline constexpr std::string_view kDetailEntryBroken = "an entry breaks its rules";

/** @brief One piece of software, as the Python admin's `Entry`. */
struct SoftwareEntry {
  std::string identifier{};           ///< What a request names it by, such as `nextstep-3.3-developer`; empty by default.
  std::string name{};                 ///< What it is called; empty by default.
  std::string description{};          ///< What it is; empty by default.
  std::string group{};                ///< The identifier of its group in `kSoftwareGroups`; empty by default.
  std::string version{};              ///< Its version, or empty; empty by default.
  std::vector<std::string> systems{};  ///< The identifiers of the systems it runs on; none by default.
  std::string address{};              ///< Where it is downloaded from; empty by default.
  std::int64_t size = 0;              ///< What it weighs in bytes; `0` by default, which no rule takes.
  std::string algorithm{};            ///< The name of its digest in `kDigestAlgorithms`; empty by default.
  std::string digest{};               ///< Its digest; empty by default.
  std::string kind{};                 ///< `kKindDisc` or `kKindFile`; empty by default.
  std::string cover{};                ///< The address of its cover, or empty for none; empty by default.

  /** @brief Whether two entries say the same in every field. @return `true` where they do. */
  bool operator==(const SoftwareEntry &) const = default;
};

/** @brief An entry read from JSON, and which of its fields were no value of their kind. */
struct ReadSoftware {
  SoftwareEntry entry{};      ///< The entry, each field that could not be read left at its default; the default entry by default.
  SoftwareFields unread{};    ///< The fields that were missing or of another kind, such as a number for a name; none by default.
};

/** @brief What is changed on the machine: the file of changes as it reads. */
struct SoftwareOverlay {
  std::vector<SoftwareEntry> entries{};  ///< The entries added or edited, in the order they were first written; none by default.
  std::vector<std::string> removed{};    ///< The identifiers of the shipped entries removed; none by default.
};

/** @brief The file of changes read, or why it is unreadable. */
struct ParsedOverlay {
  std::optional<SoftwareOverlay> overlay{};  ///< What it says; none where it is unreadable, which is the default.
  std::string_view detail{};                 ///< Why it is unreadable: `kDetailNotACatalog` or `kDetailEntryBroken`; empty where it reads.
};

/** @brief How an entry came to be in the catalog as the machine lists it. */
enum class SoftwareOrigin : std::uint8_t {
  kShipped,  ///< As it came with the program.
  kChanged,  ///< A shipped entry edited here.
  kAdded,    ///< Added here.
};

/** @brief One entry of the catalog as the machine lists it. */
struct ListedSoftware {
  SoftwareEntry entry{};                         ///< The entry; the default entry by default.
  SoftwareOrigin origin = SoftwareOrigin::kShipped;  ///< How it came to be there; `kShipped` by default.
};

/** @brief What a change to the catalog answers, and the file of changes it leaves. */
struct SoftwareChange {
  bool done = false;                          ///< Whether the change goes through once `overlay` is written; `false` by default.
  std::string_view reason{};                  ///< The reason of `software_reasons.hpp` the answer gives; empty by default.
  std::string name{};                         ///< The `name` the reason carries: the entry kept, removed or brought back, or the name taken; empty by default.
  SoftwareFields fields{};                    ///< The `fields` of `software.refused`; none by default.
  std::optional<SoftwareOverlay> overlay{};   ///< The file of changes to write where `done`; none by default and where nothing is written.
};

/**
 * @brief The entries this program ships, as the Python admin's `CATALOGUE`.
 * @return One entry, the NeXTSTEP 3.3 Developer CD on archive.org; made anew on each call, so no static object is built before the program runs.
 */
[[nodiscard]] std::vector<SoftwareEntry> ShippedSoftware();

/**
 * @brief Reads an entry's fields from an object, all but its identifier, which the caller gives.
 * @param object An object of JSON, read as it is: members it lacks or holds of another kind are named in `unread`, and members beyond the fields are ignored.
 * @param identifier The entry's identifier.
 * @return The entry and the fields that could not be read.
 */
[[nodiscard]] ReadSoftware ReadSoftwareFields(const json::Value &object, std::string identifier);

/**
 * @brief Which fields of an entry break their rule, as the Python admin's `software.problems()`.
 *
 * The rules are those of `software.py`, read with stricter addresses
 * (`fetch::ReadWebAddress()`): an identifier of `kIdentifierCharactersMax`, a name
 * of one line, a description, a group, a version that is empty or one line,
 * one to `kKnownSystems.size()` known systems, an address, a size above `0`
 * and at most `kSoftwareBytesMax`, an algorithm and a digest of its digits, a
 * kind, and a cover that is empty or an address on archive.org. A line is
 * blank where it holds nothing but ASCII blanks. The digest is judged only
 * where the algorithm is one of `kDigestAlgorithms`.
 *
 * @param entry The entry.
 * @param unread The fields that could not be read as their kind, which break their rule whatever their value.
 * @return The fields that break their rule; none for an entry that is well formed.
 */
[[nodiscard]] SoftwareFields SoftwareProblems(const SoftwareEntry &entry, SoftwareFields unread = {});

/**
 * @brief The identifier of an entry added under a name, as the Python admin's `_identifier_from()`.
 * @param name The name.
 * @return The name in lowercase with every run of anything but `a` to `z`, `0` to `9` and `.` written as one `-`, without `-` and `.` at either end, at most `kIdentifierCharactersMax` characters; empty where nothing is left.
 */
[[nodiscard]] std::string IdentifierFrom(std::string_view name);

/**
 * @brief The host an entry is downloaded from, which the Info window shows as where it comes from.
 * @param entry The entry.
 * @return The host of its address in lowercase; empty where the address is no address `fetch::ReadWebAddress()` takes.
 */
[[nodiscard]] std::string SourceOf(const SoftwareEntry &entry);

/**
 * @brief Whether a text is a digest of so many lowercase hexadecimal digits.
 * @param text Any text.
 * @param digits How many digits: a `DigestAlgorithm`'s `digits`.
 * @return `true` for exactly @p digits of `0` to `9` and `a` to `f`; `false` for anything else.
 */
[[nodiscard]] bool IsLowerHex(std::string_view text, std::size_t digits);

/**
 * @brief Whether a text is an archive.org item's name, as the Python admin's `ARCHIVE_ITEM`.
 * @param text Any text.
 * @return `true` for a letter or digit, then up to `99` letters, digits, `.`, `_` and `-`; `false` for anything else and for an empty text.
 */
[[nodiscard]] bool IsArchiveItem(std::string_view text);

/**
 * @brief The archive.org page of the item a file is downloaded from, as the Python admin's `page_of()`.
 * @param address Where an entry is downloaded from.
 * @return `https://archive.org/details/<item>` for an address `https://archive.org/download/<item>/<file>` whose item is a letter or digit and up to `99` letters, digits, `.`, `_` or `-`; empty for any other.
 */
[[nodiscard]] std::string PageOf(std::string_view address);

/**
 * @brief The stamp of a cover's address, which changes when the address does.
 * @param cover The address.
 * @return `kCoverStampDigits` lowercase hexadecimal digits, the first of the SHA-256 of the address.
 */
[[nodiscard]] std::string CoverStamp(std::string_view cover);

/**
 * @brief Where the page gets an entry's cover.
 * @param entry The entry.
 * @return `kCoverRoute` with `entry=` its identifier and `v=` the stamp of its cover; none where it has no cover.
 */
[[nodiscard]] std::optional<std::string> PictureOf(const SoftwareEntry &entry);

/**
 * @brief Writes an entry as the browser reads it, as the Python admin's `described()`: every field, then `for`, the names of its systems, `source`, `picture` or `null`, and `page`.
 * @param writer A writer inside an object, which is left open.
 * @param entry The entry.
 */
void WriteDescribedMembers(json::Writer &writer, const SoftwareEntry &entry);

/**
 * @brief Writes an entry as the browser reads it, as one object.
 * @param writer A writer at a value's place.
 * @param entry The entry.
 */
void WriteDescribed(json::Writer &writer, const SoftwareEntry &entry);

/**
 * @brief Reads the file of changes, held to the rules a save holds an entry to, as the Python admin's `software.read()`.
 *
 * An entry without `cover` has none, and a `page` in it is dropped, as files
 * of older builds hold them. The file is unreadable where it is no object
 * with an array `entries` and an array `removed` of strings, where an entry
 * has other members than an entry's fields, breaks a rule, or names the
 * identifier of one before it, and where it holds more than
 * `kSoftwareEntriesMax` entries or `kSoftwareRemovedMax` removed.
 *
 * @param text The file's text.
 * @return What it says, or why it is unreadable.
 */
[[nodiscard]] ParsedOverlay ParseOverlay(std::string_view text);

/**
 * @brief Writes the file of changes, as the Python admin's `_write()` does: `version`, `entries` with every field of each, and `removed`, indented by two spaces, with a line break at the end.
 * @param overlay What is changed.
 * @return The text; none where it would hold more than `kSoftwareEntriesMax` entries, `kSoftwareRemovedMax` removed, or `kSoftwareFileBytesMax` bytes.
 */
[[nodiscard]] std::optional<std::string> SerializeOverlay(const SoftwareOverlay &overlay);

/**
 * @brief The catalog as the machine lists it, as the Python admin's `_merged()`.
 * @param overlay What is changed.
 * @return The shipped entries not removed, each as changed where it was, in the shipped order, then the entries added, in the order they were added.
 */
[[nodiscard]] std::vector<ListedSoftware> MergedSoftware(const SoftwareOverlay &overlay);

/**
 * @brief The listed entry of an identifier, as the Python admin's `software.find()` finds it in the catalog.
 * @param listed The catalog as `MergedSoftware()` lists it.
 * @param identifier The identifier.
 * @return The entry, which lives in @p listed; `nullptr` for none.
 */
[[nodiscard]] const SoftwareEntry *FindListedSoftware(std::span<const ListedSoftware> listed, std::string_view identifier);

/**
 * @brief The shipped entries removed here, which can be brought back.
 * @param overlay What is changed.
 * @return Those entries as shipped, in the shipped order.
 */
[[nodiscard]] std::vector<SoftwareEntry> RemovedSoftware(const SoftwareOverlay &overlay);

/**
 * @brief Adds an entry, or writes over one, as the Python admin's `software.save()`.
 * @param overlay What is changed now.
 * @param values What the request sent as `entry`: an object of exactly the fields but the identifier, or it is `software.not-an-entry`.
 * @param replacing What the request sent as `replacing`: none or `null` to add an entry, the identifier of a listed entry to write over it, which keeps its identifier; anything else is `software.no-such`.
 * @return `software.kept` with the name, trimmed of blanks, and the new file; or the refusal, without one.
 */
[[nodiscard]] SoftwareChange SaveSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &values, const std::optional<json::Value> &replacing);

/**
 * @brief Takes an entry out of the catalog, as the Python admin's `software.remove()`: one added here for good, a shipped one written down as removed.
 * @param overlay What is changed now.
 * @param identifier What the request sent as `entry`.
 * @return `software.removed` with its name and the new file, or `software.no-such` where nothing listed has that identifier.
 */
[[nodiscard]] SoftwareChange RemoveSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &identifier);

/**
 * @brief Brings a shipped entry back as it was shipped, edited or removed, as the Python admin's `software.restore()`.
 * @param overlay What is changed now.
 * @param identifier What the request sent as `entry`.
 * @return `software.restored` with its name and the new file, or `software.not-shipped` where no shipped entry has that identifier.
 */
[[nodiscard]] SoftwareChange RestoreSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &identifier);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_CATALOG_HPP_
