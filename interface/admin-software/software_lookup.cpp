/**
 * @file software_lookup.cpp
 * @brief Filling in a software entry from an archive.org address (`software_lookup.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/software_lookup.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"
#include "core/text/base64.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-fetch/web_address.hpp"
#include "interface/admin-frame/answer.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-fetch/archive_hosts.hpp"
#include "interface/admin-software/plain_text.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <utility>

namespace prvsly::admin {

namespace {

using fetch::FetchOutcome;
using fetch::FetchResult;
using json::Kind;
using json::Value;

/// What `str.strip()` leaves out around an address that a sent address can hold: the ASCII white space and the four separators U+001C to U+001F.
constexpr std::string_view kAddressBlanks = " \t\n\v\f\r\x1C\x1D\x1E\x1F";

/// The hosts whose addresses the lookup reads, as the Python admin's `ArchiveOrg.handles()` names them.
constexpr std::array<std::string_view, 2> kLookupHosts{"archive.org", "www.archive.org"};

/// What parts the steps of an address's path.
constexpr char kStepSeparator = '/';

/// What parts a file's name from its suffix.
constexpr char kSuffixSeparator = '.';

/// The fewest steps an address of an item has: `3`, the empty one before the first `/`, `details` or `download`, and the item.
constexpr std::size_t kItemStepsMin = 3;

/// The place of `details` or `download` among the steps: `1`.
constexpr std::size_t kKindStep = 1;

/// The place of the item among the steps: `2`.
constexpr std::size_t kItemStep = 2;

/// The member of the metadata that lists an item's files.
constexpr std::string_view kMetadataFiles = "files";

/// The member of the metadata that holds what archive.org says about the item itself.
constexpr std::string_view kMetadataAbout = "metadata";

/// The member of `metadata` that holds the item's description, as HTML.
constexpr std::string_view kMetadataDescription = "description";

/// The member of a file that holds its name.
constexpr std::string_view kFileName = "name";

/// The member of a file that holds where it comes from.
constexpr std::string_view kFileSource = "source";

/// The member of a file that holds what kind of file archive.org takes it for.
constexpr std::string_view kFileFormat = "format";

/// The member of a file that holds what it weighs, a string of digits.
constexpr std::string_view kFileSize = "size";

/// The member of a file that holds its SHA-1.
constexpr std::string_view kFileSha1 = "sha1";

/// The member of a derived file that names the file it was made of.
constexpr std::string_view kFileOriginal = "original";

/// The `source` of a file somebody put into the item, rather than one archive.org made.
constexpr std::string_view kSourceOriginal = "original";

/// The formats of the files archive.org keeps about an item rather than in it, as the Python admin's `NOT_CONTENT`.
constexpr std::array<std::string_view, 4> kNotContent{"Metadata", "Archive BitTorrent", "Item Tile", "JPEG Thumb"};

/// The formats a cover can be, as the Python admin's `PICTURES`.
constexpr std::array<std::string_view, 3> kPictureFormats{"JPEG", "PNG", "GIF"};

/// The format of the thumbnail archive.org makes of a picture.
constexpr std::string_view kThumbnailFormat = "JPEG Thumb";

/// The format archive.org gives a disk image, whatever its size.
constexpr std::string_view kDiscFormat = "ISO Image";

/// The suffixes of a CD image, whatever archive.org calls the file, as the Python admin's `DISC_SUFFIXES`.
constexpr std::array<std::string_view, 3> kDiscSuffixes{".iso", ".cdr", ".toast"};

/// What a picture's name holds where it is surely the cover.
constexpr std::array<std::string_view, 2> kCoverWords{"front", "cover"};

/// What a picture's name holds where it is likely the cover: the folio of a CD.
constexpr std::string_view kFolioWord = "folio";

/// How surely a picture is the cover, the surest first: its name says front or cover.
constexpr int kRankCover = 0;

/// Its name says folio.
constexpr int kRankFolio = 1;

/// Its name says neither.
constexpr int kRankOther = 2;

/// What a thumbnail's `data:` address starts with.
constexpr std::string_view kDataPrefix = "data:";

/// What stands between a `data:` address's type and its bytes.
constexpr std::string_view kDataBase64 = ";base64,";

/// The member of `lookup.found` that holds the fields.
constexpr std::string_view kKeyFields = "fields";

/// The member of `lookup.found` that holds the thumbnail as a `data:` address.
constexpr std::string_view kKeyPicture = "picture";

/// The member of `lookup.found` that holds the item's page.
constexpr std::string_view kKeyPage = "page";

/// The member of `lookup.choose` that lists the files.
constexpr std::string_view kKeyFiles = "files";

/// The member of `lookup.no-adapter` that names the host.
constexpr std::string_view kKeyHost = "host";

/// The member of `lookup.no-such-item` and `lookup.nothing-to-offer` that names the item.
constexpr std::string_view kKeyItem = "item";

/// The member of `lookup.no-such-file` that names the file.
constexpr std::string_view kKeyFile = "file";

/// The member of `lookup.unreachable` that says why.
constexpr std::string_view kKeyDetail = "detail";

/// Why archive.org could not be asked: the Pi's network is down or its clock unset.
constexpr std::string_view kDetailNotReady = "the network is not ready";

/// Why archive.org could not be asked: a redirect led off its hosts, or a host resolved to an address that is not public.
constexpr std::string_view kDetailNotAllowed = "a redirect led off archive.org";

/// Why archive.org could not be asked: more redirects than `fetch::kRedirectsMax`.
constexpr std::string_view kDetailRedirectLoop = "too many redirects";

/// Why archive.org could not be asked: no address, no connection, no valid certificate, or silence.
constexpr std::string_view kDetailUnreachable = "archive.org could not be reached";

/// What an error status is told as, before the status, as urllib's `HTTPError` says it.
constexpr std::string_view kDetailStatusPrefix = "HTTP Error ";

/** @brief A sink that keeps a whole body in memory; `FetchRequest::most_bytes` bounds it. */
class KeptBody final : public fetch::BodySink {
public:
  bool Take(std::span<const std::uint8_t> piece) override {
    bytes.insert(bytes.end(), piece.begin(), piece.end());
    return true;
  }

