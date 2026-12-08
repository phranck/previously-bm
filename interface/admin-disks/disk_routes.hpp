/**
 * @file disk_routes.hpp
 * @brief The admin's routes about the disks on the card: the state of the systems, the disk the machine boots, the discs in its drives, and copies of a disk; and the folders of the tree of files that are about the card.
 *
 * | Route                     | Body                    | What it does                                                            |
 * |---------------------------|-------------------------|-------------------------------------------------------------------------|
 * | `GET /api/setup`          |                         | The systems, the room left, the job under way and what the admin offers (`setup_fields.hpp`). |
 * | `POST /api/setup`         | `{"do", "system"}`      | The system is fetched and unpacked onto the card, for `do` `fetch` (`system_fetcher.hpp`). |
 * | `POST /api/disk`          | `{"disk"}`              | The machine boots that system's disk.                                   |
 * | `POST /api/disc`          | `{"disc"}`              | The disc goes into the first free drive.                                |
 * | `POST /api/disc/eject`    | `{"slot"}`              | The disc comes out of that drive.                                       |
 * | `POST /api/disk/backup`   | `{"system"}`            | A copy of the system's disk is made (`copy_job.hpp`).                   |
 * | `POST /api/disk/restore`  | `{"system", "backup"}`  | The copy is put back over the system's disk.                            |
 *
 * `POST /api/setup` is there only where the set is given a `SystemFetcher`,
 * and it takes the one job `kJobFetch`, which the setup's `capabilities`
 * names (`SetupJobs()`, `Capabilities`). Any other `do` is answered with
 * `setup.no-such-job`. The copies have routes of their own, and the
 * emulator's jobs have no place on a board whose emulator is its kernel.
 * One job runs at a time, a copy or a fetch, and a second is answered with
 * `setup.one-at-a-time`.
 *
 * Every route needs a session: the frame sees to it, and to the host, the
 * origin and the body's size, before the set is asked. A body holds the keys
 * of its route and no other, or it is answered `400`. The answers are the
 * Python admin's (`admin/interface/answers.d.ts`): an outcome is `ok` with
 * `200` or `409`, its told reason and the values it names, then what `GET
 * /api/status` answers for the disk and disc routes, and what `GET
 * /api/setup` answers for the copies. A system and a copy are looked up in
 * the table and on the card; a name a request sends must be one
 * `IsCardName()` takes before it is looked up, and never reaches a path.
 *
 * The disk and the disc go to the NeXT's settings through the store, which
 * writes them into the settings and `previous.cfg` at the emulator's next
 * tick without a reset, so the NeXT takes them the next time it starts. The
 * answer says what the Python admin says once it has restarted the machine.
 *
 * `GET /api/files` is answered by `ConfigurationRoutes`
 * (`interface/admin-machine/configuration_routes.hpp`), which writes the
 * root and its Machines folder and asks the set, as a `FolderPart`, for the
 * folders before Machines (`files_tree.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_DISK_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_DISK_ROUTES_HPP_

#include "core/next/next_images.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/copy_job.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/first_start.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/system_fetcher.hpp"
#include "interface/admin-frame/capabilities.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/installed_systems.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief The set of routes about the disks, the folders of the tree of files about the card, and whether a system's disk is on it. */
class DiskRoutes final : public Routes, public FolderPart, public InstalledSystems, public FetchStarter {
public:
  /**
   * @brief The routes over a machine.
   * @param store The card and the NeXT's drives; it outlives the set.
   * @param platform The machine whose version the emulator has; it outlives the set.
   * @param status The machine's whole status, which the disk and disc routes' answers carry (`MachineRoutes`); it outlives the set.
   * @param capabilities What the admin's routes offer, which the setup's answers carry; it outlives the set, and is read only at a request, so it may be made after the set.
   * @param fetcher The fetch of a system, which `POST /api/setup` starts; it outlives the set. `nullptr` by default, and then the set has no `POST /api/setup`.
   */
  DiskRoutes(DiskStore &store, const Platform &platform, const StatusPart &status, const Capabilities &capabilities, SystemFetcher *fetcher = nullptr)
      : m_pStore(&store), m_pPlatform(&platform), m_pStatus(&status), m_pCapabilities(&capabilities), m_pFetcher(fetcher), m_Job(store) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for the routes of the table in the file; `kNone` for any other path, `GET /api/files` too, and for another method on one of them.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request; a POST's body is read as the route's keys.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Moves the job under way on: a copy (`CopyJob::Tick()`) or a fetch (`SystemFetcher::Tick()`).
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

