/**
 * @file system_fetch.cpp
 * @brief The fetch of a system: see `system_fetch.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/system_fetch.hpp"

#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/sha1.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-fetch/web_address.hpp"

#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"

#include <algorithm>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

constexpr std::string_view kStepSystem = "system";          ///< The one step of `kJobFetch`, as the Python helper names it.
constexpr std::string_view kLogFetched = "fetched";         ///< What the log line says of an archive that was taken.
constexpr std::string_view kLogNoFile = "no file";          ///< What the log line says ended the fetch where the archive's file did not open, so nothing was asked.
constexpr std::string_view kLogStored = "on the card";      ///< What the log line says where every byte that arrived was written and the file closed.
constexpr std::string_view kLogNotStored = "not on the card";  ///< What it says where the card took less, the file did not close, or it never opened.

/**
 * @brief Bytes as the characters the store reads and writes.
 * @param bytes Any bytes.
 * @return The same memory.
 */
std::span<char> AsChars(std::span<std::uint8_t> bytes) {
  return {reinterpret_cast<char *>(bytes.data()), bytes.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the store takes the bytes as characters
}

/**
 * @brief Bytes as the characters the store writes.
 * @param bytes Any bytes.
 * @return The same memory.
 */
std::span<const char> AsChars(std::span<const std::uint8_t> bytes) {
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the store takes the bytes as characters
}

/** @brief The paths a fetch of one system writes. */
struct FetchPaths {
  TextLine archive;  ///< The archive while it is on the card, `/disks/<identifier>.7z.new`; empty by default.
  TextLine writing;  ///< The disk while it is unpacked, `/disks/<identifier>.dd.new`; empty by default.
  TextLine disk;     ///< The disk once whole, `/disks/<identifier>.dd`; empty by default.
};

/**
 * @brief The paths a fetch of a system writes.
 * @param system The system.
 * @return Them; none if one is longer than a `TextLine` holds.
 */
std::optional<FetchPaths> PathsOf(const KnownSystem &system) {
  TextLine archive_name;
  archive_name << system.identifier << kArchiveSuffix;
  const std::optional<TextLine> archive_whole = PathIn(kDisksPath, archive_name.View());
  const std::optional<TextLine> disk = NamedDiskPath(system);
  const std::optional<TextLine> archive = archive_whole ? UnfinishedPath(archive_whole->View()) : std::nullopt;
  const std::optional<TextLine> writing = disk ? UnfinishedPath(disk->View()) : std::nullopt;
  if (!archive || !writing) {
    return std::nullopt;
  }
  return FetchPaths{.archive = *archive, .writing = *writing, .disk = *disk};
}

/** @brief Where the archive's body goes as it arrives: the store, `kCopyPieceBytes` at a time, the digest, and the record's count. */
class ArchiveSink final : public fetch::BodySink {
public:
  /**
   * @brief A sink into the store's open target.
   * @param store The store, its target open.
   * @param digest The archive's SHA-1, which takes every byte.
   * @param record The record, whose `part_done` counts up to `part_of`.
   * @param piece Where bytes wait until a whole piece is written.
   */
  ArchiveSink(DiskStore &store, crypto::Sha1 &digest, JobRecord &record, std::span<std::uint8_t> piece)
      : m_pStore(&store), m_pDigest(&digest), m_pRecord(&record), m_Piece(piece) {}

  bool Take(std::span<const std::uint8_t> bytes) override {
    m_pDigest->Update(bytes);
    m_pRecord->part_done = std::min(m_pRecord->part_done + bytes.size(), m_pRecord->part_of);
    while (!bytes.empty()) {
      const std::size_t count = std::min(bytes.size(), m_Piece.size() - m_nHeld);
      std::ranges::copy(bytes.first(count), m_Piece.begin() + static_cast<std::ptrdiff_t>(m_nHeld));
      m_nHeld += count;
      bytes = bytes.subspan(count);
      if (m_nHeld == m_Piece.size() && !Flush()) {
        return false;
      }
    }
    return true;
  }

  /**
   * @brief Writes the bytes that wait.
   * @return `true` once they are on the card, also where none wait; `false` if the card took less.
   */
  [[nodiscard]] bool Flush() {
    const bool written = m_nHeld == 0 || m_pStore->WriteTarget(AsChars(std::span<const std::uint8_t>{m_Piece}.first(m_nHeld)));
    m_nHeld = 0;
    return written;
  }

private:
  DiskStore *m_pStore;             ///< The store; never null.
  crypto::Sha1 *m_pDigest;         ///< The digest; never null.
  JobRecord *m_pRecord;            ///< The record; never null.
  std::span<std::uint8_t> m_Piece; ///< Where bytes wait; set by the constructor.
  std::size_t m_nHeld = 0;         ///< How many wait; `0` at the start.
};

/** @brief The fetched archive on the card, as the 7z reader reads it. */
class StoredArchive final : public ArchiveSource {
public:
  /**
   * @brief An archive in a file.
   * @param store The store.
   * @param path The file's path.
   * @param bytes Its size.
   */
  StoredArchive(DiskStore &store, std::string_view path, std::uint64_t bytes) : m_pStore(&store), m_Path(path), m_nBytes(bytes) {}

  [[nodiscard]] std::uint64_t Bytes() const override { return m_nBytes; }

  [[nodiscard]] bool ReadAt(std::uint64_t offset, std::span<std::uint8_t> into) override { return m_pStore->ReadAt(m_Path, offset, AsChars(into)); }

private:
  DiskStore *m_pStore;      ///< The store; never null.
  std::string_view m_Path;  ///< The file's path; set by the constructor.
  std::uint64_t m_nBytes;   ///< The file's size; set by the constructor.
};

/**
 * @brief The time on a clock.
 * @param clock The clock; `nullptr` for none.
 * @return Its time in seconds; `0.0` without one.
 */
double SecondsOn(double (*clock)()) { return clock != nullptr ? clock() : 0.0; }

/** @brief Where the disk's bytes go as they are unpacked: the store's open target, each write timed. */
class StoredDisk final : public DiskWriter {
public:
  /**
   * @brief A writer into the store's open target.
   * @param store The store, its target open.
   * @param clock The clock the writes are timed on; `nullptr` for none.
   * @param times Where the writes' count and time add up.
   */
  StoredDisk(DiskStore &store, double (*clock)(), UnpackTimes &times) : m_pStore(&store), m_pClock(clock), m_pTimes(&times) {}

  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    const double started = SecondsOn(m_pClock);
    const bool written = m_pStore->WriteTarget(AsChars(bytes));
    const double seconds = SecondsOn(m_pClock) - started;
    m_pTimes->writing += seconds;
    m_pTimes->longest_write = std::max(m_pTimes->longest_write, seconds);
    ++m_pTimes->writes;
    return written;
  }

private:
  DiskStore *m_pStore;      ///< The store; never null.
  double (*m_pClock)();     ///< The clock; `nullptr` for none.
  UnpackTimes *m_pTimes;    ///< Where the writes add up; never null.
};

