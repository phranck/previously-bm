/**
 * @file system_fetch.hpp
 * @brief The fetch of a system: its archive fetched from the first source that has it onto the card, its disk unpacked beside it, and the record of how far it is.
 *
 * As the Python admin's `setup._system()`. A system whose disk is on the card
 * already (`DiskOf()`) is left as it is. Otherwise what fetches cut short
 * left behind is removed, the card's room is asked, and a card with less
 * than `kRoomBytes` free is refused before anything is asked of the web.
 *
 * The archive is asked of each of `kSystemSources` in turn through
 * `fetch::Fetch()`, which reaches that source's host alone, and a public
 * address of it. Each source is read no further than the size the table of
 * systems names for the archive it serves, written as
 * `/disks/<identifier>.7z.new` through a `DiskWriteBuffer`, `kDiskWriteBytes`
 * a write, and taken only where its size and its SHA-1
 * are the table's. A source that does not answer, or sends anything else, is
 * followed by the next; a card that does not take the archive ends the
 * fetch. The fetch waits on the network, so on the Pi it runs in a task of
 * its own (`JobRunner`) while the admin goes on answering.
 *
 * The disk is then found in the archive's headers (`FindDisk()`). Where
 * the card's `kRomsPath` holds no ROM that starts a NeXT (the NeXTdimension's
 * ROM, which every card ships, starts none: `next::IsDimensionRomName()`), the archive's ROMs (`FindRoms()`) are
 * unpacked and written there first, each as `/roms/<name>.new` until it is
 * whole, so the NeXT finds a ROM to start from; a ROM that cannot be written
 * is left out and logged, and the fetch goes on. The disk is
 * unpacked in the runner as well, where there is one, as `kUnpackBytesPerStep`
 * at a time with the admin's other tasks let run between two steps; without
 * one, a step of the server at a time (`Routes::Tick()`). The archive is read
 * `kUnpackReadBytes` at a time, and the disk goes to the card through a
 * `DiskWriteBuffer`, `kDiskWriteBytes` a write. A line in the log says where
 * the unpacking spent its time.
 * It is written as `/disks/<identifier>.dd.new`, its CRC is checked against
 * the archive's (`DiskUnpacker`), and only then does it take the name
 * `/disks/<identifier>.dd`. The archive is removed once the disk is whole,
 * and both files are removed when anything fails, so the card holds a whole
 * disk or nothing of the fetch.
 *
 * Pure but for the store, the transport and the runner it is given, so
 * `system_fetch_test.cpp` tests it on the host with a small archive.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_SYSTEM_FETCH_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_SYSTEM_FETCH_HPP_

#include "core/memory/heap_array.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-disks/copy_job.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/system_fetcher.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/no_transport.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-setup/disk_unpacker.hpp"
#include "interface/admin-setup/disk_write_buffer.hpp"
#include "interface/admin-setup/seven_zip.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief How a source names a system's archive in its address, which also says which of the table's archives it serves. */
enum class SystemPath : std::uint8_t {
  kMirror,          ///< `<identifier>.7z` after the source's folder, the own mirror's archive, of `KnownSystem::mirror_bytes` and `KnownSystem::mirror_digest`.
  kArchive,         ///< `KnownSystem::archive` as a path segment, the published archive, of `KnownSystem::archive_bytes` and `KnownSystem::digest`; the default.
  kItemAndArchive,  ///< `KnownSystem::item`, `/`, then `KnownSystem::archive`, each a path segment: the published archive, as archive.org files it.
};

/** @brief One place a system's archive is fetched from. */
struct SystemSource {
  fetch::AllowedHost host{};                ///< The host the address names and the only one it and its redirects may reach, with the hosts below it where `below` is set; none by default.
  std::string_view folder{};                ///< What the address holds between the host and the archive's path, ending in `/` where it holds anything; empty by default.
  SystemPath path = SystemPath::kArchive;  ///< How the address names the archive; `SystemPath::kArchive` by default.
};

/// Where a system's archive is fetched from, in the order they are asked: the own mirror, WinWorld's two hosts, which serve the published archives byte for byte and name a limit of 25 downloads a day, and archive.org, as the Python admin's `systems.ARCHIVE`.
inline constexpr std::array<SystemSource, 4> kSystemSources{{
    {.host = {.name = "previous.li", .below = false}, .folder = "nextfiles/systems/", .path = SystemPath::kMirror},
    {.host = {.name = "dl.winworldpc.com", .below = false}, .folder = "", .path = SystemPath::kArchive},
    {.host = {.name = "dl-alt1.winworldpc.com", .below = false}, .folder = "", .path = SystemPath::kArchive},
    {.host = {.name = "archive.org", .below = true}, .folder = "download/", .path = SystemPath::kItemAndArchive},
}};

