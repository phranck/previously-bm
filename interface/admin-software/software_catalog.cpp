/**
 * @file software_catalog.cpp
 * @brief The software catalog: see `software_catalog.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/software_catalog.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/text_bytes.hpp"
#include "core/text/trim.hpp"
#include "core/text/utf8.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-fetch/web_address.hpp"
#include "interface/admin-json/json_text.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-software/archive_hosts.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

namespace prvsly::admin {

using fetch::ReadWebAddress;
using fetch::WebAddress;

namespace {

// The members of the file of changes and of an entry as the browser reads it, the Python admin's names.
constexpr std::string_view kKeyVersion = "version";  ///< In the file: `kSoftwareFileVersion`.
constexpr std::string_view kKeyEntries = "entries";  ///< In the file: the entries added or edited.
constexpr std::string_view kKeyRemoved = "removed";  ///< In the file: the identifiers of the shipped entries removed.
constexpr std::string_view kKeyPage = "page";        ///< In an entry the browser reads: the archive.org page; in a file of an older build, dropped.
constexpr std::string_view kKeyFor = "for";          ///< In an entry the browser reads: the names of its systems.
constexpr std::string_view kKeySource = "source";    ///< In an entry the browser reads: the host it is downloaded from.
constexpr std::string_view kKeyPicture = "picture";  ///< In an entry the browser reads: where the page gets its cover, or `null`.

/// The members an entry in the file of changes may have: its fields, and `page`, which files of older builds hold.
constexpr std::array<std::string_view, kSoftwareFieldCount + 1> kFileEntryMembers{
    "identifier", "name", "description", "group", "version", "systems", "address", "size", "algorithm", "digest", "kind", "cover", kKeyPage,
};

/// The blanks a name is trimmed of, and a line made only of which is empty: the ASCII space, tab, line feed, vertical tab, form feed and carriage return.
constexpr std::string_view kAsciiBlanks = " \t\n\v\f\r";

/// The one control character a text may hold: the line break `'\n'`, which a line may not.
constexpr char kLineBreak = '\n';

/// The first byte that is no control character: `0x20`, the space.
constexpr unsigned char kFirstPrintable = 0x20;

/// The control character above the printable ones: `0x7f`, DEL.
constexpr unsigned char kDelete = 0x7f;

/// What a run of other characters becomes in an identifier made from a name: `'-'`.
constexpr char kRunSeparator = '-';

/// The dot an identifier may hold: `'.'`.
constexpr char kIdentifierDot = '.';

/// What an identifier made from a name does not start or end with: `-` and `.`.
constexpr std::string_view kIdentifierEnds = "-.";

/// What an archive.org item's name may hold beside letters and digits: `.`, `_` and `-`.
constexpr std::string_view kArchiveItemMarks = "._-";

/// The most characters of an archive.org item's name: `100`, as the Python admin's `ARCHIVE_ITEM`.
constexpr std::size_t kArchiveItemCharactersMax = 100;

/// The step of an archive.org path that downloads a file: `"download"`, as in `/download/<item>/<file>`.
constexpr std::string_view kArchiveDownloadStep = "download";

/// The steps a download path of archive.org has at least: `4`, the empty one before the first `/`, `download`, the item and the file.
constexpr std::size_t kArchiveDownloadSteps = 4;

/// Where an archive.org item is described, before its name: `"https://archive.org/details/"`.
constexpr std::string_view kArchivePagePrefix = "https://archive.org/details/";

/// Between the steps of a path: `'/'`.
constexpr char kPathStep = '/';

/// Before a query: `"?"`.
constexpr std::string_view kQueryStart = "?";

/// Between a query parameter and its value: `"="`.
constexpr std::string_view kQueryAssign = "=";

/// Between query parameters: `"&"`.
constexpr std::string_view kQueryJoin = "&";

/// The spaces each level of the file of changes is indented by: `2`, as the Python admin's `json.dumps(indent=2)`.
constexpr std::size_t kFileIndent = 2;

/// What the file of changes ends with: one line break.
constexpr std::string_view kFileEnd = "\n";

/// The room the file of changes is first written into: `65536` bytes, which doubles while it does not fit.
constexpr std::size_t kFileRoomStart = std::size_t{64} * 1024;

/// The values of the file's root besides the entries and removed: the object, and the three keys and their values.
constexpr std::size_t kFileRootNodes = 1 + (std::size_t{2} * 3);

/// The values of one entry at most: the object, every member of `kFileEntryMembers` with its value, and a system for each of `kKnownSystems`.
constexpr std::size_t kFileNodesPerEntry = 1 + (std::size_t{2} * kFileEntryMembers.size()) + kKnownSystems.size();

/// The values of the largest file of changes that reads.
constexpr std::size_t kFileNodesMax = kFileRootNodes + (kSoftwareEntriesMax * kFileNodesPerEntry) + kSoftwareRemovedMax;

/// The file of changes, parsed; held on the heap, since its table takes about 280 kilobytes.
using FileDocument = json::DocumentOf<kFileNodesMax>;

/**
 * @brief The place of a field in `kSoftwareFieldNames` and in a `SoftwareFields`.
 * @param field The field.
 * @return Its place, `0` to `kSoftwareFieldCount - 1`.
 */
