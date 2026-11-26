/**
 * @file system_fetch.hpp
 * @brief The fetch of a system: its archive fetched from archive.org onto the card, its disk unpacked beside it, and the record of how far it is.
 *
 * As the Python admin's `setup._system()`. A system whose disk is on the card
 * already (`DiskOf()`) is left as it is. Otherwise what fetches cut short
 * left behind is removed, the card's room is asked, and a card with less
 * than `kRoomBytes` free is refused before anything is asked of the web.
 *
 * The archive is fetched from `https://archive.org/download/<item>/<archive>`
 * through `fetch::Fetch()`, which reaches archive.org and its nodes alone
 * (`fetch::kArchiveHosts`), every one of them public. It is read no further
 * than the size the table of systems names, written as
 * `/disks/<identifier>.7z.new`, and taken only where its size and its SHA-1
 * are the table's. The fetch waits on the network, so on the Pi it runs in a
 * task of its own (`JobRunner`) while the admin goes on answering.
 *
 * The disk is then found in the archive's headers (`FindDisk()`) and
 * unpacked in the admin's own task, a step of the server at a time
 * (`Routes::Tick()`), each step at most `kUnpackBytesPerStep` of the disk, so
 * the admin answers between two of the card's writes.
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
#include "interface/admin-setup/seven_zip.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// Where a system's archive is fetched from, before its item and its name: `https://archive.org/download/`, as the Python admin's `systems.ARCHIVE`.
inline constexpr std::string_view kSystemArchiveAddress = "https://archive.org/download/";

/// How long archive.org may stay silent before a fetch gives up: `60` seconds, the Python admin's `TIMEOUT_SECONDS`, as a download of software waits.
inline constexpr unsigned kSystemFetchSilenceSeconds = 60;

/** @brief How a fetch reaches the web, where it runs, and where it is logged. */
struct SystemFetching {
  fetch::Transport *transport = nullptr;  ///< The DNS and TLS of the fetches; `nullptr` by default, a transport that is never ready, so every fetch ends `setup.cannot-fetch`.
  JobRunner *runner = nullptr;            ///< Where a fetch waits on the network; `nullptr` by default, inside the request that starts it.
  LogSink *log = nullptr;                 ///< Where the line about each fetch goes; `nullptr` by default, nowhere.
  std::uint64_t smallest_disk_bytes = kSmallestDiskBytes;  ///< The least a file in the archive has to be to be its disk (`FindDisk()`); `kSmallestDiskBytes` by default, and smaller in the tests, whose archive holds a small disk.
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
   * @brief Finds the disk in a fetched archive, then unpacks it by one call of `DiskUnpacker::Unpack()` or reads up to `kCopyPiecesPerTick` pieces towards it; nothing while the archive is still being fetched or no fetch runs.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

  /**
   * @brief Fetches the archive `Start()` asked for and checks it; the runner calls it once.
   *
   * What it found is taken up by the next `Tick()`. It logs the host, the
   * last status and the reason, and marks how the fetch went last of all, so
   * a fetch asked for while the line is written finds this one still running.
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

  /**
   * @brief Removes what fetches cut short left on the card: every system's unfinished archive and disk.
   */
  void RemoveLeftovers();

  /**
   * @brief Reads the fetched archive's headers and opens the files the disk is unpacked between.
   * @return Why it cannot be unpacked; an empty reason once the files are open.
   */
  [[nodiscard]] JobFailure BeginUnpacking();

  /**
   * @brief Hands the decoder the packed stream's next bytes, reading a piece from the archive where none is left.
   * @param now The time in seconds.
   */
  void UnpackPiece(double now);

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

  DiskStore *m_pStore;                                  ///< The machine; never null.
  SystemFetching m_Fetching;                            ///< The transport, runner and log; set by the constructor.
  fetch::NoTransport m_NoTransport;                     ///< The transport where `m_Fetching` has none.
  JobRecord m_Record{};                                 ///< The record of the fetch under way or of the last one; no job at the start.
  Phase m_Phase = Phase::kIdle;                         ///< Where the fetch is; `kIdle` at the start.
  std::string m_Address;                                ///< The archive's address; empty at the start.
  TextLine m_Archive;                                   ///< The path the archive is written to, `/disks/<identifier>.7z.new`; empty at the start.
  TextLine m_Writing;                                   ///< The path the disk is written to, `/disks/<identifier>.dd.new`; empty at the start.
  TextLine m_Disk;                                      ///< The path the disk takes once whole, `/disks/<identifier>.dd`; empty at the start.
  JobFailure m_Fetched{};                               ///< Why `Work()` refused the archive; an empty reason, an archive taken, at the start.
  DiskInArchive m_Found{};                              ///< Where the disk lies in the archive; all `0` at the start.
  DiskUnpacker m_Unpacker;                              ///< The decoder of the disk's packed stream; nothing begun at the start.
  std::array<std::uint8_t, kCopyPieceBytes> m_Piece{};  ///< The archive's bytes on their way to the card while it is fetched, and from it to the decoder while it is unpacked; all `0` at the start.
  std::size_t m_nPieceStart = 0;                        ///< The first byte of `m_Piece` not yet given on; `0` at the start.
  std::size_t m_nPieceEnd = 0;                          ///< The end of the bytes `m_Piece` holds; `0` at the start.
  std::uint64_t m_nRead = 0;                            ///< The archive's bytes read so far while it is unpacked, from its first; `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_SYSTEM_FETCH_HPP_