/** @brief The archive a source serves for a system: its address, and the size and SHA-1 it is taken with. */
struct SourcedArchive {
  std::string address{};      ///< `https://<host>/<folder><path>`; empty by default.
  std::uint64_t bytes = 0;    ///< Its size in bytes; `0` by default.
  std::string_view digest{};  ///< Its SHA-1 as 40 lowercase hex digits; empty by default.
};

/**
 * @brief The archive a source serves for a system.
 * @param source The source.
 * @param system The system.
 * @return Its address, size and SHA-1, as the source's `SystemPath` names them.
 */
[[nodiscard]] SourcedArchive ArchiveAt(const SystemSource &source, const KnownSystem &system);

/// The archive's bytes read from the card at a time while its disk is unpacked: `65536`, 64 KiB, as large as a write (`kDiskWriteBytes`), so a read holds the card no longer than a write does.
inline constexpr std::size_t kUnpackReadBytes = std::size_t{64} * 1024;

static_assert(kUnpackBytesPerStep <= kDiskWriteBytes, "a step of the unpacking writes the card at most once before it lets the admin's card calls in");

/// How long a source may stay silent before its fetch gives up: `60` seconds, the Python admin's `TIMEOUT_SECONDS`, as a download of software waits.
inline constexpr unsigned kSystemFetchSilenceSeconds = 60;

/** @brief How a fetch reaches the web, where it runs, and where it is logged. */
struct SystemFetching {
  fetch::Transport *transport = nullptr;  ///< The DNS and TLS of the fetches; `nullptr` by default, a transport that is never ready, so every fetch ends `setup.cannot-fetch`.
  JobRunner *runner = nullptr;            ///< Where a fetch waits on the network; `nullptr` by default, inside the request that starts it.
  LogSink *log = nullptr;                 ///< Where the line about each fetch goes; `nullptr` by default, nowhere.
  std::uint64_t smallest_disk_bytes = kSmallestDiskBytes;  ///< The least a file in the archive has to be to be its disk (`FindDisk()`); `kSmallestDiskBytes` by default, and smaller in the tests, whose archive holds a small disk.
  double (*clock)() = nullptr;  ///< A steady clock in seconds, the server's, which times the unpacking for its log line and dates its end where it runs in the runner; `nullptr` by default, and then every time the line names is `0` and the end is dated when the server handed the unpacking over.
  void (*yield)() = nullptr;    ///< What the unpacking calls between two of its steps where it runs in the runner, so the admin's other tasks take their turn; `nullptr` by default, nothing.
};

/** @brief Where an unpacking spent its time, as the line logged at its end names it. */
struct UnpackTimes {
  double started = 0.0;        ///< When the first step began, on `SystemFetching::clock`; `0.0` by default.
  double ended = 0.0;          ///< When the last step ended; `0.0` by default.
  double reading = 0.0;        ///< Seconds spent reading the archive from the card; `0.0` by default.
  double decoding = 0.0;       ///< Seconds spent decoding, the steps' time without their reads and writes; `0.0` by default.
  double writing = 0.0;        ///< Seconds spent writing the disk to the card; `0.0` by default.
  double longest_write = 0.0;  ///< The longest single write in seconds; `0.0` by default.
  double longest_step = 0.0;   ///< The longest step of the server in seconds, reads, decoding and writes together; `0.0` by default.
  std::uint64_t writes = 0;    ///< How many writes went to the card; `0` by default.
  std::uint64_t steps = 0;     ///< How many steps of the server unpacked; `0` by default.
};

/** @brief The one fetch of a system at a time. */
class SystemFetch final : public SystemFetcher, public Job {
public:
  /**
   * @brief A fetch with nothing begun.
   * @param store The machine; it outlives the fetch.
   * @param fetching The transport, runner and log; each outlives the fetch. None of them by default.
   */
  explicit SystemFetch(DiskStore &store, SystemFetching fetching = {}) : m_pStore(&store), m_Fetching(fetching) {}

  [[nodiscard]] bool Running() const override { return m_Record.running; }

  [[nodiscard]] const JobRecord *Record() const override { return m_Record.job.empty() ? nullptr : &m_Record; }