std::size_t IndexOf(SoftwareField field) { return static_cast<std::size_t>(field); }

/**
 * @brief The name of a field.
 * @param field The field.
 * @return Its name in `kSoftwareFieldNames`.
 */
std::string_view NameOf(SoftwareField field) { return At(std::span<const std::string_view>{kSoftwareFieldNames}, IndexOf(field)); }

/**
 * @brief Whether a character is an ASCII digit.
 * @param character Any character.
 * @return `true` for `0` to `9`.
 */
bool IsDigit(char character) { return character >= '0' && character <= '9'; }

/**
 * @brief Whether a character is a lowercase ASCII letter.
 * @param character Any character.
 * @return `true` for `a` to `z`.
 */
bool IsLower(char character) { return character >= 'a' && character <= 'z'; }

/**
 * @brief Whether a character is an ASCII letter or digit.
 * @param character Any character.
 * @return `true` for `a` to `z`, `A` to `Z` and `0` to `9`.
 */
bool IsAlphanumeric(char character) { return IsLower(character) || (character >= 'A' && character <= 'Z') || IsDigit(character); }

/**
 * @brief A character in lowercase.
 * @param character Any character.
 * @return The lowercase letter for an ASCII capital; the character itself for any other.
 */
char Lowered(char character) { return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character; }

/**
 * @brief Whether a text is text an entry may hold, as the Python admin's `_is_text()`.
 * @param text Any text, UTF-8 as the JSON reader gives it.
 * @param most The most code points.
 * @return `true` where it has at most @p most code points and no control character but the line break.
 */
bool IsText(std::string_view text, std::size_t most) {
  const bool clean = std::ranges::none_of(text, [](char character) {
    const auto byte = static_cast<unsigned char>(character);
    return (byte < kFirstPrintable && character != kLineBreak) || byte == kDelete;
  });
  return clean && CountCodePoints(text) <= most;
}

/**
 * @brief Whether a text is one line, as the Python admin's `_is_line()`.
 * @param text Any text.
 * @param most The most code points.
 * @return `true` where it is text (`IsText()`) with no line break and more than ASCII blanks.
 */
bool IsLine(std::string_view text, std::size_t most) {
  return IsText(text, most) && !TrimmedText(text, kAsciiBlanks).empty() && text.find(kLineBreak) == std::string_view::npos;
}

/**
 * @brief Whether a text is an identifier, as the Python admin's `IDENTIFIER`.
 * @param text Any text.
 * @return `true` for a letter `a` to `z` or a digit, then up to `kIdentifierCharactersMax - 1` of those, `.` and `-`.
 */
bool IsIdentifier(std::string_view text) {
  if (text.empty() || text.size() > kIdentifierCharactersMax || !(IsLower(text.front()) || IsDigit(text.front()))) {
    return false;
  }
  return std::ranges::all_of(text, [](char character) { return IsLower(character) || IsDigit(character) || character == kIdentifierDot || character == kRunSeparator; });
}

/**
 * @brief Whether an entry may be downloaded from an address, as the Python admin's `_is_address()`.
 * @param text Any text.
 * @return `true` for at most `kAddressBytesMax` bytes that `ReadWebAddress()` takes.
 */
bool IsAddress(std::string_view text) { return text.size() <= kAddressBytesMax && ReadWebAddress(text).has_value(); }

