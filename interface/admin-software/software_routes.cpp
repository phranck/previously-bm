/**
 * @file software_routes.cpp
 * @brief The routes of the software catalog: see `software_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/software_routes.hpp"

#include "core/memory/span_at.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/query.hpp"
#include "interface/admin-json/json_text.hpp"
#include "interface/admin-json/json_values.hpp"
#include "interface/admin-software/software_covers.hpp"
#include "interface/admin-software/software_reasons.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace prvsly::admin {

namespace {

constexpr std::string_view kPathSoftware = "/api/software";          ///< `GET`: the catalog; `POST`: adds or writes over an entry.
constexpr std::string_view kPathRemove = "/api/software/remove";     ///< `POST`: takes an entry out.
constexpr std::string_view kPathRestore = "/api/software/restore";   ///< `POST`: brings a shipped entry back.
constexpr std::string_view kPathLookup = "/api/software/lookup";     ///< `POST`: fills in an entry from an address.
constexpr std::string_view kPathDownload = "/api/software/download"; ///< `POST`: starts downloading an entry's image.

/// What the log line about a lookup names as its host: `"archive.org"`, the only host a lookup asks.
constexpr std::string_view kLookupLogHost = "archive.org";

/// What an empty request body reads as: an object with no members, as the Python admin's `_sent()` answers `{}` for it.
constexpr std::string_view kEmptyObject = "{}";

// The members of the requests and answers, the Python admin's names (`answers.d.ts`).
constexpr std::string_view kKeyEntry = "entry";            ///< In a request: the entry's fields to save, or the identifier to remove or bring back.
constexpr std::string_view kKeyReplacing = "replacing";    ///< In a request to save: the identifier of the entry written over, or none to add one.
constexpr std::string_view kKeyName = "name";              ///< The name a reason carries, and a group's or a system's name.
constexpr std::string_view kKeyFields = "fields";          ///< The fields `software.refused` names.
constexpr std::string_view kKeyAsked = "asked";            ///< What a request named, handed back.
constexpr std::string_view kKeyDetail = "detail";          ///< Why the file could not be read or written.
constexpr std::string_view kKeyBooted = "booted";          ///< The system the machine boots, or `null`.
constexpr std::string_view kKeyGroups = "groups";          ///< Every group with the name of its folder.
constexpr std::string_view kKeySystems = "systems";        ///< Every system an entry can name.
constexpr std::string_view kKeyIdentifier = "identifier";  ///< A group's or a system's identifier.
constexpr std::string_view kKeyEntries = "entries";        ///< The catalog as the machine lists it.
constexpr std::string_view kKeyRemoved = "removed";        ///< The shipped entries removed here.
constexpr std::string_view kKeyOrigin = "origin";          ///< How a listed entry came to be there.
constexpr std::string_view kKeyDownloaded = "downloaded";  ///< Whether a listed entry's image is in the Discs folder.
constexpr std::string_view kKeyDownload = "download";      ///< What the download running or last run is doing, or `null`.
constexpr std::string_view kKeyRoom = "room";              ///< The free bytes where images land, or `null`.
constexpr std::string_view kKeyAddress = "address";        ///< In a lookup: the address to read.
constexpr std::string_view kKeyDisc = "disc";              ///< In the tree: where an entry's downloaded image stands, or `null`.

/// What `origin` says for each `SoftwareOrigin`, in its order: `shipped`, `changed`, `added`.
constexpr std::array<std::string_view, 3> kOriginNames{"shipped", "changed", "added"};

// The Software folder, as the Python admin's `files._software_folder()` and `files._software()` write it.
constexpr std::string_view kSoftwareName = "Software";   ///< The folder's name.
constexpr std::string_view kSoftwarePath = "/Software";  ///< Its path, Python's `SOFTWARE`.
constexpr std::string_view kFolderIcon = "folder";       ///< Its icon and its groups', Python's `FOLDER_ICON`.
constexpr std::string_view kDiscIcon = "cdrom";          ///< The icon of a CD image, Python's `DISC_ICON`.
constexpr std::string_view kFileIcon = "defaultIcon";    ///< The icon of any other file, Python's `OTHER_FILE_ICON`.
constexpr std::string_view kKindSoftware = "software";   ///< An entry's `kind` in the tree.
constexpr std::string_view kKeyId = "id";                ///< An entry's identifier in the tree.
constexpr std::string_view kKeyBytes = "bytes";          ///< What it weighs.
constexpr std::string_view kKeyPackage = "package";      ///< The whole entry, as the browser reads it.
constexpr char kPathStep = '/';                          ///< Between the steps of a path in the tree.

/** @brief What a change answers, beside the catalog. */
struct Said {
  bool done = false;                     ///< Whether it went through; `false` by default.
  std::string_view reason{};             ///< Its reason; empty by default.
  std::string name{};                    ///< The `name` the reason carries; empty by default.
  SoftwareFields fields{};               ///< The `fields` of `software.refused`; none by default.
  std::optional<json::Value> asked{};    ///< What the request named, for `software.no-such` and `software.not-shipped`; none by default, which is echoed as `null`.
  std::string_view detail{};             ///< The `detail` of `software.not-readable` and `software.could-not-write`; empty by default.
};

