/**
 * @file copy_job.hpp
 * @brief The one copy of a disk the admin makes at a time: a disk copied into the folder of copies, or a copy put back over its disk, and the record of how far it is.
 *
 * A disk is two gigabytes and the Pi has little memory, so a copy goes piece
 * by piece, `kCopyPieceBytes` at a time and `kCopyPiecesPerTick` pieces in
 * each step of the admin's server (`Routes::Tick()`), while the admin goes on
 * answering. It is written to its target's path with `kUnfinishedSuffix`
 * after it, its bytes are counted against the source's, and only then does it
 * take the target's place, through the emulator, which moves it only while no
 * drive holds the disk (`DiskStore::RequestPlace()`); a copy that fails
 * removes what it wrote, so the disk or the copy that was there stays. Before
 * the first byte the card's
 * free room is asked, and a copy that would leave less than `kSpareBytes` is
 * refused.
 *
 * Its record is a `JobRecord` (`job_record.hpp`), which `GET /api/setup`
 * answers as `progress`. Pure but for the store it is given, so
 * `copy_job_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_

#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/// The bytes a copy reads and writes at a time: `32768`, 32 KiB, as the kernel upload takes its pieces.
inline constexpr std::size_t kCopyPieceBytes = std::size_t{32} * 1024;

/// The pieces a copy moves in one step of the server: `4`, 128 KiB. The step holds the core the NeXT runs on, so more pieces copy faster and stall the NeXT longer.
inline constexpr std::size_t kCopyPiecesPerTick = 4;

/// The job of a copy of a disk, as the Python admin names it: `back-up`.
inline constexpr std::string_view kJobBackUp = "back-up";

/// The job of a copy put back over its disk: `restore`.
inline constexpr std::string_view kJobRestore = "restore";

/** @brief Which way a copy goes. */
enum class CopyKind : std::uint8_t {
  kBackUp,   ///< A disk into the folder of copies, under a new name (`NextCopyName()`); the default.
  kRestore,  ///< A copy over the disk of its system.
};

/** @brief How a copy stands. */
enum class CopyState : std::uint8_t {
  kNone,      ///< No copy since the admin started, so there is no record; the default.
  kRunning,   ///< A copy is under way.
  kFinished,  ///< The last copy has ended, whichever way.
};

/** @brief The one copy at a time and its record. */
class CopyJob {
public:
  /**
   * @brief A job with nothing begun.
   * @param store The machine; it outlives the job.
   */
  explicit CopyJob(DiskStore &store) : m_pStore(&store) {}

  /**
   * @brief How the copy stands.
   * @return `kNone` until the first `Start()`; `kRunning` while one goes on.
   */
  [[nodiscard]] CopyState State() const;

  /**
   * @brief Starts a copy, or records why it cannot start; call it only while none is running.
   *
   * The record says `setup.no-system-named` without a system,
   * `setup.no-such-copy` for a copy that is not in `kBackupsPath`,
   * `setup.system-is-not-here` for a system whose disk is not on the card,
   * `setup.machine-is-running` for a disk in one of the NeXT's drives, which
   * the NeXT may be writing, `setup.no-room` where the copy would leave less
   * than `kSpareBytes`, and `setup.cannot-copy` where its files cannot be
   * opened. Copies cut short earlier, files in `kBackupsPath` that end in
   * `kUnfinishedSuffix`, are removed first.
   *
   * @param kind Which way the copy goes.
   * @param system The system; `nullptr` if the request named none.
   * @param backup The copy to put back, a name the request sent; ignored for `kBackUp`.
   * @param started_at When the record says it starts, from `JobStarts::Next()`.
   * @param now The time in seconds on the server's clock.
   * @param scratch Where the card's folders are listed; its rows are lost.
   */
  void Start(CopyKind kind, const KnownSystem *system, std::string_view backup, std::int64_t started_at, double now, next::CardFolder &scratch);

  /**
   * @brief Moves a running copy on by up to `kCopyPiecesPerTick` pieces, and once the source is read whole asks for its last step's outcome instead, which ends it.
   *
   * The record says `setup.machine-is-running` for a disk a drive took while the copy ran, and `setup.cannot-copy` for a copy that could not be written or put in place.
   *
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now);

  /**
   * @brief The record of the copy under way, or of the last one.
   * @return It; one without a job until the first `Start()`.
   */
  [[nodiscard]] const JobRecord &Record() const { return m_Record; }

private:
  /**
   * @brief Checks a copy and opens its files.
   * @param backup The copy to put back, for `kRestore`.
   * @param scratch Where the card's folders are listed.
   * @return The reason it cannot start; an empty reason once its files are open.
   */
  [[nodiscard]] JobFailure Prepare(std::string_view backup, next::CardFolder &scratch);

  /**
   * @brief Removes the files that copies cut short left in `kBackupsPath`, and the unfinished file of this copy.
   * @param scratch Where the folder is listed.
   */
  void RemoveLeftovers(next::CardFolder &scratch);

  /**
   * @brief Ends the copy as failed: closes its files, removes what it wrote, and records why.
   * @param failure Why.
   * @param now The time in seconds.
   */
  void Fail(const JobFailure &failure, double now);

  /**
   * @brief Closes the copy once its source is read whole, checks its bytes against the source's, and begins its last step (`Place()`).
   * @param now The time in seconds.
   */
  void Complete(double now);

  /**
   * @brief The copy's last step: asks for the copy to take the target's place while no drive holds the disk, and ends the copy by the answer.
   *
   * The answer may take ticks, so each tick asks again until it comes. A drive that took the disk meanwhile fails the copy with `setup.machine-is-running`: a restore would write over a disk the NeXT uses, and a backup's bytes may come from two moments. A card that refuses the move fails it with `setup.cannot-copy`.
   *
   * @param now The time in seconds.
   */
  void Place(double now);

  /** @brief Leaves the last step, asked or not, so the next copy starts without one. */
  void EndPlacing();

  DiskStore *m_pStore;                          ///< The machine; never null.
  JobRecord m_Record{};                         ///< The record of the copy under way or of the last one; no job at the start.
  TextLine m_Source;                            ///< The file it reads; empty at the start.
  TextLine m_Target;                            ///< The path it takes once whole; empty at the start.
  TextLine m_Writing;                           ///< The path it is written to until then; empty at the start.
  TextLine m_Disk;                              ///< The system's disk, which no drive may hold as the copy takes its place; empty at the start.
  bool m_bWriting = false;                      ///< Whether the target is open, so a failure has a file to remove; `false` at the start.
  bool m_bPlacing = false;                      ///< Whether the source is read whole and the last step is under way (`Place()`); `false` at the start.
  bool m_bPlaceAsked = false;                   ///< Whether the store took the last step's request, so its outcome is what is asked next; `false` at the start.
  std::array<char, kCopyPieceBytes> m_Piece{};  ///< The piece being moved; all `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_