/** @brief Where the decoder's bytes go: into the buffer, which hands the card `kDiskWriteBytes` at a time. */
class BufferedDisk final : public DiskWriter {
public:
  /**
   * @brief A writer into a buffer before a card.
   * @param buffer The buffer, begun.
   * @param card Where full buffers go.
   */
  BufferedDisk(DiskWriteBuffer &buffer, DiskWriter &card) : m_pBuffer(&buffer), m_pCard(&card) {}

  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override { return m_pBuffer->Add(bytes, *m_pCard); }

private:
  DiskWriteBuffer *m_pBuffer;  ///< The buffer; never null.
  DiskWriter *m_pCard;         ///< Where full buffers go; never null.
};

/**
 * @brief Whether bytes hashed have the digest the table names.
 * @param digest The SHA-1 of the bytes, which it finishes.
 * @param expected The digest in lowercase hexadecimal.
 * @return `true` where @p expected is a SHA-1 in hexadecimal and the bytes' digest is it.
 */
bool HasDigest(crypto::Sha1 &digest, std::string_view expected) {
  crypto::Sha1Digest named{};
  return ReadHex(expected, named) && digest.Finish() == named;
}

}  // namespace

SourcedArchive ArchiveAt(const SystemSource &source, const KnownSystem &system) {
  SourcedArchive sourced{.address = std::string{fetch::kWebScheme} + "://" + std::string{source.host.name} + "/" + std::string{source.folder},
                         .bytes = system.archive_bytes,
                         .digest = system.digest};
  switch (source.path) {
    case SystemPath::kMirror:
      sourced.address += fetch::PathSegment(system.identifier) + std::string{kArchiveSuffix};
      sourced.bytes = system.mirror_bytes;
      sourced.digest = system.mirror_digest;
      break;
    case SystemPath::kItemAndArchive:
      sourced.address += fetch::PathSegment(system.item) + "/" + fetch::PathSegment(system.archive);
      break;
    case SystemPath::kArchive:
      sourced.address += fetch::PathSegment(system.archive);
      break;
  }
  return sourced;
}