/**
 * @brief Whether an address is one an entry may hold on archive.org, as the Python admin's `_is_on_the_archive()`.
 * @param text Any text.
 * @return `true` for an address (`IsAddress()`) whose host is archive.org or below it.
 */
bool IsOnTheArchive(std::string_view text) {
  if (text.size() > kAddressBytesMax) {
    return false;
  }
  const std::optional<WebAddress> address = ReadWebAddress(text);
  return address.has_value() && IsArchiveHost(address->host);
}

/**
 * @brief Whether a text is a digest of so many lowercase hexadecimal digits.
 * @param text Any text.
 * @param digits How many digits.
 * @return `true` for exactly @p digits of `0` to `9` and `a` to `f`.
 */
bool IsLowerHex(std::string_view text, std::size_t digits) {
  return text.size() == digits && std::ranges::all_of(text, [](char character) { return IsDigit(character) || (character >= 'a' && character <= 'f'); });
}

/**
 * @brief Whether a text is an archive.org item's name, as the Python admin's `ARCHIVE_ITEM`.
 * @param text Any text.
 * @return `true` for a letter or digit, then up to `kArchiveItemCharactersMax - 1` letters, digits and `kArchiveItemMarks`.
 */
bool IsArchiveItem(std::string_view text) {
  if (text.empty() || text.size() > kArchiveItemCharactersMax || !IsAlphanumeric(text.front())) {
    return false;
  }
  return std::ranges::all_of(text, [](char character) { return IsAlphanumeric(character) || kArchiveItemMarks.find(character) != std::string_view::npos; });
}

/**
 * @brief The digest of a name.
 * @param name Any text.
 * @return Its entry in `kDigestAlgorithms`; `nullptr` for none.
 */
const DigestAlgorithm *FindAlgorithm(std::string_view name) {
  const auto *found = std::ranges::find(kDigestAlgorithms, name, &DigestAlgorithm::name);
  return found == kDigestAlgorithms.end() ? nullptr : found;
}

/**
 * @brief Whether a group is one of `kSoftwareGroups`.
 * @param identifier Any text.
 * @return `true` for the identifier of a group.
 */
bool IsGroup(std::string_view identifier) { return std::ranges::find(kSoftwareGroups, identifier, &SoftwareGroup::identifier) != kSoftwareGroups.end(); }

/**
 * @brief Whether a list of systems is one an entry may name.
 * @param systems The identifiers.
 * @return `true` for one to `kKnownSystems.size()` identifiers, each one of `kKnownSystems`.
 */
bool AreSystems(std::span<const std::string> systems) {
  return !systems.empty() && systems.size() <= kKnownSystems.size() && std::ranges::all_of(systems, [](const std::string &system) { return FindSystem(system) != nullptr; });
}

/**
 * @brief The entry of an identifier in a list.
 * @param entries The list.
 * @param identifier The identifier.
 * @return The first entry with it; `nullptr` for none.
 */
const SoftwareEntry *FindEntry(std::span<const SoftwareEntry> entries, std::string_view identifier) {
  const auto found = std::ranges::find(entries, identifier, &SoftwareEntry::identifier);
  return found == entries.end() ? nullptr : &*found;
}

/**
 * @brief Whether a list of identifiers holds one.
 * @param identifiers The list.
 * @param identifier The identifier.
 * @return `true` where it does.
 */
bool Holds(std::span<const std::string> identifiers, std::string_view identifier) { return std::ranges::find(identifiers, identifier) != identifiers.end(); }

/**
 * @brief The entries of a list without the one of an identifier.
 * @param entries The list.
 * @param identifier The identifier.
 * @return The rest, in their order.
 */
std::vector<SoftwareEntry> Without(std::span<const SoftwareEntry> entries, std::string_view identifier) {
  std::vector<SoftwareEntry> rest;
  std::ranges::copy_if(entries, std::back_inserter(rest), [identifier](const SoftwareEntry &entry) { return entry.identifier != identifier; });
  return rest;
}

/**
 * @brief A refusal of a change.
 * @param reason The reason.
 * @return The change, not done, with nothing to write.
 */
SoftwareChange Refused(std::string_view reason) { return {.reason = reason}; }

/**
 * @brief Writes an entry as the file of changes holds it: every field, in the order of `kSoftwareFieldNames`.
 * @param writer A writer at a value's place.
 * @param entry The entry.
 */