  std::vector<std::uint8_t> bytes{};  ///< The body so far; empty at the start.
};

/** @brief One fetch from the archive and its body. */
struct Fetched {
  FetchResult result{};               ///< How it ended; `kDone` by default.
  std::vector<std::uint8_t> body{};   ///< Its body; empty by default.
};

/**
 * @brief Fetches an address on the archive's hosts.
 * @param transport The board's DNS and TLS.
 * @param address The https address.
 * @param most_bytes The most bytes the body may have.
 * @return How it ended and the body.
 */
Fetched FetchFromArchive(fetch::Transport &transport, std::string_view address, std::uint64_t most_bytes) {
  KeptBody sink;
  const fetch::FetchRequest request{
      .address = address, .hosts = fetch::kArchiveHosts, .accept = kLookupAccept, .most_bytes = most_bytes, .silence_seconds = kLookupSilenceSeconds};
  Fetched fetched{.result = fetch::Fetch(transport, request, sink)};
  fetched.body = std::move(sink.bytes);
  return fetched;
}

/**
 * @brief A refusal with a reason alone.
 * @param reason One of the `kReasonLookup...` reasons.
 * @return The result.
 */
LookupResult Refused(std::string_view reason) { return LookupResult{.reason = reason}; }

/**
 * @brief A refusal with a reason and the value it carries.
 * @param reason One of the `kReasonLookup...` reasons.
 * @param key The member the value is written as.
 * @param value Its text.
 * @return The result.
 */
LookupResult Refused(std::string_view reason, std::string_view key, std::string value) {
  return LookupResult{.reason = reason, .value_key = key, .value = std::move(value)};
}

/**
 * @brief What a failed fetch of the metadata is told as.
 * @param result How the fetch ended, any outcome but `kDone`.
 * @return `lookup.unreadable` for an answer that is too long or no HTTP; `lookup.unreachable` with a `detail` for the rest.
 */
LookupResult FetchRefused(const FetchResult &result) {
  switch (result.outcome) {
    case FetchOutcome::kTooLong:
    case FetchOutcome::kUnreadable:
    case FetchOutcome::kStopped:
      return Refused(kReasonLookupUnreadable);
    case FetchOutcome::kStatus:
      return Refused(kReasonLookupUnreachable, kKeyDetail, std::string{kDetailStatusPrefix} + std::to_string(result.status));
    case FetchOutcome::kNotReady:
      return Refused(kReasonLookupUnreachable, kKeyDetail, std::string{kDetailNotReady});
    case FetchOutcome::kNotAllowed:
      return Refused(kReasonLookupUnreachable, kKeyDetail, std::string{kDetailNotAllowed});
    case FetchOutcome::kRedirectLoop:
      return Refused(kReasonLookupUnreachable, kKeyDetail, std::string{kDetailRedirectLoop});
    case FetchOutcome::kDone:
    case FetchOutcome::kUnreachable:
      break;
  }
  return Refused(kReasonLookupUnreachable, kKeyDetail, std::string{kDetailUnreachable});
}