  /**
   * @brief The jobs `POST /api/setup` takes.
   * @return `kJobFetch` where the set has a `SystemFetcher`; none otherwise.
   */
  [[nodiscard]] std::span<const std::string_view> SetupJobs() const override;

  /**
   * @brief Writes the folders about the card into the tree's root: Apps, Disks, Discs and Documents (`WriteFileFolders()`).
   * @param entries The writer, inside the root's entries; it is left there.
   */
  void WriteFolders(json::Writer &entries) override;

  /**
   * @brief Whether any system of `kKnownSystems` has its disk on the card, as `GET /api/setup` answers `here` for each (`DiskOf()`), from one listing of the disks folder (`AnySystemOnCard()`).
   * @return `true` at the first system whose disk is there; `false` if none is.
   */
  [[nodiscard]] bool AnySystemHere() override;

  /**
   * @brief The system the machine boots, whatever its disk is named: the one of `kKnownSystems` whose release the version file of the first drive's disk names (`BootingImage()`, `SystemOnBootDisk()`), or else the one whose disk by name (`DiskOf()`) that image is.
   * @return Its identifier, from `kKnownSystems`; none if no drive holds a disk, or the disk is no known system's by either.
   */
  [[nodiscard]] std::optional<std::string_view> BootedSystem() override;

  /**
   * @brief Starts the fetch of the system a card's first start names (`FirstStart`), as `POST /api/setup` does.
   * @param system The system.
   * @param now The time in seconds on the server's clock.
   * @return `true` once the fetch started, or ended at once; `false` without a `SystemFetcher` and while a job runs.
   */
  [[nodiscard]] bool StartFetch(const KnownSystem &system, double now) override;

  /**
   * @brief The record of the fetch under way, or of the last one.
   * @return It; `nullptr` without a `SystemFetcher` and before the first fetch.
   */
  [[nodiscard]] const JobRecord *FetchRecord() const override { return m_pFetcher != nullptr ? m_pFetcher->Record() : nullptr; }

private:
  /** @brief What an outcome says: its reason and the values it names. */
  struct Told {
    std::string_view reason{};                 ///< The told reason; empty by default.
    std::optional<std::string_view> machine;   ///< What was chosen, as `machine`; none by default.
    std::optional<std::int64_t> lines;         ///< The settings the change wrote, as `lines`; none by default.
    std::optional<std::string_view> name;      ///< A system's name, as `name`; none by default.
    std::optional<std::string_view> job;       ///< The job taken, as `job`; none by default.
    bool with_asked = false;                   ///< Whether the outcome hands back what was asked for, as `asked`; `false` by default.
    std::optional<std::string_view> asked;     ///< What was asked for, `null` where it was none `IsCardName()` takes; none by default.

    /**
     * @brief An outcome that names nothing but its reason.
     * @param reason The told reason.
     * @return The outcome.
     */
    [[nodiscard]] static Told Of(std::string_view reason) {
      Told told;
      told.reason = reason;
      return told;
    }

    /**
     * @brief The outcome naming what was chosen.
     * @param value What it was.
     * @return The outcome with `machine`.
     */
    [[nodiscard]] Told Machine(std::string_view value) const {
      Told told = *this;
      told.machine = value;
      return told;
    }

    /**
     * @brief The outcome naming the settings the change wrote.
     * @param count How many.
     * @return The outcome with `lines`.
     */
    [[nodiscard]] Told Lines(std::int64_t count) const {
      Told told = *this;
      told.lines = count;
      return told;
    }

    /**
     * @brief The outcome naming a system.
     * @param value Its name.
     * @return The outcome with `name`.
     */
    [[nodiscard]] Told Name(std::string_view value) const {
      Told told = *this;
      told.name = value;
      return told;
    }