void WriteStored(json::Writer &writer, const SoftwareEntry &entry) {
  writer.BeginObject();
  writer.Key(NameOf(SoftwareField::kIdentifier));
  writer.String(entry.identifier);
  writer.Key(NameOf(SoftwareField::kName));
  writer.String(entry.name);
  writer.Key(NameOf(SoftwareField::kDescription));
  writer.String(entry.description);
  writer.Key(NameOf(SoftwareField::kGroup));
  writer.String(entry.group);
  writer.Key(NameOf(SoftwareField::kVersion));
  writer.String(entry.version);
  writer.Key(NameOf(SoftwareField::kSystems));
  writer.BeginArray();
  for (const std::string &system : entry.systems) {
    writer.String(system);
  }
  writer.EndArray();
  writer.Key(NameOf(SoftwareField::kAddress));
  writer.String(entry.address);
  writer.Key(NameOf(SoftwareField::kSize));
  writer.Integer(entry.size);
  writer.Key(NameOf(SoftwareField::kAlgorithm));
  writer.String(entry.algorithm);
  writer.Key(NameOf(SoftwareField::kDigest));
  writer.String(entry.digest);
  writer.Key(NameOf(SoftwareField::kKind));
  writer.String(entry.kind);
  writer.Key(NameOf(SoftwareField::kCover));
  writer.String(entry.cover);
  writer.EndObject();
}

/**
 * @brief Reads one entry of the file of changes.
 * @param value The entry's value.
 * @return The entry; none where it is no object of an entry's members or breaks a rule, with why in @p detail.
 * @param detail Where why goes: `kDetailNotACatalog` or `kDetailEntryBroken`.
 */
std::optional<SoftwareEntry> ReadStored(const json::Value &value, std::string_view &detail) {
  const bool members = value.GetKind() == json::Kind::kObject && value.OnlyMembers(kFileEntryMembers) &&
                       std::ranges::all_of(kSoftwareFieldNames, [&value](std::string_view name) { return name == NameOf(SoftwareField::kCover) || value.Member(name).has_value(); });
  if (!members) {
    detail = kDetailNotACatalog;
    return std::nullopt;
  }
  const std::optional<std::string> identifier = json::TextOf(value.Member(NameOf(SoftwareField::kIdentifier)));
  ReadSoftware read = ReadSoftwareFields(value, identifier.value_or(std::string{}));
  if (!identifier) {
    read.unread.set(IndexOf(SoftwareField::kIdentifier));
  }
  // An entry written before covers existed has none.
  if (!value.Member(NameOf(SoftwareField::kCover))) {
    read.unread.reset(IndexOf(SoftwareField::kCover));
  }
  if (SoftwareProblems(read.entry, read.unread).any()) {
    detail = kDetailEntryBroken;
    return std::nullopt;
  }
  return std::move(read.entry);
}

/// The bytes of the NeXTSTEP 3.3 Developer disc on archive.org: `403111936`, as that item's metadata gives them.
constexpr std::int64_t kDeveloperDiscBytes = 403111936;

}  // namespace

std::vector<SoftwareEntry> ShippedSoftware() {
  // Measured on 27 October 2026 from the item's own metadata on archive.org, as the Python admin's `CATALOGUE`.
  return {
      SoftwareEntry{
          .identifier = "nextstep-3.3-developer",
          .name = "NeXTSTEP 3.3 Developer",
          .description = "Compiler, Interface Builder, Project Builder and the documentation for NeXTSTEP 3.3.",
          .group = "developer",
          .version = "3.3",
          .systems = {"nextstep-3.3"},
          .address = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP_3.3_Developer.iso",
          .size = kDeveloperDiscBytes,
          .algorithm = "sha1",
          .digest = "268c66059c3c48df3bb4d2498785f2459bfa73cd",
          .kind = std::string{kKindDisc},
          .cover = "https://archive.org/download/NeXTSTEP33CISC/NeXTSTEP%20CD%20Folio_thumb.jpg",
      },
  };
}