void SystemFetch::Log(std::string_view line) const {
  if (m_Fetching.log != nullptr) {
    m_Fetching.log->Write(line);
  }
}

double SystemFetch::ClockSeconds() const { return SecondsOn(m_Fetching.clock); }

void SystemFetch::LogTimes() const {
  constexpr unsigned kDecimals = 3;  // Milliseconds, as a card's write takes a few of them.
  TextLine line;
  line << "System fetch of " << m_Record.system->identifier << ": " << m_Unpacker.WrittenBytes() << " bytes unpacked in " << Fixed{m_Times.ended - m_Times.started, kDecimals}
       << " s; read " << Fixed{m_Times.reading, kDecimals} << " s, decode " << Fixed{m_Times.decoding, kDecimals} << " s, write " << Fixed{m_Times.writing, kDecimals} << " s in "
       << m_Times.writes << " writes (longest " << Fixed{m_Times.longest_write, kDecimals} << " s); " << m_Times.steps << " steps (longest " << Fixed{m_Times.longest_step, kDecimals}
       << " s)";
  Log(line.View());
}

void SystemFetch::RemoveLeftovers() {
  for (const KnownSystem &system : kKnownSystems) {
    if (const std::optional<FetchPaths> paths = PathsOf(system)) {
      m_pStore->Remove(paths->archive.View());
      m_pStore->Remove(paths->writing.View());
    }
  }
  m_pStore->Remove(m_Archive.View());
  m_pStore->Remove(m_Writing.View());
}

void SystemFetch::Start(const KnownSystem *system, std::int64_t started_at, double now, next::CardFolder &scratch) {  // NOLINT(bugprone-easily-swappable-parameters): the record's start in whole seconds, then the clock's time
  m_Record = JobRecord::Begun(kJobFetch, system, kStepSystem, started_at);
  m_Phase = Phase::kIdle;
  m_bUnpackInRunner = false;
  m_Fetched = JobFailure{};
  if (system == nullptr) {
    Fail(JobFailure::Of(kReasonNoSystemNamed), now);
    return;
  }
  if (DiskOf(*m_pStore, *system, scratch)) {
    m_Record.Succeed(now);
    return;
  }
  const std::optional<FetchPaths> paths = PathsOf(*system);
  if (!paths) {
    Fail(JobFailure::OfSystem(kReasonCannotFetch), now);
    return;
  }
  m_Archive = paths->archive;
  m_Writing = paths->writing;
  m_Disk = paths->disk;
  RemoveLeftovers();
  if (const std::optional<std::uint64_t> free = m_pStore->FreeBytes(); free && *free < kRoomBytes) {
    Fail(JobFailure::OfRoom(kReasonNoRoom, *free, kRoomBytes), now);
    return;
  }
  if (!m_pStore->MakeFolder(kDisksPath)) {
    Fail(JobFailure::OfSystem(kReasonCannotFetch), now);
    return;
  }
  m_Record.doing = kFetchDoingFetching;
  m_Record.part_of = ArchiveAt(kSystemSources.front(), *system).bytes;
  m_Phase = Phase::kFetching;
  if (m_Fetching.runner == nullptr || !m_Fetching.runner->Begin(*this)) {
    Work();
  }
}