/**
 * @brief Whether a value is a string with exactly this text.
 * @param member A member's value; none where it is not there.
 * @param text The text.
 * @return `true` where @p member is the string @p text.
 */
bool TextIs(const std::optional<Value> &member, std::string_view text) {
  const std::optional<std::string> member_text = json::TextOf(member);
  return member_text.has_value() && *member_text == text;
}

/**
 * @brief Whether a value is a string among some texts.
 * @param member A member's value; none where it is not there.
 * @param texts The texts.
 * @return `true` where @p member is a string and one of @p texts.
 */
bool TextAmong(const std::optional<Value> &member, std::span<const std::string_view> texts) {
  const std::optional<std::string> member_text = json::TextOf(member);
  return member_text.has_value() && std::ranges::find(texts, *member_text) != texts.end();
}

/**
 * @brief The elements of an array.
 * @param array Any value.
 * @return Each element in order; none for a value that is no array.
 */
std::vector<Value> ElementsOf(const Value &array) {
  std::vector<Value> elements{};
  for (std::size_t position = 0; position < array.Size(); ++position) {
    if (const std::optional<Value> element = array.At(position)) {
      elements.push_back(*element);
    }
  }
  return elements;
}

/** @brief A file of an item worth having, and its name. */
struct OfferedFile {
  Value file;        ///< The file as the item lists it.
  std::string name;  ///< Its `name`.
};

/**
 * @brief A file of an item, where it is one somebody came for rather than archive.org's own record of it, as the Python admin's `_worth_having()`.
 * @param file Any value of the item's `files`.
 * @return The file and its name for an object with a string `name`, `source` `original`, and a `format` that is none of `kNotContent`; none for any other.
 */
std::optional<OfferedFile> WorthHaving(const Value &file) {
  if (file.GetKind() != Kind::kObject || !TextIs(file.Member(kFileSource), kSourceOriginal) || TextAmong(file.Member(kFileFormat), kNotContent)) {
    return std::nullopt;
  }
  std::optional<std::string> name = json::TextOf(file.Member(kFileName));
  if (!name) {
    return std::nullopt;
  }
  return OfferedFile{.file = file, .name = std::move(*name)};
}

/**
 * @brief A size archive.org states, as the Python admin's `_size()`.
 * @param value The file's `size`, a string of digits or a whole number.
 * @return The size where it is from `1` to `kSoftwareBytesMax`; none for anything else.
 */
std::optional<std::int64_t> SizeOf(const std::optional<Value> &value) {
  if (!value) {
    return std::nullopt;
  }
  std::optional<std::int64_t> size = value->Integer();
  if (const std::optional<std::string> digits = json::TextOf(value)) {
    // An unsigned reading takes no sign, and a number past 64 bits is past the limit as well.
    const std::optional<std::uint64_t> number = WholeNumber<std::uint64_t>(*digits);
    size = number && *number <= static_cast<std::uint64_t>(kSoftwareBytesMax) ? std::optional<std::int64_t>{static_cast<std::int64_t>(*number)} : std::nullopt;
  }
  if (size && *size > 0 && *size <= kSoftwareBytesMax) {
    return size;
  }
  return std::nullopt;
}

/**
 * @brief Whether a file is a CD image, as the Python admin's `_kind()`.
 * @param file A file worth having.
 * @param name Its name.
 * @return `kKindDisc` where its name ends in one of `kDiscSuffixes` or its format is `kDiscFormat`, and it weighs more than `kLargestFloppyBytes`; `kKindFile` otherwise.
 */
std::string_view KindOf(const Value &file, std::string_view name) {
  const std::int64_t size = SizeOf(file.Member(kFileSize)).value_or(0);
  const bool looks_like_a_disc =
      std::ranges::any_of(kDiscSuffixes, [name](std::string_view suffix) { return EndsAnyCase(name, suffix); }) || TextIs(file.Member(kFileFormat), kDiscFormat);
  return looks_like_a_disc && size > kLargestFloppyBytes ? kKindDisc : kKindFile;
}