  /**
   * @brief Starts fetching a system, or ends it at once.
   *
   * The record goes through at once, with nothing changed, for a system
   * whose disk is on the card. It fails with `setup.no-system-named` without
   * a system and with `setup.no-room` for a card with less than `kRoomBytes`
   * free. Otherwise the archive is fetched in the runner, or inside this call
   * where there is none or it runs another job.
   *
   * @param system The system; `nullptr` if the request named none.
   * @param started_at When the record says it starts.
   * @param now The time in seconds on the server's clock.
   * @param scratch Where the card's folders are listed; its rows are lost.
   */
  void Start(const KnownSystem *system, std::int64_t started_at, double now, next::CardFolder &scratch) override;

  /**
   * @brief Finds the disk in a fetched archive and hands its unpacking to the runner; without one, unpacks it by one call of `DiskUnpacker::Unpack()` or reads up to `kCopyPiecesPerTick` pieces towards it. Nothing while the archive is still being fetched, the runner unpacks, or no fetch runs.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

  /**
   * @brief Fetches the archive `Start()` asked for from the first of `kSystemSources` that serves it whole and as the table names it, or unpacks its disk where `Tick()` handed that over; the runner calls it once for each.
   *
   * What it found is taken up by the next `Tick()`. It logs a line for each
   * source asked, with the host, the last status and the reason, and marks
   * how the fetch went last of all, so a fetch asked for while a line is
   * written finds this one still running.
   */
  void Work() override;

private:
  /** @brief Where a running fetch is. */
  enum class Phase : std::uint8_t {
    kIdle,       ///< None runs; the default.
    kFetching,   ///< The archive is being fetched, by `Work()`.
    kFetched,    ///< The archive is whole on the card, and the next `Tick()` reads its headers.
    kSeeking,    ///< The archive is read up to the disk's packed stream.
    kUnpacking,  ///< The disk is being unpacked.
  };

  /** @brief How the fetch from one source ended. */
  enum class SourceEnd : std::uint8_t {
    kTaken,        ///< The archive is whole on the card, as the table names it; the default.
    kNotWhole,     ///< The source could not be reached, or did not send the whole archive; the next source is asked.
    kNotExpected,  ///< The source sent an archive of another size or SHA-1 than the table's; the next source is asked.
    kCardFailed,   ///< The card did not take the archive; no source is asked after it.
  };

  /**
   * @brief Fetches the system's archive from one source onto the card, and logs how it went.
   * @param source The source.
   * @param system The system.
   * @param transport The DNS and TLS.
   * @return How it ended. The record counts the source's bytes, and `m_nArchiveBytes` is its archive's size.
   */
  SourceEnd FetchFrom(const SystemSource &source, const KnownSystem &system, fetch::Transport &transport);

  /**
   * @brief Why a fetch from one source did not take the archive, as a record names it.
   * @param end How it ended.
   * @return `kReasonNotWhatWasExpected` for `SourceEnd::kNotExpected`, `kReasonCannotFetch` for `kNotWhole` and `kCardFailed`; empty for `kTaken`.
   */
  [[nodiscard]] static std::string_view ReasonOf(SourceEnd end);

  /**
   * @brief Removes what fetches cut short left on the card: every system's unfinished archive and disk.
   */
  void RemoveLeftovers();

  /**
   * @brief Copies the archive's ROMs into `kRomsPath`, where it holds no ROM that starts a NeXT, and logs how many were copied where it holds any.
   * @param archive The fetched archive.
   */
  void CopyRoms(ArchiveSource &archive);

  /**
   * @brief Whether `kRomsPath` holds a ROM that starts a NeXT.
   * @return `true` where it lists a file whose name is a ROM's (`next::IsRomName()`) and not a NeXTdimension's (`next::IsDimensionRomName()`); `false` without the folder.
   */
  [[nodiscard]] bool RomsOnCard();

  /**
   * @brief Writes one ROM into `kRomsPath`, as `<name>.new` until it is whole.
   * @param name Its name.
   * @param bytes Its bytes.
   * @return `true` once it is there under its name; `false`, nothing of it left, if not.
   */
  [[nodiscard]] bool WriteRom(std::string_view name, std::span<const std::uint8_t> bytes);

  /**
   * @brief Reads the fetched archive's headers, copies its ROMs, and opens the files the disk is unpacked between.
   * @return Why it cannot be unpacked; an empty reason once the files are open.
   */
  [[nodiscard]] JobFailure BeginUnpacking();

  /**
   * @brief Hands the decoder the packed stream's next bytes, reading a piece from the archive where none is left.
   * @param now The time in seconds.
   */
  void UnpackPiece(double now);