void SystemFetch::Work() {
  if (m_bUnpackInRunner) {
    UnpackInRunner();
    return;
  }
  if (m_Phase != Phase::kFetching || m_Record.system == nullptr) {
    return;
  }
  const KnownSystem &system = *m_Record.system;
  fetch::Transport &transport = m_Fetching.transport != nullptr ? *m_Fetching.transport : m_NoTransport;
  JobFailure failure = JobFailure::OfSystem(kReasonCannotFetch);
  for (const SystemSource &source : kSystemSources) {
    const SourceEnd ended = FetchFrom(source, system, transport);
    const std::string_view reason = ReasonOf(ended);
    failure = reason.empty() ? JobFailure{} : JobFailure::OfSystem(reason);
    if (ended == SourceEnd::kTaken || ended == SourceEnd::kCardFailed) {
      break;
    }
  }
  m_Fetched = failure;
  m_Phase = Phase::kFetched;
}

SystemFetch::SourceEnd SystemFetch::FetchFrom(const SystemSource &source, const KnownSystem &system, fetch::Transport &transport) {
  const SourcedArchive sourced = ArchiveAt(source, system);
  m_nArchiveBytes = sourced.bytes;
  m_Record.part_done = 0;
  m_Record.part_of = sourced.bytes;
  SourceEnd end = SourceEnd::kCardFailed;
  fetch::FetchResult result{};
  std::string_view ended = kLogNoFile;
  bool stored = false;
  if (m_pStore->OpenTarget(m_Archive.View())) {
    m_Record.changed = true;
    crypto::Sha1 digest;
    ArchiveSink sink(*m_pStore, digest, m_Record, m_Piece);
    const fetch::FetchRequest request{.address = sourced.address,
                                      .hosts = std::span<const fetch::AllowedHost>{&source.host, 1},
                                      .accept = {},
                                      .most_bytes = sourced.bytes,
                                      .silence_seconds = kSystemFetchSilenceSeconds};
    result = fetch::Fetch(transport, request, sink);
    const bool flushed = sink.Flush();
    const bool closed = m_pStore->CloseCopy();
    const bool whole = result.outcome == fetch::FetchOutcome::kDone;
    ended = fetch::OutcomeName(result.outcome);
    stored = flushed && closed;
    if (!stored) {
      end = SourceEnd::kCardFailed;
    } else if (result.outcome == fetch::FetchOutcome::kTooLong || (whole && (result.bytes != sourced.bytes || !HasDigest(digest, sourced.digest)))) {
      end = SourceEnd::kNotExpected;
    } else {
      end = whole ? SourceEnd::kTaken : SourceEnd::kNotWhole;
    }
  }
  const std::string_view reason = ReasonOf(end);
  TextLine line;
  line << "System fetch of " << system.identifier << " from " << source.host.name << ": status " << result.status << ", " << ended << " after " << result.bytes << " of " << sourced.bytes
       << " bytes, " << (stored ? kLogStored : kLogNotStored) << ", " << (reason.empty() ? kLogFetched : reason);
  Log(line.View());
  return end;
}

std::string_view SystemFetch::ReasonOf(SourceEnd end) {
  switch (end) {
    case SourceEnd::kTaken:
      return {};
    case SourceEnd::kNotExpected:
      return kReasonNotWhatWasExpected;
    case SourceEnd::kNotWhole:
    case SourceEnd::kCardFailed:
      return kReasonCannotFetch;
  }
  return kReasonCannotFetch;
}

bool SystemFetch::RomsOnCard() {
  if (!m_pStore->List(kRomsPath, m_Roms)) {
    return false;
  }
  const std::span<const std::string_view> names = m_Roms.Names();
  const std::span<const bool> folders = m_Roms.Folders();
  for (std::size_t row = 0; row < names.size(); ++row) {
    if (!At(folders, row) && next::IsRomName(At(names, row))) {
      return true;
    }
  }
  return false;
}

