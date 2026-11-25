/**
 * @file disk_routes.cpp
 * @brief The admin's routes about the disks on the card: see `disk_routes.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/disk_routes.hpp"

#include "core/memory/span_at.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/card_name.hpp"
#include "interface/admin-disks/disk_release.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-disks/files_tree.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/setup_fields.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace prvsly::admin {

namespace {

// `GET kPathSetup` (`capabilities.hpp`) reads the systems and the job under way; its `POST` starts a fetch, where the set has a fetcher.
constexpr std::string_view kPathDisk = "/api/disk";                ///< `POST`: the disk the machine boots.
constexpr std::string_view kPathDisc = "/api/disc";                ///< `POST`: a disc into a drive.
constexpr std::string_view kPathDiscEject = "/api/disc/eject";     ///< `POST`: a disc out of its drive.
constexpr std::string_view kPathBackup = "/api/disk/backup";       ///< `POST`: a copy of a disk.
constexpr std::string_view kPathRestore = "/api/disk/restore";     ///< `POST`: a copy put back.

constexpr std::string_view kKeyDisk = "disk";      ///< `POST /api/disk`'s one key: the system's identifier.
constexpr std::string_view kKeyDisc = "disc";      ///< `POST /api/disc`'s one key: the disc's file name.
constexpr std::string_view kKeySlot = "slot";      ///< `POST /api/disc/eject`'s one key: the drive.
constexpr std::string_view kKeySystem = "system";  ///< The copies' key of the system.
constexpr std::string_view kKeyBackup = "backup";  ///< `POST /api/disk/restore`'s key of the copy.
constexpr std::string_view kKeyDo = "do";          ///< `POST /api/setup`'s key of the job.

constexpr std::array<std::string_view, 1> kDiskKeys{kKeyDisk};                  ///< The keys `POST /api/disk` takes.
constexpr std::array<std::string_view, 1> kDiscKeys{kKeyDisc};                  ///< The keys `POST /api/disc` takes.
constexpr std::array<std::string_view, 1> kEjectKeys{kKeySlot};                 ///< The keys `POST /api/disc/eject` takes.
constexpr std::array<std::string_view, 1> kBackupKeys{kKeySystem};              ///< The keys `POST /api/disk/backup` takes.
constexpr std::array<std::string_view, 2> kRestoreKeys{kKeySystem, kKeyBackup}; ///< The keys `POST /api/disk/restore` takes.
constexpr std::array<std::string_view, 2> kSetupKeys{kKeyDo, kKeySystem};       ///< The keys `POST /api/setup` takes.
constexpr std::array<std::string_view, 1> kSetupJobs{kJobFetch};                ///< The jobs `POST /api/setup` takes, which `SetupJobs()` answers and `AskSetup()` checks against.

constexpr std::string_view kKeyMachine = "machine";   ///< What was chosen.
constexpr std::string_view kKeyLines = "lines";       ///< The settings the change wrote.
constexpr std::string_view kKeyName = "name";         ///< A system's name.
constexpr std::string_view kKeyJob = "job";           ///< The job taken.
constexpr std::string_view kKeyAsked = "asked";       ///< What was asked for.

/** @brief What a body's member holds, where it should be a name. */
enum class NameKind : std::uint8_t {
  kAbsent,  ///< The body has no such member; the default.
  kName,    ///< A string `IsCardName()` takes.
  kOther,   ///< Anything else: another type, or a string of other characters or longer.
};

/** @brief A name a body sent, in a buffer of its own. */
class SentName {
public:
  /**
   * @brief Reads a member of a body.
   * @param document The body, parsed.
   * @param key The member's key.
   */
  SentName(const json::Document &document, std::string_view key) {
    const std::optional<json::Value> member = document.Root().Member(key);
    if (!member) {
      return;
    }
    m_Kind = NameKind::kOther;
    const std::optional<std::size_t> length = member->Text(m_Text);
    if (length && IsCardName(std::string_view(m_Text.data(), *length))) {
      m_Kind = NameKind::kName;
      m_nLength = *length;
    }
  }

