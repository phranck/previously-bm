/**
 * @file copy_job.hpp
 * @brief The one copy of a disk the admin makes at a time: a disk copied into the folder of copies, or a copy put back over its disk, and the record of how far it is.
 *
 * A disk is two gigabytes and the Pi has little memory, so a copy goes piece
 * by piece, `kCopyPieceBytes` at a time and `kCopyPiecesPerTick` pieces in
 * each step of the admin's server (`Routes::Tick()`), while the admin goes on
 * answering. It is written to its target's path with `kUnfinishedSuffix`
 * after it, its bytes are counted against the source's, and only then does it
 * take the target's place; a copy that fails removes what it wrote, so the
 * disk or the copy that was there stays. Before the first byte the card's
 * free room is asked, and a copy that would leave less than `kSpareBytes` is
 * refused.
 *
 * The record is what the Python admin's helper writes about a job
 * (`setup.Work.reading` in phranck/previously), and `GET /api/setup` answers
 * it as `progress`: the job, its one step, how far the step is, and how it
 * ended. A refusal is a record too, ended at once. Pure but for the store it
 * is given, so `copy_job_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_

#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-json/json_writer.hpp"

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
  [[nodiscard]] CopyState State() const { return m_State; }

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
   * @param now The time in seconds on the server's clock.
   * @param scratch Where the card's folders are listed; its rows are lost.
   */
  void Start(CopyKind kind, const KnownSystem *system, std::string_view backup, double now, next::CardFolder &scratch);

  /**
   * @brief Moves a running copy on by up to `kCopyPiecesPerTick` pieces, and ends it when the source is read whole.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now);

  /**
   * @brief Writes the record as an object, the shape of the Python helper's `setup.Work.reading`.
   * @param out The writer, where a value may go; call it only after a `Start()`.
   */
  void WriteRecord(json::Writer &out) const;

private:
  /** @brief Why a copy did not go through, as the record names it. */
  struct Failure {
    std::string_view reason{};      ///< The told reason, such as `setup.no-room`; empty by default.
    bool with_name = false;         ///< Whether the reason carries the system's `name`; `false` by default.
    bool with_room = false;         ///< Whether it carries `free` and `needed`; `false` by default.
    std::uint64_t free = 0;         ///< The free bytes, for `with_room`; `0` by default.
    std::uint64_t needed = 0;       ///< The bytes the copy needs, for `with_room`; `0` by default.

    /**
     * @brief A failure that names nothing but its reason.
     * @param reason The told reason.
     * @return The failure.
     */
    [[nodiscard]] static Failure Of(std::string_view reason) {
      Failure failure;
      failure.reason = reason;
      return failure;
    }

    /**
     * @brief A failure that names the system's name beside its reason.
     * @param reason The told reason.
     * @return The failure, `with_name`.
     */
    [[nodiscard]] static Failure OfSystem(std::string_view reason) {
      Failure failure = Of(reason);
      failure.with_name = true;
      return failure;
    }
  };

  /**
   * @brief Checks a copy and opens its files.
   * @param backup The copy to put back, for `kRestore`.
   * @param scratch Where the card's folders are listed.
   * @return The reason it cannot start; an empty reason once its files are open.
   */
  [[nodiscard]] Failure Prepare(std::string_view backup, next::CardFolder &scratch);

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
  void Fail(const Failure &failure, double now);

  /**
   * @brief Ends the copy as done once its bytes are counted and it has taken the target's place.
   * @param now The time in seconds.
   */
  void Complete(double now);

  /**
   * @brief A time on the server's clock as the record's whole seconds.
   * @param now The time in seconds.
   * @return Its whole seconds.
   */
  [[nodiscard]] static std::int64_t Seconds(double now);

  /**
   * @brief When the copy ends, as the record's whole seconds, never before the start the record shows.
   *
   * A start moves a record on by a second when the last one started in the same second, so the start can
   * run ahead of the clock; the end follows it.
   * @param now The time in seconds.
   * @return Whole seconds, at least `m_nStartedAt`.
   */
  [[nodiscard]] std::int64_t FinishSeconds(double now) const;

  DiskStore *m_pStore;                          ///< The machine; never null.
  CopyState m_State = CopyState::kNone;         ///< How the copy stands; `kNone` at the start.
  CopyKind m_Kind = CopyKind::kBackUp;          ///< Which way the last copy goes; `kBackUp` at the start.
  const KnownSystem *m_pSystem = nullptr;       ///< Its system; `nullptr` at the start and for one the request did not name.
  TextLine m_Source;                            ///< The file it reads; empty at the start.
  TextLine m_Target;                            ///< The path it takes once whole; empty at the start.
  TextLine m_Writing;                           ///< The path it is written to until then; empty at the start.
  std::uint64_t m_nTotal = 0;                   ///< The source's bytes; `0` at the start.
  std::uint64_t m_nDone = 0;                    ///< The bytes written so far; `0` at the start.
  bool m_bWriting = false;                      ///< Whether the target is open, so a failure has a file to remove; `false` at the start.
  bool m_bChanged = false;                      ///< Whether the copy wrote to the card, which the record lists as a step that changed something; `false` at the start.
  bool m_bUndone = false;                       ///< Whether a failure removed what it wrote; `false` at the start.
  bool m_bOk = false;                           ///< Whether the last copy went through; `false` at the start.
  Failure m_Failure{};                          ///< Why it did not; empty at the start.
  std::int64_t m_nStartedAt = 0;                ///< When the last copy started, in whole seconds, each later than the one before; `0` at the start.
  std::int64_t m_nFinishedAt = 0;               ///< When it ended, in whole seconds; `0` at the start.
  std::array<char, kCopyPieceBytes> m_Piece{};  ///< The piece being moved; all `0` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_COPY_JOB_HPP_