  /**
   * @brief Whether the disk is being sought or unpacked.
   * @return `true` in `Phase::kSeeking` and `Phase::kUnpacking`.
   */
  [[nodiscard]] bool Unpacking() const;

  /**
   * @brief Moves the unpacking on by one step: `Seek()` or `UnpackPiece()`, as the phase asks.
   * @param now The time in seconds.
   */
  void StepUnpacking(double now);

  /** @brief Unpacks the disk to its end in the runner, step by step, calling `SystemFetching::yield` between two steps. */
  void UnpackInRunner();

  /** @brief Frees the decoder, the archive's piece and the disk's buffer. */
  void EndUnpacker();

  /**
   * @brief Reads up to `kCopyPiecesPerTick` pieces of the archive towards the disk's packed stream, and moves on to `Phase::kUnpacking` once it is reached.
   * @param now The time in seconds.
   */
  void Seek(double now);

  /**
   * @brief Ends the fetch as failed: closes the files, removes the archive and the disk written so far, and records why.
   * @param failure Why.
   * @param now The time in seconds.
   */
  void Fail(const JobFailure &failure, double now);

  /**
   * @brief Ends the fetch as done: the disk takes its name, and the archive is removed.
   * @param now The time in seconds.
   */
  void Complete(double now);

  /**
   * @brief Writes a line to the log, where there is one.
   * @param line The line.
   */
  void Log(std::string_view line) const;

  /**
   * @brief The time on `SystemFetching::clock`.
   * @return It in seconds; `0.0` without a clock.
   */
  [[nodiscard]] double ClockSeconds() const;

  /** @brief Logs where the unpacking of the disk spent its time (`m_Times`). */
  void LogTimes() const;

  DiskStore *m_pStore;                                  ///< The machine; never null.
  SystemFetching m_Fetching;                            ///< The transport, runner and log; set by the constructor.
  fetch::NoTransport m_NoTransport;                     ///< The transport where `m_Fetching` has none.
  JobRecord m_Record{};                                 ///< The record of the fetch under way or of the last one; no job at the start.
  Phase m_Phase = Phase::kIdle;                         ///< Where the fetch is; `kIdle` at the start.
  std::uint64_t m_nArchiveBytes = 0;                    ///< The size of the archive on the card, as the source it came from has it in the table; `0` at the start.
  TextLine m_Archive;                                   ///< The path the archive is written to, `/disks/<identifier>.7z.new`; empty at the start.
  TextLine m_Writing;                                   ///< The path the disk is written to, `/disks/<identifier>.dd.new`; empty at the start.
  TextLine m_Disk;                                      ///< The path the disk takes once whole, `/disks/<identifier>.dd`; empty at the start.
  JobFailure m_Fetched{};                               ///< Why `Work()` refused the archive; an empty reason, an archive taken, at the start.
  DiskInArchive m_Found{};                              ///< Where the disk lies in the archive; all `0` at the start.
  DiskUnpacker m_Unpacker;                              ///< The decoder of the disk's packed stream; nothing begun at the start.
  std::array<std::uint8_t, kCopyPieceBytes> m_Piece{};  ///< The archive's bytes ahead of the disk's packed stream while it is sought; all `0` at the start.
  std::size_t m_nPieceStart = 0;                        ///< The first byte of `m_Packed` not yet given to the decoder; `0` at the start.
  std::size_t m_nPieceEnd = 0;                          ///< The end of the bytes `m_Packed` holds; `0` at the start.
  std::uint64_t m_nRead = 0;                            ///< The archive's bytes read so far while it is unpacked, from its first; `0` at the start.
  next::CardFolder m_Roms;                              ///< `kRomsPath` as `RomsOnCard()` lists it; empty at the start.
  UnpackTimes m_Times{};                                ///< Where the unpacking under way spent its time; all `0` at the start.
  HeapArray<std::uint8_t> m_Packed;                     ///< The archive's bytes on their way from the card to the decoder, `kUnpackReadBytes` of room while it unpacks; empty at the start.
  DiskWriteBuffer m_Written;                            ///< The archive's bytes on their way to the card while it is fetched, and the disk's while it is unpacked; not begun at the start.
  bool m_bUnpackInRunner = false;                       ///< Whether the runner unpacks the disk, so `Tick()` leaves it alone; `false` at the start.
  double m_dHandedAt = 0.0;                             ///< When `Tick()` began the unpacking, the time its end is dated without a clock; `0.0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_SYSTEM_FETCH_HPP_