/**
 * @brief Where a file of an item is downloaded from, as the Python admin's `_address()`.
 * @param item The item's identifier.
 * @param name The file's name.
 * @return `kArchiveDownloadPrefix`, the item, `/`, and the name percent-encoded with `/` kept.
 */
std::string DownloadAddress(std::string_view item, std::string_view name) {
  return std::string{kArchiveDownloadPrefix} + std::string{item} + kStepSeparator + http::PercentEncoded(name);
}

/**
 * @brief How surely a picture is the cover, as the Python admin's `_rank()`.
 * @param name The picture's name.
 * @return `kRankCover`, `kRankFolio` or `kRankOther`.
 */
int RankOf(std::string_view name) {
  if (std::ranges::any_of(kCoverWords, [name](std::string_view word) { return ContainsAnyCase(name, word); })) {
    return kRankCover;
  }
  return ContainsAnyCase(name, kFolioWord) ? kRankFolio : kRankOther;
}

/** @brief The thumbnail of an item's cover: where it is and the picture. */
struct Cover {
  std::string address{};  ///< Where the thumbnail is; empty by default.
  std::string picture{};  ///< The picture as a `data:` address; empty by default.
};

/**
 * @brief The thumbnail of the item's cover, where it has one, as the Python admin's `_cover()`.
 *
 * The picture whose name says front or cover is the cover, otherwise one that
 * says folio, otherwise the first; its thumbnail is the one archive.org made
 * of it. A thumbnail that cannot be had, is larger than `kLargestCoverBytes`
 * or is no picture is no cover.
 *
 * @param transport The board's DNS and TLS.
 * @param item The item's identifier.
 * @param files The item's `files`.
 * @return The cover; none where there is none.
 */
std::optional<Cover> CoverOf(fetch::Transport &transport, std::string_view item, const Value &files) {
  std::optional<std::string> chosen{};
  int chosen_rank = kRankOther + 1;
  const std::vector<Value> elements = ElementsOf(files);
  for (const Value &element : elements) {
    std::optional<OfferedFile> offered = WorthHaving(element);
    if (!offered || !TextAmong(offered->file.Member(kFileFormat), kPictureFormats)) {
      continue;
    }
    const int rank = RankOf(offered->name);
    if (rank < chosen_rank) {
      chosen_rank = rank;
      chosen = std::move(offered->name);
    }
  }
  if (!chosen) {
    return std::nullopt;
  }
  std::optional<std::string> thumbnail{};
  for (const Value &element : elements) {
    if (element.GetKind() == Kind::kObject && TextIs(element.Member(kFileFormat), kThumbnailFormat) && TextIs(element.Member(kFileOriginal), *chosen)) {
      thumbnail = json::TextOf(element.Member(kFileName));
      break;
    }
  }
  if (!thumbnail) {
    return std::nullopt;
  }
  std::string address = DownloadAddress(item, *thumbnail);
  const Fetched fetched = FetchFromArchive(transport, address, kLargestCoverBytes);
  if (fetched.result.outcome != FetchOutcome::kDone) {
    return std::nullopt;
  }
  const std::optional<std::string_view> kind = CoverKind(fetched.body);
  if (!kind) {
    return std::nullopt;
  }
  return Cover{.address = std::move(address), .picture = std::string{kDataPrefix} + std::string{*kind} + std::string{kDataBase64} + Base64Encoded(fetched.body)};
}

/**
 * @brief The entry's fields for one file, each one only where it passes its rule, as the Python admin's `_fields()`.
 * @param item The item's identifier.
 * @param offered The file, worth having, and its name.
 * @param about The item's `metadata`; none where it is not there.
 * @return The fields, without a cover.
 */
LookupFields FieldsOf(std::string_view item, const OfferedFile &offered, const std::optional<Value> &about) {
  const std::string &name = offered.name;
  const DigestAlgorithm &sha1 = kDigestAlgorithms.front();
  LookupFields fields{.name = EntryNameOf(name),
                      .address = DownloadAddress(item, name),
                      .kind = KindOf(offered.file, name),
                      .algorithm = sha1.name,
                      .size = SizeOf(offered.file.Member(kFileSize))};
  if (std::optional<std::string> digest = json::TextOf(offered.file.Member(kFileSha1)); digest && IsLowerHex(*digest, sha1.digits)) {
    fields.digest = std::move(digest);
  }
  if (about && about->GetKind() == Kind::kObject) {
    if (const std::optional<std::string> description = json::TextOf(about->Member(kMetadataDescription))) {
      fields.description = PlainText(*description, kDescriptionCodePointsMax);
    }
  }
  return fields;
}