ReadSoftware ReadSoftwareFields(const json::Value &object, std::string identifier) {
  ReadSoftware read{.entry = {.identifier = std::move(identifier)}};
  const auto read_text = [&object, &read](SoftwareField field, std::string &into) {
    std::optional<std::string> text = json::TextOf(object.Member(NameOf(field)));
    if (text) {
      into = std::move(*text);
    } else {
      read.unread.set(IndexOf(field));
    }
  };
  read_text(SoftwareField::kName, read.entry.name);
  read_text(SoftwareField::kDescription, read.entry.description);
  read_text(SoftwareField::kGroup, read.entry.group);
  read_text(SoftwareField::kVersion, read.entry.version);
  read_text(SoftwareField::kAddress, read.entry.address);
  read_text(SoftwareField::kAlgorithm, read.entry.algorithm);
  read_text(SoftwareField::kDigest, read.entry.digest);
  read_text(SoftwareField::kKind, read.entry.kind);
  read_text(SoftwareField::kCover, read.entry.cover);

  const std::optional<json::Value> systems = object.Member(NameOf(SoftwareField::kSystems));
  bool systems_read = systems.has_value() && systems->GetKind() == json::Kind::kArray;
  for (std::size_t position = 0; systems_read && position < systems->Size(); ++position) {
    std::optional<std::string> system = json::TextOf(systems->At(position));
    systems_read = system.has_value();
    if (systems_read) {
      read.entry.systems.push_back(std::move(*system));
    }
  }
  if (!systems_read) {
    read.entry.systems.clear();
    read.unread.set(IndexOf(SoftwareField::kSystems));
  }

  const std::optional<json::Value> size = object.Member(NameOf(SoftwareField::kSize));
  const std::optional<std::int64_t> bytes = size ? size->Integer() : std::nullopt;
  if (bytes) {
    read.entry.size = *bytes;
  } else {
    read.unread.set(IndexOf(SoftwareField::kSize));
  }
  return read;
}

SoftwareFields SoftwareProblems(const SoftwareEntry &entry, SoftwareFields unread) {
  SoftwareFields wrong = unread;
  const auto rule = [&wrong](SoftwareField field, bool kept) {
    if (!kept) {
      wrong.set(IndexOf(field));
    }
  };
  rule(SoftwareField::kIdentifier, IsIdentifier(entry.identifier));
  rule(SoftwareField::kName, IsLine(entry.name, kNameCodePointsMax));
  rule(SoftwareField::kDescription, IsText(entry.description, kDescriptionCodePointsMax));
  rule(SoftwareField::kGroup, IsGroup(entry.group));
  // Plenty of software names no version, so none is no fault.
  rule(SoftwareField::kVersion, entry.version.empty() || IsLine(entry.version, kVersionCodePointsMax));
  rule(SoftwareField::kSystems, AreSystems(entry.systems));
  rule(SoftwareField::kAddress, IsAddress(entry.address));
  rule(SoftwareField::kSize, entry.size > 0 && entry.size <= kSoftwareBytesMax);
  const DigestAlgorithm *algorithm = wrong.test(IndexOf(SoftwareField::kAlgorithm)) ? nullptr : FindAlgorithm(entry.algorithm);
  if (algorithm == nullptr) {
    // A digest is judged against its algorithm only where the algorithm is one this knows.
    wrong.set(IndexOf(SoftwareField::kAlgorithm));
    wrong.reset(IndexOf(SoftwareField::kDigest));
  } else {
    rule(SoftwareField::kDigest, IsLowerHex(entry.digest, algorithm->digits));
  }
  rule(SoftwareField::kKind, entry.kind == kKindDisc || entry.kind == kKindFile);
  rule(SoftwareField::kCover, entry.cover.empty() || IsOnTheArchive(entry.cover));
  return wrong;
}

std::string IdentifierFrom(std::string_view name) {
  std::string written;
  bool in_run = false;
  for (const char character : name) {
    const char lowered = Lowered(character);
    if (IsLower(lowered) || IsDigit(lowered) || lowered == kIdentifierDot) {
      written.push_back(lowered);
      in_run = false;
    } else if (!in_run) {
      written.push_back(kRunSeparator);
      in_run = true;
    }
  }
  const std::string_view trimmed = TrimmedText(written, kIdentifierEnds);
  // Cut, then trimmed again, since the cut may end on a separator; the start is trimmed already.
  return std::string{TrimmedText(trimmed.substr(0, kIdentifierCharactersMax), kIdentifierEnds)};
}

std::string SourceOf(const SoftwareEntry &entry) {
  const std::optional<WebAddress> address = ReadWebAddress(entry.address);
  return address ? address->host : std::string{};
}