bool SystemFetch::WriteRom(std::string_view name, std::span<const std::uint8_t> bytes) {
  const std::optional<TextLine> path = PathIn(kRomsPath, name);
  const std::optional<TextLine> writing = path ? UnfinishedPath(path->View()) : std::nullopt;
  if (!writing) {
    return false;
  }
  const bool written = m_pStore->OpenTarget(writing->View()) && m_pStore->WriteTarget(AsChars(bytes));
  const bool closed = m_pStore->CloseCopy();
  if (written && closed && m_pStore->Replace(writing->View(), path->View())) {
    return true;
  }
  m_pStore->Remove(writing->View());
  return false;
}

void SystemFetch::CopyRoms(ArchiveSource &archive) {
  if (RomsOnCard()) {
    return;
  }
  const ArchiveRoms roms = FindRoms(archive);
  if (roms.reason == ArchiveReason::kFound && roms.count == 0) {
    return;
  }
  HeapArray<std::uint8_t> block;
  std::size_t copied = 0;
  if (roms.reason == ArchiveReason::kFound && UnpackRoms(archive, roms, block) == ArchiveReason::kFound && m_pStore->MakeFolder(kRomsPath)) {
    for (const RomInArchive &rom : std::span{roms.roms}.first(roms.count)) {
      const std::span<const std::uint8_t> bytes = block.Span().subspan(static_cast<std::size_t>(rom.skip_bytes), static_cast<std::size_t>(rom.bytes));
      if (WriteRom(rom.name, bytes)) {
        ++copied;
      }
    }
  }
  TextLine line;
  line << "System fetch of " << m_Record.system->identifier << ": " << copied << " of " << roms.count << " ROMs copied to " << kRomsPath;
  Log(line.View());
}

JobFailure SystemFetch::BeginUnpacking() {
  StoredArchive archive(*m_pStore, m_Archive.View(), m_nArchiveBytes);
  const ArchiveDisk found = FindDisk(archive, m_Fetching.smallest_disk_bytes);
  if (found.reason == ArchiveReason::kNoDisk || found.reason == ArchiveReason::kSeveralDisks) {
    return JobFailure::OfSystem(kReasonNoDiskInTheArchive);
  }
  if (found.reason != ArchiveReason::kFound) {
    return JobFailure::OfSystem(kReasonCannotUnpack);
  }
  // The ROMs are written before the disk's files are opened, as the store copies between one source and one target.
  CopyRoms(archive);
  if (!m_Unpacker.Begin(found.disk) || !m_Packed.Allocate(kUnpackReadBytes) || !m_Written.Begin() || !m_pStore->OpenSource(m_Archive.View()) ||
      !m_pStore->OpenTarget(m_Writing.View())) {
    return JobFailure::OfSystem(kReasonCannotUnpack);
  }
  m_Found = found.disk;
  m_nRead = 0;
  m_nPieceStart = 0;
  m_nPieceEnd = 0;
  m_Times = UnpackTimes{};
  m_Record.doing = kFetchDoingUnpacking;
  m_Record.part_done = 0;
  m_Record.part_of = m_Found.disk_bytes;
  return JobFailure{};
}

void SystemFetch::Tick(double now) {
  switch (m_Phase) {
    case Phase::kFetched: {
      if (!m_Fetched.reason.empty()) {
        Fail(m_Fetched, now);
        return;
      }
      const JobFailure failure = BeginUnpacking();
      if (!failure.reason.empty()) {
        Fail(failure, now);
        return;
      }
      m_Phase = Phase::kSeeking;
      m_dHandedAt = now;
      m_bUnpackInRunner = m_Fetching.runner != nullptr && m_Fetching.runner->Begin(*this);
      return;
    }
    case Phase::kSeeking:
    case Phase::kUnpacking:
      if (!m_bUnpackInRunner) {
        StepUnpacking(now);
      }
      return;
    case Phase::kIdle:
    case Phase::kFetching:
      return;
  }
}

bool SystemFetch::Unpacking() const { return m_Phase == Phase::kSeeking || m_Phase == Phase::kUnpacking; }

void SystemFetch::StepUnpacking(double now) {
  if (m_Phase == Phase::kSeeking) {
    Seek(now);
  } else if (m_Phase == Phase::kUnpacking) {
    UnpackPiece(now);
  }
}