/**
 * @brief The steps of an address's path, each one percent-decoded, as the Python admin's `[unquote(step) for step in path.split("/")]`.
 * @param path The path, from its first `/`, or empty.
 * @return The steps; one empty step for an empty path.
 */
std::vector<std::string> StepsOf(std::string_view path) {
  std::vector<std::string> steps{};
  std::size_t start = 0;
  while (true) {
    const std::size_t end = path.find(kStepSeparator, start);
    steps.push_back(http::PercentDecoded(path.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start)));
    if (end == std::string_view::npos) {
      return steps;
    }
    start = end + 1;
  }
}

/**
 * @brief What the lookup makes of an item's metadata, as the Python admin's `ArchiveOrg.look_up()` after the read.
 * @param transport The board's DNS and TLS, for the cover.
 * @param item The item's identifier.
 * @param named The file the address names; none for the item alone.
 * @param metadata archive.org's answer.
 * @return What to answer.
 */
LookupResult ReadMetadata(fetch::Transport &transport, const std::string &item, const std::optional<std::string> &named, std::string_view metadata) {
  // About 4 megabytes of nodes, so the table lives on the heap.
  const auto document = std::make_unique<json::DocumentOf<kMetadataNodesMax>>();
  if (!document->Parse(metadata, static_cast<std::size_t>(kLookupAnswerBytesMax))) {
    return Refused(kReasonLookupUnreadable);
  }
  const Value root = document->Root();
  if (root.GetKind() == Kind::kObject && root.Size() == 0) {
    return Refused(kReasonLookupNoSuchItem, kKeyItem, item);
  }
  const std::optional<Value> files = root.Member(kMetadataFiles);
  if (!files || files->GetKind() != Kind::kArray) {
    return Refused(kReasonLookupUnreadable);
  }
  std::vector<OfferedFile> offered{};
  for (const Value &element : ElementsOf(*files)) {
    if (std::optional<OfferedFile> file = WorthHaving(element)) {
      offered.push_back(std::move(*file));
    }
  }
  std::optional<OfferedFile> chosen{};
  if (named) {
    const auto found = std::ranges::find_if(offered, [&named](const OfferedFile &file) { return file.name == *named; });
    if (found == offered.end()) {
      return Refused(kReasonLookupNoSuchFile, kKeyFile, *named);
    }
    chosen = *found;
  } else if (offered.size() == 1) {
    chosen = offered.front();
  } else if (offered.empty()) {
    return Refused(kReasonLookupNothingToOffer, kKeyItem, item);
  } else {
    LookupResult choose{.reason = kReasonLookupChoose};
    for (const OfferedFile &file : offered) {
      choose.files.push_back(
          LookupFile{.name = file.name, .size = SizeOf(file.file.Member(kFileSize)), .kind = KindOf(file.file, file.name), .address = DownloadAddress(item, file.name)});
    }
    return choose;
  }
  LookupResult found{.reason = kReasonLookupFound, .fields = FieldsOf(item, *chosen, root.Member(kMetadataAbout)), .page = std::string{kArchivePagePrefix} + item};
  if (std::optional<Cover> cover = CoverOf(transport, item, *files)) {
    found.fields.cover = std::move(cover->address);
    found.picture = std::move(cover->picture);
  }
  return found;
}

/**
 * @brief Writes the fields of `lookup.found` in the order the Python admin's `_fields()` makes them.
 * @param writer A writer at a value's place.
 * @param fields The fields.
 */
void WriteFields(json::Writer &writer, const LookupFields &fields) {
  writer.BeginObject();
  writer.Key(NameOf(SoftwareField::kName));
  writer.String(fields.name);
  writer.Key(NameOf(SoftwareField::kAddress));
  writer.String(fields.address);
  writer.Key(NameOf(SoftwareField::kKind));
  writer.String(fields.kind);
  writer.Key(NameOf(SoftwareField::kAlgorithm));
  writer.String(fields.algorithm);
  if (fields.size) {
    writer.Key(NameOf(SoftwareField::kSize));
    writer.Integer(*fields.size);
  }
  if (fields.digest) {
    writer.Key(NameOf(SoftwareField::kDigest));
    writer.String(*fields.digest);
  }
  if (fields.description) {
    writer.Key(NameOf(SoftwareField::kDescription));
    writer.String(*fields.description);
  }
  if (fields.cover) {
    writer.Key(NameOf(SoftwareField::kCover));
    writer.String(*fields.cover);
  }
  writer.EndObject();
}