std::string PageOf(std::string_view address) {
  if (address.size() > kAddressBytesMax) {
    return {};
  }
  const std::optional<WebAddress> read = ReadWebAddress(address);
  if (!read || !IsArchiveHost(read->host)) {
    return {};
  }
  std::vector<std::string_view> steps;
  std::string_view rest = read->path;
  for (std::size_t slash = rest.find(kPathStep); slash != std::string_view::npos; slash = rest.find(kPathStep)) {
    steps.push_back(rest.substr(0, slash));
    rest.remove_prefix(slash + 1);
  }
  steps.push_back(rest);
  const std::span<const std::string_view> path{steps};
  if (read->path.empty() || steps.size() < kArchiveDownloadSteps || At(path, 1) != kArchiveDownloadStep || !IsArchiveItem(At(path, 2))) {
    return {};
  }
  return std::string{kArchivePagePrefix} + std::string{At(path, 2)};
}

std::string CoverStamp(std::string_view cover) {
  crypto::Sha256 hash;
  hash.Update(BytesOfText(cover));
  const crypto::Sha256Digest digest = hash.Finish();
  std::string digits(digest.size() * kHexDigitsPerByte, '\0');
  static_cast<void>(WriteHex(digest, digits));  // the room is exactly the digest's digits
  digits.resize(kCoverStampDigits);
  return digits;
}

std::optional<std::string> PictureOf(const SoftwareEntry &entry) {
  if (entry.cover.empty()) {
    return std::nullopt;
  }
  // An identifier holds nothing a query escapes, so it stands as it is.
  return std::string{kCoverRoute} + std::string{kQueryStart} + std::string{kCoverQueryEntry} + std::string{kQueryAssign} + entry.identifier + std::string{kQueryJoin} +
         std::string{kCoverQueryStamp} + std::string{kQueryAssign} + CoverStamp(entry.cover);
}

void WriteDescribedMembers(json::Writer &writer, const SoftwareEntry &entry) {
  writer.Key(NameOf(SoftwareField::kIdentifier));
  writer.String(entry.identifier);
  writer.Key(NameOf(SoftwareField::kName));
  writer.String(entry.name);
  writer.Key(NameOf(SoftwareField::kDescription));
  writer.String(entry.description);
  writer.Key(NameOf(SoftwareField::kGroup));
  writer.String(entry.group);
  writer.Key(NameOf(SoftwareField::kVersion));
  writer.String(entry.version);
  writer.Key(NameOf(SoftwareField::kSystems));
  writer.BeginArray();
  for (const std::string &system : entry.systems) {
    writer.String(system);
  }
  writer.EndArray();
  writer.Key(NameOf(SoftwareField::kAddress));
  writer.String(entry.address);
  writer.Key(NameOf(SoftwareField::kSize));
  writer.Integer(entry.size);
  writer.Key(NameOf(SoftwareField::kAlgorithm));
  writer.String(entry.algorithm);
  writer.Key(NameOf(SoftwareField::kDigest));
  writer.String(entry.digest);
  writer.Key(NameOf(SoftwareField::kKind));
  writer.String(entry.kind);
  writer.Key(NameOf(SoftwareField::kCover));
  writer.String(entry.cover);
  writer.Key(kKeyFor);
  writer.BeginArray();
  for (const std::string &system : entry.systems) {
    if (const KnownSystem *known = FindSystem(system)) {
      writer.String(known->name);
    }
  }
  writer.EndArray();
  writer.Key(kKeySource);
  writer.String(SourceOf(entry));
  writer.Key(kKeyPicture);
  if (const std::optional<std::string> picture = PictureOf(entry)) {
    writer.String(*picture);
  } else {
    writer.Null();
  }
  writer.Key(kKeyPage);
  writer.String(PageOf(entry.address));
}

void WriteDescribed(json::Writer &writer, const SoftwareEntry &entry) {
  writer.BeginObject();
  WriteDescribedMembers(writer, entry);
  writer.EndObject();
}