/**
 * @brief Writes the values a reason carries, as `answers.d.ts` names them.
 * @param body The answer's object, open.
 * @param said What the change answers.
 */
void WriteSaid(json::Writer &body, const Said &said) {
  const std::string_view reason = said.reason;
  if (reason == kReasonSoftwareKept || reason == kReasonSoftwareRemoved || reason == kReasonSoftwareRestored || reason == kReasonSoftwareNameTaken) {
    body.Key(kKeyName);
    body.String(said.name);
  } else if (reason == kReasonSoftwareRefused) {
    body.Key(kKeyFields);
    body.BeginArray();
    for (std::size_t field = 0; field < kSoftwareFieldCount; ++field) {
      if (said.fields.test(field)) {
        body.String(At(std::span<const std::string_view>{kSoftwareFieldNames}, field));
      }
    }
    body.EndArray();
  } else if (reason == kReasonSoftwareNoSuch || reason == kReasonSoftwareNotShipped) {
    body.Key(kKeyAsked);
    json::WriteEchoed(body, said.asked);
  } else if (reason == kReasonSoftwareNotReadable || reason == kReasonSoftwareCouldNotWrite) {
    body.Key(kKeyDetail);
    body.String(said.detail);
  }
}

/**
 * @brief Writes a count of bytes that may be unknown.
 * @param writer A writer at a value's place.
 * @param bytes The count; none writes `null`.
 */
void WriteBytesOrNull(json::Writer &writer, std::optional<std::uint64_t> bytes) {
  if (bytes) {
    writer.Integer(static_cast<std::int64_t>(*bytes));
  } else {
    writer.Null();
  }
}

/**
 * @brief Writes one entry of the Software folder, as the Python admin's `files._software()`.
 * @param writer A writer at a value's place.
 * @param entry The entry.
 * @param folder The path of its group's folder.
 * @param downloaded Whether the entry's image is in the Discs folder, which `disc` then names.
 */
void WriteTreeEntry(json::Writer &writer, const SoftwareEntry &entry, std::string_view folder, bool downloaded) {
  writer.BeginObject();
  writer.Key(kKeyId);
  writer.String(entry.identifier);
  writer.Key(kTreeKeyName);
  writer.String(entry.name);
  writer.Key(kTreeKeyIcon);
  writer.String(entry.kind == kKindDisc ? kDiscIcon : kFileIcon);
  writer.Key(kTreeKeyPath);
  writer.String(std::string{folder} + kPathStep + entry.identifier);
  writer.Key(kTreeKeyKind);
  writer.String(kKindSoftware);
  writer.Key(kKeyBytes);
  writer.Integer(entry.size);
  writer.Key(kKeyPackage);
  WriteDescribed(writer, entry);
  writer.Key(kKeyDisc);
  if (downloaded) {
    writer.String(std::string{kDiscsTreePrefix} + DiscImageName(entry.identifier));
  } else {
    writer.Null();
  }
  writer.EndObject();
}

}  // namespace

RouteAccess SoftwareRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool read = method == http::Method::kGet && (path == kPathSoftware || path == kCoverRoute);
  const bool change = method == http::Method::kPost &&
                      (path == kPathSoftware || path == kPathRemove || path == kPathRestore || path == kPathLookup || path == kPathDownload);
  return read || change ? RouteAccess::kSession : RouteAccess::kNone;
}

void SoftwareRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  if (request.head->method == http::Method::kGet && path == kCoverRoute) {
    AnswerCover(request.head->query, answer);
    return;
  }
  json::Document document;
  if (request.head->method == http::Method::kPost &&
      (!document.Parse(request.body.empty() ? kEmptyObject : request.body) || document.Root().GetKind() != json::Kind::kObject)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  if (request.head->method == http::Method::kPost && path == kPathLookup) {
    AnswerLookup(document.Root(), answer);
    return;
  }
  if (request.head->method == http::Method::kPost && path == kPathDownload) {
    AnswerDownload(document.Root(), answer);
    return;
  }
  if (request.head->method == http::Method::kPost) {
    AnswerChange(path, document.Root(), answer);
    return;
  }
  BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  const StoredOverlay stored = ReadOverlay();
  const SoftwareOverlay overlay = stored.overlay.value_or(SoftwareOverlay{});
  const json::TextRoom room{.start = kSoftwareAnswerRoomStart, .most = kSoftwareAnswerRoomMax};
  if (!json::WriteGrowingText(m_Draft, room, [&](json::Writer &body) {
        body.BeginObject();
        WriteListing(body, overlay);
        body.EndObject();
      })) {
    lease->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  SendDraft(*lease, answer);
}

void SoftwareRoutes::WriteFolders(json::Writer &entries) {
  const std::optional<std::string_view> booted = Booted();
  if (!booted) {
    return;
  }
  const StoredOverlay stored = ReadOverlay();
  std::vector<SoftwareEntry> offered;
  for (ListedSoftware &listed : MergedSoftware(stored.overlay.value_or(SoftwareOverlay{}))) {
    if (std::ranges::find(listed.entry.systems, *booted) != listed.entry.systems.end()) {
      offered.push_back(std::move(listed.entry));
    }
  }
  if (offered.empty()) {
    return;
  }
  OpenTreeFolder(entries, {.name = kSoftwareName, .path = kSoftwarePath, .icon = kFolderIcon, .writable = true});
  for (const SoftwareGroup &group : kSoftwareGroups) {
    const auto in_group = [&group](const SoftwareEntry &entry) { return entry.group == group.identifier; };
    if (std::ranges::none_of(offered, in_group)) {
      continue;
    }
    const std::string path = std::string{kSoftwarePath} + kPathStep + std::string{group.folder};
    OpenTreeFolder(entries, {.name = group.folder, .path = path, .icon = kFolderIcon, .writable = true});
    for (const SoftwareEntry &entry : offered) {
      if (in_group(entry)) {
        WriteTreeEntry(entries, entry, path, m_Downloads.Downloaded(entry));
      }
    }
    CloseTreeFolder(entries);
  }
  CloseTreeFolder(entries);
}

SoftwareRoutes::StoredOverlay SoftwareRoutes::ReadOverlay() {
  std::string text;
  switch (m_pStore->ReadCatalog(text)) {
    case ReadOutcome::kAbsent:
      return {.overlay = SoftwareOverlay{}, .detail = {}};
    case ReadOutcome::kFailed:
      return {.overlay = std::nullopt, .detail = kDetailCannotRead};
    case ReadOutcome::kFound:
      break;
  }
  ParsedOverlay parsed = ParseOverlay(text);
  return {.overlay = std::move(parsed.overlay), .detail = parsed.detail};
}

std::optional<std::string_view> SoftwareRoutes::Booted() { return m_pSystems != nullptr ? m_pSystems->BootedSystem() : std::nullopt; }

void SoftwareRoutes::AnswerChange(std::string_view path, const json::Value &body, Answer &answer) {
  BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  const StoredOverlay stored = ReadOverlay();
  SoftwareOverlay listed = stored.overlay.value_or(SoftwareOverlay{});
  Said said;
  if (!stored.overlay) {
    said = {.reason = kReasonSoftwareNotReadable, .detail = stored.detail};
  } else {
    const std::optional<json::Value> entry = body.Member(kKeyEntry);
    const std::optional<json::Value> replacing = body.Member(kKeyReplacing);
    SoftwareChange change;
    if (path == kPathSoftware) {
      said.asked = replacing;
      change = SaveSoftware(listed, entry, replacing);
    } else if (path == kPathRemove) {
      said.asked = entry;
      change = RemoveSoftware(listed, entry);
    } else {
      said.asked = entry;
      change = RestoreSoftware(listed, entry);
    }
    said.done = change.done;
    said.reason = change.reason;
    said.name = std::move(change.name);
    said.fields = change.fields;
    if (change.done && change.overlay) {
      const std::optional<std::string> text = SerializeOverlay(*change.overlay);
      if (!text || !m_pStore->ReplaceCatalog(*text)) {
        said = {.reason = kReasonSoftwareCouldNotWrite, .detail = kDetailCannotWrite};
      } else {
        listed = std::move(*change.overlay);
        // A removed entry, and one saved without a cover, leave no cover kept behind them, as the Python admin's `covers.forget()`.
        const std::optional<std::string> identifier = json::TextOf(path == kPathSoftware ? replacing : entry);
        if (identifier && path != kPathRestore) {
          const std::vector<ListedSoftware> now = MergedSoftware(listed);
          const SoftwareEntry *kept = FindListedSoftware(now, *identifier);
          if (kept == nullptr || kept->cover.empty()) {
            m_pStore->ForgetCovers(*identifier);
          }
        }
      }
    }
  }
  const json::TextRoom room{.start = kSoftwareAnswerRoomStart, .most = kSoftwareAnswerRoomMax};
  if (!json::WriteGrowingText(m_Draft, room, [&](json::Writer &out) {
        out.BeginObject();
        out.Key(kAnswerKeyOk);
        out.Bool(said.done);
        out.Key(kAnswerKeyReason);
        out.String(said.reason);
        WriteSaid(out, said);
        WriteListing(out, listed);
        out.EndObject();
      })) {
    lease->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetStatus(said.done ? http::kStatusOk : http::kStatusConflict);
  if (!said.done) {
    answer.NameReason(said.reason);
  }
  SendDraft(*lease, answer);
}

void SoftwareRoutes::AnswerCover(std::string_view query, Answer &answer) {
  std::array<char, kCoverEntryBytesMax> asked{};
  const std::optional<std::size_t> length = http::QueryText(query, kCoverQueryEntry, asked);
  const StoredOverlay stored = ReadOverlay();
  const std::vector<ListedSoftware> listed = MergedSoftware(stored.overlay.value_or(SoftwareOverlay{}));
  const SoftwareEntry *entry = length ? FindListedSoftware(listed, std::string_view{asked.data(), *length}) : nullptr;
  if (entry == nullptr || entry->cover.empty()) {
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
    return;
  }
  BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  // One byte past the ceiling, so a cover larger than it shows as one.
  const std::span<std::uint8_t> room = lease->Held().Room(kLargestCoverBytes + 1);
  if (room.empty()) {
    lease->Release();
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  const std::optional<std::size_t> read = m_pStore->ReadCover(KeptCoverName(*entry), room);
  const std::optional<std::string_view> kind = read && *read <= kLargestCoverBytes ? CoverKind(room.first(*read)) : std::nullopt;
  if (!kind) {
    lease->Release();
    answer.Refuse(http::kStatusNotFound, kReasonNotFound);
    return;
  }
  lease->Held().Hold(*read);
  answer.SetCacheControl(kCoverCacheControl);
  answer.SetSource(*lease, *kind);
}

void SoftwareRoutes::Write(Answer &answer) {
  m_bLookupAwaited = false;
  SendLookup(answer);
}

fetch::Transport &SoftwareRoutes::LookupTransport() {
  return m_Fetching.lookup_transport != nullptr ? *m_Fetching.lookup_transport : m_NoTransport;
}

fetch::Transport &SoftwareRoutes::DownloadTransport() {
  return m_Fetching.download_transport != nullptr ? *m_Fetching.download_transport : m_NoTransport;
}

void SoftwareRoutes::AnswerLookup(const json::Value &body, Answer &answer) {
  // One lookup at a time, and none before the last one's answer is out, so the answer a connection waits for is never written over.
  if (m_bLookupRunning || m_bLookupAwaited) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  m_LookupAddress = json::TextOf(body.Member(kKeyAddress));
  m_bLookupRunning = true;
  if (m_Fetching.lookup_runner == nullptr || !m_Fetching.lookup_runner->Begin(m_LookupJob)) {
    LookUp();
  }
  if (!m_bLookupRunning) {
    SendLookup(answer);
    return;
  }
  m_bLookupAwaited = true;
  answer.Await(*this);
}

void SoftwareRoutes::SendLookup(Answer &answer) {
  BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  const json::TextRoom room{.start = kSoftwareAnswerRoomStart, .most = kSoftwareAnswerRoomMax};
  if (!json::WriteGrowingText(m_Draft, room, [this](json::Writer &out) { WriteLookupAnswer(out, m_LookupResult); })) {
    lease->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  const bool found = LookupFound(m_LookupResult);
  answer.SetStatus(found ? http::kStatusOk : http::kStatusConflict);
  if (!found) {
    answer.NameReason(m_LookupResult.reason);
  }
  SendDraft(*lease, answer);
}

void SoftwareRoutes::LookUp() {
  m_LookupResult = LookUpSoftware(LookupTransport(), m_LookupAddress);
  Log("Software lookup at " + std::string{kLookupLogHost} + ": " + std::string{m_LookupResult.reason});
  m_bLookupRunning = false;
}

void SoftwareRoutes::AnswerDownload(const json::Value &body, Answer &answer) {
  BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease *lease = m_Bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  // Only the identifier comes from the request; the address, the size and the digest are the catalog's.
  const SoftwareOverlay overlay = ReadOverlay().overlay.value_or(SoftwareOverlay{});
  const std::vector<ListedSoftware> listed = MergedSoftware(overlay);
  const std::optional<std::string> asked = json::TextOf(body.Member(kKeyEntry));
  const SoftwareEntry *entry = asked ? FindListedSoftware(listed, *asked) : nullptr;
  const DownloadTold told = entry != nullptr ? m_Downloads.Start(*entry) : DownloadTold{.reason = kReasonDownloadNoSuchEntry};
  const bool started = told.reason == kReasonDownloadStarted;
  if (started && (m_Fetching.download_runner == nullptr || !m_Fetching.download_runner->Begin(m_DownloadJob))) {
    Download();
  }
  const json::TextRoom room{.start = kSoftwareAnswerRoomStart, .most = kSoftwareAnswerRoomMax};
  if (!json::WriteGrowingText(m_Draft, room, [&](json::Writer &out) {
        out.BeginObject();
        out.Key(kAnswerKeyOk);
        out.Bool(started);
        WriteDownloadTold(out, told);
        WriteListing(out, overlay);
        out.EndObject();
      })) {
    lease->Release();
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetStatus(started ? http::kStatusOk : http::kStatusConflict);
  if (!started) {
    answer.NameReason(told.reason);
  }
  SendDraft(*lease, answer);
}

void SoftwareRoutes::Download() {
  const DownloadReport report = m_Downloads.Run(DownloadTransport());
  Log("Software download from " + report.host + ": status " + std::to_string(report.status) + ", " + std::string{report.outcome});
  // Last, after the log line that may yield, and nothing between this and the job's end does, so a new download is never begun on a runner still busy with this one.
  m_Downloads.Finish();
}

void SoftwareRoutes::WriteListing(json::Writer &body, const SoftwareOverlay &overlay) {
  const std::optional<std::string_view> booted = Booted();
  body.Key(kKeyBooted);
  if (booted) {
    body.String(*booted);
  } else {
    body.Null();
  }
  body.Key(kKeyGroups);
  body.BeginArray();
  for (const SoftwareGroup &group : kSoftwareGroups) {
    body.BeginObject();
    body.Key(kKeyIdentifier);
    body.String(group.identifier);
    body.Key(kKeyName);
    body.String(group.folder);
    body.EndObject();
  }
  body.EndArray();
  body.Key(kKeySystems);
  body.BeginArray();
  for (const KnownSystem &system : kKnownSystems) {
    body.BeginObject();
    body.Key(kKeyIdentifier);
    body.String(system.identifier);
    body.Key(kKeyName);
    body.String(system.name);
    body.EndObject();
  }
  body.EndArray();
  body.Key(kKeyEntries);
  body.BeginArray();
  for (const ListedSoftware &listed : MergedSoftware(overlay)) {
    body.BeginObject();
    WriteDescribedMembers(body, listed.entry);
    body.Key(kKeyOrigin);
    body.String(At(std::span<const std::string_view>{kOriginNames}, static_cast<std::size_t>(listed.origin)));
    body.Key(kKeyDownloaded);
    body.Bool(m_Downloads.Downloaded(listed.entry));
    body.EndObject();
  }
  body.EndArray();
  body.Key(kKeyRemoved);
  body.BeginArray();
  for (const SoftwareEntry &entry : RemovedSoftware(overlay)) {
    WriteDescribed(body, entry);
  }
  body.EndArray();
  body.Key(kKeyDownload);
  WriteDownloadState(body, m_Downloads.State());
  body.Key(kKeyRoom);
  WriteBytesOrNull(body, m_Downloads.Room());
}

void SoftwareRoutes::Log(std::string_view line) const {
  if (m_Fetching.log != nullptr) {
    m_Fetching.log->Write(line);
  }
}

void SoftwareRoutes::SendDraft(BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease &lease, Answer &answer) {
  if (!lease.Held().Assign(std::string_view{m_Draft})) {
    lease.Release();
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  answer.SetSource(lease, kJsonContentType);
}

}  // namespace prvsly::admin