void SystemFetch::UnpackInRunner() {
  while (Unpacking()) {
    StepUnpacking(m_Fetching.clock != nullptr ? ClockSeconds() : m_dHandedAt);
    if (m_Fetching.yield != nullptr) {
      m_Fetching.yield();
    }
  }
  m_bUnpackInRunner = false;
}

void SystemFetch::Seek(double now) {
  for (std::size_t piece = 0; piece < kCopyPiecesPerTick && m_nRead < m_Found.pack_offset; ++piece) {
    const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(m_Piece.size(), m_Found.pack_offset - m_nRead));
    const std::optional<std::size_t> read = m_pStore->ReadSource(AsChars(std::span{m_Piece}.first(want)));
    if (!read || *read == 0 || *read > want) {
      Fail(JobFailure::OfSystem(kReasonCannotUnpack), now);
      return;
    }
    m_nRead += *read;
  }
  if (m_nRead == m_Found.pack_offset) {
    m_Phase = Phase::kUnpacking;
  }
}

void SystemFetch::UnpackPiece(double now) {
  const double step_started = ClockSeconds();
  if (m_Times.steps == 0) {
    m_Times.started = step_started;
  }
  ++m_Times.steps;
  const double written_before = m_Times.writing;
  double read_seconds = 0.0;
  const std::uint64_t stream_end = m_Found.pack_offset + m_Found.pack_bytes;
  if (m_nPieceStart == m_nPieceEnd && m_nRead < stream_end) {
    const std::span<std::uint8_t> packed = m_Packed.Span();
    const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(packed.size(), stream_end - m_nRead));
    const std::optional<std::size_t> read = m_pStore->ReadSource(AsChars(packed.first(want)));
    read_seconds = ClockSeconds() - step_started;
    m_Times.reading += read_seconds;
    if (!read || *read > want) {
      Fail(JobFailure::OfSystem(kReasonCannotUnpack), now);
      return;
    }
    m_nPieceStart = 0;
    m_nPieceEnd = *read;
    // An archive that ends before its stream does hands the decoder nothing more, which it answers as broken.
    m_nRead = *read == 0 ? stream_end : m_nRead + *read;
  }
  StoredDisk card(*m_pStore, m_Fetching.clock, m_Times);
  BufferedDisk writer(m_Written, card);
  UnpackProgress progress = m_Unpacker.Unpack(std::span<const std::uint8_t>{m_Packed.Span()}.subspan(m_nPieceStart, m_nPieceEnd - m_nPieceStart), writer);
  m_nPieceStart += progress.taken;
  if (progress.step == UnpackStep::kDone && !m_Written.Flush(card)) {
    progress.step = UnpackStep::kWriteFailed;
  }
  m_Record.part_done = m_Unpacker.WrittenBytes();
  m_Times.ended = ClockSeconds();
  const double step_seconds = m_Times.ended - step_started;
  m_Times.decoding += step_seconds - read_seconds - (m_Times.writing - written_before);
  m_Times.longest_step = std::max(m_Times.longest_step, step_seconds);
  if (progress.step == UnpackStep::kDone) {
    LogTimes();
    Complete(now);
  } else if (progress.step != UnpackStep::kMore) {
    Fail(JobFailure::OfSystem(kReasonCannotUnpack), now);
  }
}

void SystemFetch::Complete(double now) {
  const bool closed = m_pStore->CloseCopy();
  EndUnpacker();
  if (!closed || !m_pStore->Replace(m_Writing.View(), m_Disk.View())) {
    Fail(JobFailure::OfSystem(kReasonCannotUnpack), now);
    return;
  }
  m_pStore->Remove(m_Archive.View());
  m_Phase = Phase::kIdle;
  m_Record.Succeed(now);
}

void SystemFetch::Fail(const JobFailure &failure, double now) {
  static_cast<void>(m_pStore->CloseCopy());
  EndUnpacker();
  if (m_Record.changed) {
    m_pStore->Remove(m_Writing.View());
    m_pStore->Remove(m_Archive.View());
    m_Record.undone = true;
  }
  m_Phase = Phase::kIdle;
  m_Record.Fail(failure, now);
}

void SystemFetch::EndUnpacker() {
  m_Unpacker.End();
  m_Packed.Reset();
  m_Written.End();
}

}  // namespace prvsly::admin