ParsedOverlay ParseOverlay(std::string_view text) {
  if (text.size() > kSoftwareFileBytesMax) {
    return {.detail = kDetailNotACatalog};
  }
  const auto document = std::make_unique<FileDocument>();
  if (!document->Parse(text)) {
    return {.detail = kDetailNotACatalog};
  }
  const json::Value root = document->Root();
  const std::optional<json::Value> entries = root.Member(kKeyEntries);
  const std::optional<json::Value> removed = root.Member(kKeyRemoved);
  if (!entries || entries->GetKind() != json::Kind::kArray || !removed || removed->GetKind() != json::Kind::kArray || entries->Size() > kSoftwareEntriesMax ||
      removed->Size() > kSoftwareRemovedMax) {
    return {.detail = kDetailNotACatalog};
  }
  SoftwareOverlay overlay;
  for (std::size_t position = 0; position < removed->Size(); ++position) {
    std::optional<std::string> identifier = json::TextOf(removed->At(position));
    if (!identifier) {
      return {.detail = kDetailNotACatalog};
    }
    overlay.removed.push_back(std::move(*identifier));
  }
  for (std::size_t position = 0; position < entries->Size(); ++position) {
    const std::optional<json::Value> stored = entries->At(position);
    if (!stored) {
      return {.detail = kDetailNotACatalog};
    }
    std::string_view detail;
    std::optional<SoftwareEntry> entry = ReadStored(*stored, detail);
    // Two entries of one identifier would each be read as the other.
    if (entry && FindEntry(overlay.entries, entry->identifier) != nullptr) {
      detail = kDetailEntryBroken;
      entry.reset();
    }
    if (!entry) {
      return {.detail = detail};
    }
    overlay.entries.push_back(std::move(*entry));
  }
  return {.overlay = std::move(overlay)};
}

std::optional<std::string> SerializeOverlay(const SoftwareOverlay &overlay) {
  if (overlay.entries.size() > kSoftwareEntriesMax || overlay.removed.size() > kSoftwareRemovedMax) {
    return std::nullopt;
  }
  std::string text;
  const json::TextRoom room{.start = kFileRoomStart, .most = kSoftwareFileBytesMax, .indent = kFileIndent};
  const bool written = json::WriteGrowingText(text, room, [&overlay](json::Writer &writer) {
    writer.BeginObject();
    writer.Key(kKeyVersion);
    writer.Integer(kSoftwareFileVersion);
    writer.Key(kKeyEntries);
    writer.BeginArray();
    for (const SoftwareEntry &entry : overlay.entries) {
      WriteStored(writer, entry);
    }
    writer.EndArray();
    writer.Key(kKeyRemoved);
    writer.BeginArray();
    for (const std::string &identifier : overlay.removed) {
      writer.String(identifier);
    }
    writer.EndArray();
    writer.EndObject();
  });
  if (!written || text.size() + kFileEnd.size() > kSoftwareFileBytesMax) {
    return std::nullopt;
  }
  text += kFileEnd;
  return text;
}

std::vector<ListedSoftware> MergedSoftware(const SoftwareOverlay &overlay) {
  const std::vector<SoftwareEntry> shipped = ShippedSoftware();
  std::vector<ListedSoftware> merged;
  for (const SoftwareEntry &entry : shipped) {
    if (Holds(overlay.removed, entry.identifier)) {
      continue;
    }
    const SoftwareEntry *changed = FindEntry(overlay.entries, entry.identifier);
    merged.push_back(changed != nullptr ? ListedSoftware{.entry = *changed, .origin = SoftwareOrigin::kChanged} : ListedSoftware{.entry = entry, .origin = SoftwareOrigin::kShipped});
  }
  for (const SoftwareEntry &entry : overlay.entries) {
    if (FindEntry(shipped, entry.identifier) == nullptr) {
      merged.push_back({.entry = entry, .origin = SoftwareOrigin::kAdded});
    }
  }
  return merged;
}

const SoftwareEntry *FindListedSoftware(std::span<const ListedSoftware> listed, std::string_view identifier) {
  const auto found = std::ranges::find_if(listed, [identifier](const ListedSoftware &item) { return item.entry.identifier == identifier; });
  return found == listed.end() ? nullptr : &found->entry;
}

std::vector<SoftwareEntry> RemovedSoftware(const SoftwareOverlay &overlay) {
  std::vector<SoftwareEntry> removed = ShippedSoftware();
  std::erase_if(removed, [&overlay](const SoftwareEntry &entry) { return !Holds(overlay.removed, entry.identifier); });
  return removed;
}