/**
 * @brief Writes the files of `lookup.choose`, each as the Python admin's `_offer()`.
 * @param writer A writer at a value's place.
 * @param files The files.
 */
void WriteFiles(json::Writer &writer, std::span<const LookupFile> files) {
  writer.BeginArray();
  for (const LookupFile &file : files) {
    writer.BeginObject();
    writer.Key(NameOf(SoftwareField::kName));
    writer.String(file.name);
    writer.Key(NameOf(SoftwareField::kSize));
    if (file.size) {
      writer.Integer(*file.size);
    } else {
      writer.Null();
    }
    writer.Key(NameOf(SoftwareField::kKind));
    writer.String(file.kind);
    writer.Key(NameOf(SoftwareField::kAddress));
    writer.String(file.address);
    writer.EndObject();
  }
  writer.EndArray();
}

}  // namespace

bool LookupFound(const LookupResult &result) { return result.reason == kReasonLookupFound || result.reason == kReasonLookupChoose; }

std::string EntryNameOf(std::string_view file_name) {
  std::string_view stem = file_name.substr(file_name.rfind(kStepSeparator) + 1);
  if (const std::size_t dot = stem.rfind(kSuffixSeparator); dot != std::string_view::npos) {
    stem = stem.substr(0, dot);
  }
  std::string spaced{stem};
  std::ranges::replace(spaced, '_', ' ');
  return std::string{FirstCodePoints(CollapsedSpaces(spaced), kNameCodePointsMax)};
}

LookupResult LookUpSoftware(fetch::Transport &transport, const std::optional<std::string> &address) {
  if (!address || address->size() > kAddressBytesMax) {
    return Refused(kReasonLookupNotAnAddress);
  }
  const std::optional<fetch::WebAddress> parts = fetch::ReadWebAddress(TrimmedText(*address, kAddressBlanks));
  if (!parts) {
    return Refused(kReasonLookupNotAnAddress);
  }
  if (std::ranges::find(kLookupHosts, parts->host) == kLookupHosts.end()) {
    return Refused(kReasonLookupNoAdapter, kKeyHost, parts->host);
  }
  const std::vector<std::string> all_steps = StepsOf(parts->path);
  const std::span<const std::string> steps{all_steps};
  if (steps.size() < kItemStepsMin) {
    return Refused(kReasonLookupNotAnItem);
  }
  const std::string &kind = At(steps, kKindStep);
  const std::string &item = At(steps, kItemStep);
  if ((kind != kArchiveDetailsStep && kind != kArchiveDownloadStep) || !IsArchiveItem(item)) {
    return Refused(kReasonLookupNotAnItem);
  }
  std::string joined{};
  bool first_step = true;
  for (const std::string &step : steps.subspan(kItemStep + 1)) {
    if (!first_step) {
      joined += kStepSeparator;
    }
    joined += step;
    first_step = false;
  }
  const std::optional<std::string> named = joined.empty() ? std::nullopt : std::optional<std::string>{std::move(joined)};

  const Fetched metadata = FetchFromArchive(transport, std::string{kArchiveMetadataPrefix} + item, kLookupAnswerBytesMax);
  if (metadata.result.outcome != FetchOutcome::kDone) {
    return FetchRefused(metadata.result);
  }
  return ReadMetadata(transport, item, named, std::string{metadata.body.begin(), metadata.body.end()});
}

void WriteLookupAnswer(json::Writer &writer, const LookupResult &result) {
  writer.BeginObject();
  writer.Key(admin::kAnswerKeyOk);
  writer.Bool(LookupFound(result));
  writer.Key(admin::kAnswerKeyReason);
  writer.String(result.reason);
  if (result.reason == kReasonLookupFound) {
    writer.Key(kKeyFields);
    WriteFields(writer, result.fields);
    if (!result.picture.empty()) {
      writer.Key(kKeyPicture);
      writer.String(result.picture);
    }
    writer.Key(kKeyPage);
    writer.String(result.page);
  } else if (result.reason == kReasonLookupChoose) {
    writer.Key(kKeyFiles);
    WriteFiles(writer, result.files);
  } else if (!result.value_key.empty()) {
    writer.Key(result.value_key);
    writer.String(result.value);
  }
  writer.EndObject();
}

}  // namespace prvsly::admin