  /**
   * @brief What the member holds.
   * @return Its kind.
   */
  [[nodiscard]] NameKind Kind() const { return m_Kind; }

  /**
   * @brief The name.
   * @return It for `kName`; empty otherwise.
   */
  [[nodiscard]] std::string_view View() const { return {m_Text.data(), m_nLength}; }

  /**
   * @brief The name as an outcome hands it back as `asked`.
   * @return The name for `kName`; none, written as `null`, otherwise.
   */
  [[nodiscard]] std::optional<std::string_view> Asked() const { return m_Kind == NameKind::kName ? std::optional(View()) : std::nullopt; }

private:
  std::array<char, kCardNameBytesMax> m_Text{};  ///< The text; all `0` at the start.
  std::size_t m_nLength = 0;                      ///< Its bytes, for `kName`; `0` otherwise.
  NameKind m_Kind = NameKind::kAbsent;            ///< What the member holds; `kAbsent` at the start.
};

/**
 * @brief Parses a POST's body as an object of the route's keys.
 * @param body The body; an empty one names nothing, as the Python admin reads it.
 * @param keys The keys the route takes.
 * @param document Where it is parsed.
 * @return `false` for a body that is no JSON object, holds a key twice, or holds another key.
 */
bool ReadBody(std::string_view body, std::span<const std::string_view> keys, json::Document &document) {
  return body.empty() || (document.Parse(body) && document.Root().OnlyMembers(keys));
}

/**
 * @brief How many of a drive's settings differ from what a change writes.
 * @param slot The drive as it is.
 * @param device What it is to be.
 * @param image The image it is to hold; empty for none.
 * @param write_protected Whether its disk is to be write protected; ignored for a hard disk, whose protection a boot leaves as it is.
 * @param with_protection Whether the change writes the protection at all.
 * @return The settings that differ, from `0` to `4`.
 */
std::int64_t Differences(const SlotState &slot, next::ScsiDevice device, std::string_view image, bool write_protected, bool with_protection) {
  const bool inserted = !image.empty();
  std::int64_t count = 0;
  count += slot.device != device ? 1 : 0;
  count += slot.inserted != inserted ? 1 : 0;
  count += inserted && slot.image.View() != image ? 1 : 0;
  count += with_protection && slot.write_protected != write_protected ? 1 : 0;
  return count;
}

}  // namespace

RouteAccess DiskRoutes::AccessOf(http::Method method, std::string_view path) const {
  const bool is_get = method == http::Method::kGet && path == kPathSetup;
  const bool is_post = method == http::Method::kPost &&
                       (path == kPathDisk || path == kPathDisc || path == kPathDiscEject || path == kPathBackup || path == kPathRestore || (path == kPathSetup && m_pFetcher != nullptr));
  return is_get || is_post ? RouteAccess::kSession : RouteAccess::kNone;
}

void DiskRoutes::Handle(const Request &request, Answer &answer) {
  const std::string_view path = request.head->path;
  if (path == kPathSetup && request.head->method == http::Method::kPost) {
    AskSetup(request, answer);
  } else if (path == kPathSetup) {
    ShowSetup(answer);
  } else if (path == kPathDisk) {
    BootDisk(request, answer);
  } else if (path == kPathDisc) {
    PutDiscIn(request, answer);
  } else if (path == kPathDiscEject) {
    TakeDiscOut(request, answer);
  } else {
    Copy(path == kPathRestore ? CopyKind::kRestore : CopyKind::kBackUp, request, answer);
  }
}

JsonBody *DiskRoutes::TakeBody(Answer &answer) {
  JsonBody *body = m_Bodies.Take();
  if (body == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
  }
  return body;
}