SoftwareChange SaveSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &values, const std::optional<json::Value> &replacing) {
  const std::span<const std::string_view> posted = std::span<const std::string_view>{kSoftwareFieldNames}.subspan(1);
  if (!values || !values->OnlyMembers(posted) || values->Size() != posted.size()) {
    return Refused(kReasonSoftwareNotAnEntry);
  }
  const std::vector<ListedSoftware> listed = MergedSoftware(overlay);
  const bool adds = !replacing || replacing->GetKind() == json::Kind::kNull;
  const std::optional<std::string> replaced = adds ? std::nullopt : json::TextOf(replacing);
  if (!adds && (!replaced || FindListedSoftware(listed, *replaced) == nullptr)) {
    return Refused(kReasonSoftwareNoSuch);
  }

  ReadSoftware read = ReadSoftwareFields(*values, {});
  read.entry.name = std::string{TrimmedText(read.entry.name, kAsciiBlanks)};
  read.entry.identifier = replaced ? *replaced : IdentifierFrom(read.entry.name);
  SoftwareFields wrong = SoftwareProblems(read.entry, read.unread);
  // The identifier follows from the name, so a name that makes none is what is wrong.
  if (wrong.test(IndexOf(SoftwareField::kIdentifier))) {
    wrong.reset(IndexOf(SoftwareField::kIdentifier));
    wrong.set(IndexOf(SoftwareField::kName));
  }
  if (wrong.any()) {
    return {.reason = kReasonSoftwareRefused, .fields = wrong};
  }
  const std::string &identifier = read.entry.identifier;
  if (adds && (FindListedSoftware(listed, identifier) != nullptr || Holds(overlay.removed, identifier))) {
    return {.reason = kReasonSoftwareNameTaken, .name = read.entry.name};
  }

  // An edited entry keeps its place in the file; a new one goes at the end.
  const auto kept = std::ranges::find(overlay.entries, identifier, &SoftwareEntry::identifier);
  const auto place = static_cast<std::size_t>(kept - overlay.entries.begin());
  SoftwareOverlay next{.entries = Without(overlay.entries, identifier), .removed = overlay.removed};
  const std::vector<SoftwareEntry> shipped = ShippedSoftware();
  const SoftwareEntry *original = FindEntry(shipped, identifier);
  // A shipped entry saved as it was shipped needs nothing in the file.
  if (original == nullptr || *original != read.entry) {
    next.entries.insert(next.entries.begin() + static_cast<std::ptrdiff_t>(place), read.entry);
  }
  return {.done = true, .reason = kReasonSoftwareKept, .name = read.entry.name, .overlay = std::move(next)};
}

SoftwareChange RemoveSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &identifier) {
  const std::optional<std::string> asked = json::TextOf(identifier);
  if (!asked) {
    return Refused(kReasonSoftwareNoSuch);
  }
  const std::vector<ListedSoftware> listed = MergedSoftware(overlay);
  const SoftwareEntry *found = FindListedSoftware(listed, *asked);
  if (found == nullptr) {
    return Refused(kReasonSoftwareNoSuch);
  }
  SoftwareOverlay next{.entries = Without(overlay.entries, *asked), .removed = overlay.removed};
  // A shipped entry is written down as removed, because the shipped list cannot change; one added here is gone for good.
  if (FindEntry(ShippedSoftware(), *asked) != nullptr) {
    next.removed.push_back(*asked);
  }
  return {.done = true, .reason = kReasonSoftwareRemoved, .name = found->name, .overlay = std::move(next)};
}

SoftwareChange RestoreSoftware(const SoftwareOverlay &overlay, const std::optional<json::Value> &identifier) {
  const std::optional<std::string> asked = json::TextOf(identifier);
  if (!asked) {
    return Refused(kReasonSoftwareNotShipped);
  }
  const std::vector<SoftwareEntry> shipped = ShippedSoftware();
  const SoftwareEntry *original = FindEntry(shipped, *asked);
  if (original == nullptr) {
    return Refused(kReasonSoftwareNotShipped);
  }
  SoftwareOverlay next{.entries = Without(overlay.entries, *asked), .removed = overlay.removed};
  std::erase(next.removed, *asked);
  return {.done = true, .reason = kReasonSoftwareRestored, .name = original->name, .overlay = std::move(next)};
}

}  // namespace prvsly::admin