    /**
     * @brief The outcome naming the job taken.
     * @param value The job.
     * @return The outcome with `job`.
     */
    [[nodiscard]] Told Job(std::string_view value) const {
      Told told = *this;
      told.job = value;
      return told;
    }

    /**
     * @brief The outcome handing back what was asked for.
     * @param value What it was, or none for `null`.
     * @return The outcome with `asked`.
     */
    [[nodiscard]] Told Asked(std::optional<std::string_view> value) const {
      Told told = *this;
      told.with_asked = true;
      told.asked = value;
      return told;
    }
  };

  /** @brief What an outcome carries after its told values. */
  enum class Tail : std::uint8_t {
    kStatus,  ///< What `GET /api/status` answers; the default.
    kSetup,   ///< What `GET /api/setup` answers.
  };

  /**
   * @brief The system whose release the version file of the disk the machine boots names (`SystemOnDisk()`), read once for each image.
   *
   * Each read of the image opens it and seeks in it on the card, which for a
   * file deep in a large image walks its chain of clusters, so the answer is
   * kept for the image it was read from and read again only for another one.
   * While a copy runs (`CopyState::kRunning`) the disk may be written, so it
   * is read every time and nothing is kept.
   *
   * @param booting The image of the first drive that holds a disk (`BootingImage()`); not empty.
   * @return The system; `nullptr` if the disk names no known system's release.
   */
  [[nodiscard]] const KnownSystem *SystemOnBootDisk(std::string_view booting);

  /**
   * @brief The record `GET /api/setup` answers as `progress`.
   * @return The record of the job under way or of the last one, the copy's or the fetch's, whichever started later (`JobStarts`); `nullptr` before the first.
   */
  [[nodiscard]] const JobRecord *LastRecord() const;

  /**
   * @brief Whether a job runs, a copy or a fetch.
   * @return `true` while either does.
   */
  [[nodiscard]] bool Busy() const;

  /**
   * @brief Answers `POST /api/setup`.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void AskSetup(const Request &request, Answer &answer);

  /**
   * @brief Answers `GET /api/setup`.
   * @param answer Where the answer goes.
   */
  void ShowSetup(Answer &answer);

  /**
   * @brief Answers `POST /api/disk`.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void BootDisk(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/disc`.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void PutDiscIn(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/disc/eject`.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void TakeDiscOut(const Request &request, Answer &answer);

  /**
   * @brief Answers `POST /api/disk/backup` and `POST /api/disk/restore`.
   * @param kind Which of the two.
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void Copy(CopyKind kind, const Request &request, Answer &answer);

  /**
   * @brief Answers with an outcome: `ok`, the told reason and its values, then the tail.
   * @param ok Whether it went through, which is `200`; `409` otherwise.
   * @param told The reason and its values.
   * @param tail What follows them.
   * @param answer Where the answer goes.
   */
  void Respond(bool ok, const Told &told, Tail tail, Answer &answer);

  DiskStore *m_pStore;          ///< The card and the drives; never null.
  const Platform *m_pPlatform;  ///< The machine; never null.
  const StatusPart *m_pStatus;  ///< The machine's whole status; never null.
  const Capabilities *m_pCapabilities;  ///< What the admin's routes offer; never null.
  SystemFetcher *m_pFetcher;    ///< The fetch of a system; `nullptr` for a set without `POST /api/setup`.
  CopyJob m_Job;                ///< The copy under way, or the last one.
  JobStarts m_Starts;           ///< The clock every job's start is told by.
  JsonBodies m_Bodies{};        ///< The bodies the answers are written into; none lent at the start.
  Listings m_Listings;          ///< Where an answer lists the card's folders.
  next::ImagePath m_ReadImage{};  ///< The image `m_pReadSystem` was read from; empty by default, and while nothing is kept.
  const KnownSystem *m_pReadSystem = nullptr;  ///< The system the version file of `m_ReadImage` names; `nullptr` by default, and for a disk that names none.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_DISK_ROUTES_HPP_