void DiskRoutes::Send(JsonBody &body, int status, std::string_view reason, Answer &answer) {
  if (!body.Finish()) {
    body.Release();  // no answer reads it, so no connection gives it back
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetStatus(status);
  if (!reason.empty()) {
    answer.NameReason(reason);
  }
  answer.SetSource(body, kJsonContentType);
}

void DiskRoutes::WriteFolders(json::Writer &entries) { WriteFileFolders(entries, *m_pStore, m_pStore->ReadSlots(), m_Listings); }

bool DiskRoutes::AnySystemHere() { return AnySystemOnCard(*m_pStore, m_Listings); }

std::optional<std::string_view> DiskRoutes::BootedSystem() {
  const Slots slots = m_pStore->ReadSlots();
  const std::string_view booting = BootingImage(slots);
  if (booting.empty()) {
    return std::nullopt;
  }
  if (const KnownSystem *held = SystemOnBootDisk(booting)) {
    return held->identifier;
  }
  for (const KnownSystem &system : kKnownSystems) {
    const std::optional<TextLine> disk = DiskOf(*m_pStore, system, m_Listings.systems);
    if (disk && disk->View() == booting) {
      return system.identifier;
    }
  }
  return std::nullopt;
}

const KnownSystem *DiskRoutes::SystemOnBootDisk(std::string_view booting) {
  const bool copying = m_Job.State() == CopyState::kRunning;
  if (copying || m_ReadImage.View() != booting) {
    m_pReadSystem = SystemOnDisk(*m_pStore, booting);
    if (copying || !m_ReadImage.Set(booting)) {
      m_ReadImage.Clear();
    }
  }
  return m_pReadSystem;
}

void DiskRoutes::Tick(double now) {
  m_Job.Tick(now);
  if (m_pFetcher != nullptr) {
    m_pFetcher->Tick(now);
  }
}

std::span<const std::string_view> DiskRoutes::SetupJobs() const { return m_pFetcher != nullptr ? std::span<const std::string_view>(kSetupJobs) : std::span<const std::string_view>{}; }

const JobRecord *DiskRoutes::LastRecord() const {
  const JobRecord *copy = m_Job.State() == CopyState::kNone ? nullptr : &m_Job.Record();
  const JobRecord *fetch = m_pFetcher != nullptr ? m_pFetcher->Record() : nullptr;
  if (copy == nullptr || fetch == nullptr) {
    return copy != nullptr ? copy : fetch;
  }
  return fetch->started_at > copy->started_at ? fetch : copy;
}

bool DiskRoutes::Busy() const { return m_Job.State() == CopyState::kRunning || (m_pFetcher != nullptr && m_pFetcher->Running()); }

void DiskRoutes::ShowSetup(Answer &answer) {
  JsonBody *body = TakeBody(answer);
  if (body == nullptr) {
    return;
  }
  json::Writer &out = body->Begin();
  out.BeginObject();
  WriteSetupFields(out, *m_pStore, m_pStore->ReadSlots(), LastRecord(), m_pPlatform->Version(), m_Listings.systems, *m_pCapabilities);
  out.EndObject();
  Send(*body, http::kStatusOk, {}, answer);
}

void DiskRoutes::Respond(bool ok, const Told &told, Tail tail, Answer &answer) {
  JsonBody *body = TakeBody(answer);
  if (body == nullptr) {
    return;
  }
  json::Writer &out = body->Begin();
  out.BeginObject();
  out.Key(kAnswerKeyOk);
  out.Bool(ok);
  out.Key(kAnswerKeyReason);
  out.String(told.reason);
  if (told.with_asked) {
    out.Key(kKeyAsked);
    if (told.asked) {
      out.String(*told.asked);
    } else {
      out.Null();
    }
  }
  if (told.name) {
    out.Key(kKeyName);
    out.String(*told.name);
  }
  if (told.machine) {
    out.Key(kKeyMachine);
    out.String(*told.machine);
  }
  if (told.lines) {
    out.Key(kKeyLines);
    out.Integer(*told.lines);
  }
  if (told.job) {
    out.Key(kKeyJob);
    out.String(*told.job);
  }
  if (tail == Tail::kSetup) {
    WriteSetupFields(out, *m_pStore, m_pStore->ReadSlots(), LastRecord(), m_pPlatform->Version(), m_Listings.systems, *m_pCapabilities);
  } else {
    m_pStatus->WriteStatus(out);
  }
  out.EndObject();
  Send(*body, ok ? http::kStatusOk : http::kStatusConflict, ok ? std::string_view{} : told.reason, answer);
}

void DiskRoutes::BootDisk(const Request &request, Answer &answer) {
  json::Document document;
  if (!ReadBody(request.body, kDiskKeys, document)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const SentName sent(document, kKeyDisk);
  const KnownSystem *system = sent.Kind() == NameKind::kName ? FindSystem(sent.View()) : nullptr;
  if (system == nullptr) {
    Respond(false, Told::Of(kReasonDiskNoSuch).Asked(sent.Asked()), Tail::kStatus, answer);
    return;
  }
  const std::optional<TextLine> disk = DiskOf(*m_pStore, *system, m_Listings.systems);
  if (!disk) {
    Respond(false, Told::Of(kReasonDiskNotHere).Name(system->name), Tail::kStatus, answer);
    return;
  }
  const std::int64_t lines = Differences(m_pStore->ReadSlots().at(kBootSlot), next::ScsiDevice::HardDisk, disk->View(), false, false);
  if (lines == 0) {
    Respond(true, Told::Of(kReasonDiskWasAlreadySet).Machine(system->name), Tail::kStatus, answer);
  } else if (!m_pStore->RequestBoot(disk->View())) {
    Respond(false, Told::Of(kReasonRequestRefused), Tail::kStatus, answer);
  } else {
    Respond(true, Told::Of(kReasonDiskBooting).Machine(system->name).Lines(lines), Tail::kStatus, answer);
  }
}

void DiskRoutes::PutDiscIn(const Request &request, Answer &answer) {
  json::Document document;
  if (!ReadBody(request.body, kDiscKeys, document)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const SentName sent(document, kKeyDisc);
  std::optional<TextLine> disc;
  if (sent.Kind() == NameKind::kName && IsDiscName(sent.View()) && m_pStore->List(kDiscsPath, m_Listings.folder)) {
    const std::optional<std::size_t> row = m_Listings.folder.Find(sent.View());
    if (row && !At(m_Listings.folder.Folders(), *row)) {
      disc = PathIn(kDiscsPath, sent.View());
    }
  }
  if (!disc) {
    Respond(false, Told::Of(kReasonDiscNoSuch), Tail::kStatus, answer);
    return;
  }
  const Slots slots = m_pStore->ReadSlots();
  std::optional<std::size_t> free;
  for (std::size_t slot = 0; slot < slots.size() && !free; ++slot) {
    free = slot != kBootSlot && !slots.at(slot).inserted ? std::optional(slot) : std::nullopt;
  }
  if (!free) {
    Respond(false, Told::Of(kReasonDiscNoFreeSlot), Tail::kStatus, answer);
    return;
  }
  const std::int64_t lines = Differences(slots.at(*free), next::ScsiDevice::CdRom, disc->View(), true, true);
  if (lines == 0) {
    Respond(true, Told::Of(kReasonDiscWasAlreadyIn).Machine(sent.View()), Tail::kStatus, answer);
  } else if (!m_pStore->RequestDisc(*free, disc->View())) {
    Respond(false, Told::Of(kReasonRequestRefused), Tail::kStatus, answer);
  } else {
    Respond(true, Told::Of(kReasonDiscInserted).Machine(sent.View()).Lines(lines), Tail::kStatus, answer);
  }
}

void DiskRoutes::TakeDiscOut(const Request &request, Answer &answer) {
  json::Document document;
  if (!ReadBody(request.body, kEjectKeys, document)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const std::optional<json::Value> member = document.Root().Member(kKeySlot);
  const std::optional<std::int64_t> asked = member ? member->Integer() : std::nullopt;
  if (!asked || *asked < 0 || *asked >= static_cast<std::int64_t>(kSlots)) {
    Respond(false, Told::Of(kReasonDiscNoSuchSlot), Tail::kStatus, answer);
    return;
  }
  const auto slot = static_cast<std::size_t>(*asked);
  if (slot == kBootSlot) {
    Respond(false, Told::Of(kReasonDiscThatIsTheDisk), Tail::kStatus, answer);
    return;
  }
  const SlotState drive = m_pStore->ReadSlots().at(slot);
  if (!drive.inserted) {
    Respond(false, Told::Of(kReasonDiscNothingThere), Tail::kStatus, answer);
    return;
  }
  const std::int64_t lines = Differences(drive, next::ScsiDevice::None, {}, false, true);
  const std::string_view name = drive.image.FileName();
  if (!m_pStore->RequestDisc(slot, {})) {
    Respond(false, Told::Of(kReasonRequestRefused), Tail::kStatus, answer);
  } else {
    Respond(true, Told::Of(kReasonDiscEjected).Machine(name).Lines(lines), Tail::kStatus, answer);
  }
}

void DiskRoutes::Copy(CopyKind kind, const Request &request, Answer &answer) {
  json::Document document;
  const bool restoring = kind == CopyKind::kRestore;
  if (!ReadBody(request.body, restoring ? std::span<const std::string_view>(kRestoreKeys) : std::span<const std::string_view>(kBackupKeys), document)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const SentName system_sent(document, kKeySystem);
  const KnownSystem *system = system_sent.Kind() == NameKind::kName ? FindSystem(system_sent.View()) : nullptr;
  if (system_sent.Kind() != NameKind::kAbsent && system == nullptr) {
    Respond(false, Told::Of(kReasonNoSuchSystem), Tail::kSetup, answer);
    return;
  }
  if (Busy()) {
    Respond(false, Told::Of(kReasonOneAtATime), Tail::kSetup, answer);
    return;
  }
  const SentName backup_sent(document, kKeyBackup);
  m_Job.Start(kind, system, backup_sent.View(), m_Starts.Next(request.now), request.now, m_Listings.systems);
  Respond(true, Told::Of(kReasonSetupAsked).Job(restoring ? kJobRestore : kJobBackUp), Tail::kSetup, answer);
}

void DiskRoutes::AskSetup(const Request &request, Answer &answer) {
  json::Document document;
  if (!ReadBody(request.body, kSetupKeys, document)) {
    answer.Refuse(http::kStatusBadRequest, kReasonUnreadable);
    return;
  }
  const SentName job_sent(document, kKeyDo);
  if (job_sent.Kind() != NameKind::kName || std::ranges::find(kSetupJobs, job_sent.View()) == kSetupJobs.end()) {
    Respond(false, Told::Of(kReasonNoSuchJob), Tail::kSetup, answer);
    return;
  }
  const SentName system_sent(document, kKeySystem);
  const KnownSystem *system = system_sent.Kind() == NameKind::kName ? FindSystem(system_sent.View()) : nullptr;
  if (system_sent.Kind() != NameKind::kAbsent && system == nullptr) {
    Respond(false, Told::Of(kReasonNoSuchSystem), Tail::kSetup, answer);
    return;
  }
  if (Busy()) {
    Respond(false, Told::Of(kReasonOneAtATime), Tail::kSetup, answer);
    return;
  }
  m_pFetcher->Start(system, m_Starts.Next(request.now), request.now, m_Listings.systems);
  Respond(true, Told::Of(kReasonSetupAsked).Job(kJobFetch), Tail::kSetup, answer);
}

}  // namespace prvsly::admin
