/**
 * @file software_routes.hpp
 * @brief The routes of the software catalog, and its folder in the File Viewer's tree.
 *
 * | Method | Path                  | Access    | What it does |
 * |--------|-----------------------|-----------|--------------|
 * | `GET`  | `/api/software`       | `kSession` | The catalog as the machine lists it, which system it boots, the groups and the systems an entry can name, and the shipped entries removed here (`SoftwareAnswer` in `answers.d.ts`). |
 * | `POST` | `/api/software`       | `kSession` | Adds the `entry` sent, or writes over the one `replacing` names; a save that leaves the entry without a cover deletes the covers kept for it. |
 * | `POST` | `/api/software/remove`  | `kSession` | Takes the entry `entry` names out of the catalog, and deletes the covers kept for it. |
 * | `POST` | `/api/software/restore` | `kSession` | Brings the shipped entry `entry` names back as it was shipped. |
 * | `GET`  | `/api/software/cover?entry=&v=` | `kSession` | The cover kept for the entry `entry` names, a JPEG, PNG or GIF of at most `kLargestCoverBytes`, kept by the browser for a day; `404` where none is kept. |
 * | `POST` | `/api/software/lookup`  | `kSession` | Fills in an entry's fields from the archive.org address sent as `address` (`LookUpSoftware()`); nothing is written. |
 * | `POST` | `/api/software/download` | `kSession` | Starts downloading the CD image of the entry `entry` names into the Discs folder (`SoftwareDownloads`). |
 *
 * Every route needs a session, unlike the Python admin's, whose `GET` routes
 * are open. A change answers `200` where it went through and `409` where it did
 * not, `{"ok", "reason", ...the values the reason carries, ...the catalog as it
 * stands afterwards}`, as the Python admin's `_keep_software()`,
 * `_change_software()` and `_download_software()`. A `POST` whose body is not
 * one JSON object is refused `400` with `kReasonUnreadable`. Where the file of
 * changes cannot be read, the catalog is listed as shipped and every change is
 * refused `software.not-readable`. Every listed entry says whether its image
 * is `downloaded`; the listing ends with `download`, what the download running
 * or last run is doing, and `room`, the free bytes where images land or
 * `null`.
 *
 * A lookup answers `{"ok", "reason", ...the values the reason carries}`, as the
 * Python admin's `_look_up_software()`. It runs as a long job (`JobRunner`),
 * and its request is answered once it is done (`LateAnswer`); one runs at a
 * time, and a second asked meanwhile is refused `503` with
 * `kReasonBodiesBusy`. A download answers at once, `download.started` or why
 * not, and runs on as a long job of its own; `GET /api/software` is where it is
 * watched. Without a runner each runs inside its request. The board's log
 * gets one line for each: the host, the status and the outcome, never a body.
 *
 * As a `FolderPart` the set writes the Software folder of `GET /api/files`,
 * after Machines: only where the machine boots a system and the catalog
 * offers anything for it, with one folder for each group that holds such an
 * entry, as the Python admin's `files._software_folder()`. Each entry's `disc`
 * is where its downloaded image stands in the tree, `/Discs/<identifier>.iso`,
 * or `null`.
 *
 * The set knows nothing of the card or the network: the file of changes and
 * the covers come from the `SoftwareStore` it is given, the images go to the
 * `DiscStore`, and requests go through the transports of `SoftwareFetching`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_

#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/no_transport.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/installed_systems.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/late_answer.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-software/disc_store.hpp"
#include "interface/admin-software/software_catalog.hpp"
#include "interface/admin-software/software_download.hpp"
#include "interface/admin-software/software_lookup.hpp"
#include "interface/admin-software/software_store.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The room an answer of the catalog is first written into: `65536` bytes, which doubles while it does not fit.
inline constexpr std::size_t kSoftwareAnswerRoomStart = std::size_t{64} * 1024;

/// The most room an answer of the catalog is given: `8388608` bytes, more than `kSoftwareEntriesMax` and `kSoftwareRemovedMax` entries with every field at its longest take. An answer that does not fit is `500`.
inline constexpr std::size_t kSoftwareAnswerRoomMax = std::size_t{8} * 1024 * 1024;

/// How long the browser keeps a cover: `"private, max-age=86400"`, a day, for the browser alone. A changed cover is asked for under another stamp, so a kept one is never stale.
inline constexpr std::string_view kCoverCacheControl = "private, max-age=86400";

/// The most bytes of the `entry` a cover is asked for with: `64`, `kIdentifierCharactersMax`. A longer one names no entry.
inline constexpr std::size_t kCoverEntryBytesMax = kIdentifierCharactersMax;

/**
 * @brief How the lookups and the downloads reach the web, where they run, and where they are logged.
 *
 * A lookup and a download may run at the same time, each in its own runner,
 * so each has a transport of its own: a transport holds one connection.
 */
struct SoftwareFetching {
  fetch::Transport *lookup_transport = nullptr;    ///< The DNS and TLS of the lookups; `nullptr` by default, a transport that is never ready, so every lookup is `lookup.unreachable`.
  fetch::Transport *download_transport = nullptr;  ///< The DNS and TLS of the downloads; `nullptr` by default, a transport that is never ready, so every download ends `download.failed`.
  JobRunner *lookup_runner = nullptr;              ///< Where a lookup runs; `nullptr` by default, inside its request.
  JobRunner *download_runner = nullptr;            ///< Where a download runs; `nullptr` by default, inside its request.
  LogSink *log = nullptr;                          ///< Where the line about each lookup and download goes; `nullptr` by default, nowhere.
};

/** @brief The routes of the software catalog, over a store. */
class SoftwareRoutes final : public Routes, public FolderPart, public LateAnswer {
public:
  /**
   * @brief The routes over a store, which delete what a download left half written in @p discs.
   * @param store Where the file of changes and the covers are; it outlives the routes.
   * @param discs Where downloaded images land; it outlives the routes.
   * @param systems Which system the machine boots (`DiskRoutes`); it outlives the routes. `nullptr` by default, a machine that boots none, which lists `booted` as `null` and has no Software folder.
   * @param fetching The transports, runners and log of the lookups and downloads; each outlives the routes. None of them by default.
   */
  SoftwareRoutes(SoftwareStore &store, DiscStore &discs, InstalledSystems *systems = nullptr, SoftwareFetching fetching = {})
      : m_pStore(&store), m_pSystems(systems), m_Fetching(fetching), m_Downloads(discs) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for the routes of the table in this file's head; `kNone` for anything else, another method on those paths too.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   *
   * Every answer but a refusal of the request itself goes out as a body
   * lent to it; where all `kJsonBodiesMax` are lent, the request is answered
   * `503` with `kReasonBodiesBusy` before anything is changed.
   *
   * @param request The request.
   * @param answer Where the answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Writes the Software folder, where the machine boots a system and the catalog offers anything for it; nothing otherwise.
   * @param entries The writer, inside the root's array of entries; it is left there.
   */
  void WriteFolders(json::Writer &entries) override;

  /**
   * @brief Whether the lookup a connection waits for is done.
   * @return `true` once it is; `false` while it runs.
   */
  [[nodiscard]] bool Ready() const override { return !m_bLookupRunning; }

  /**
   * @brief Writes the answer of the lookup that is done.
   * @param answer A fresh answer.
   */
  void Write(Answer &answer) override;

  /** @brief Takes note that nobody waits for the lookup's answer any more, so another lookup may begin. */
  void Dropped() override { m_bLookupAwaited = false; }

private:
  /** @brief A long job that is one step of the routes. */
  class RoutesJob final : public Job {
  public:
    /// The step: a member function of the routes without parameters.
    using Step = void (SoftwareRoutes::*)();

    /**
     * @brief A job over the routes.
     * @param routes The routes; they outlive the job.
     * @param step What the job does.
     */
    RoutesJob(SoftwareRoutes &routes, Step step) : m_pRoutes(&routes), m_Step(step) {}

    /** @brief Does the step. */
    void Work() override { (m_pRoutes->*m_Step)(); }

  private:
    SoftwareRoutes *m_pRoutes;  ///< The routes; never null.
    Step m_Step;                ///< What the job does; set by the constructor.
  };

  /**
   * @brief The transport of the lookups.
   * @return `SoftwareFetching::lookup_transport`, or one that is never ready.
   */
  [[nodiscard]] fetch::Transport &LookupTransport();

  /**
   * @brief The transport of the downloads.
   * @return `SoftwareFetching::download_transport`, or one that is never ready.
   */
  [[nodiscard]] fetch::Transport &DownloadTransport();

  /**
   * @brief Answers `POST /api/software/lookup`: begins the lookup, and answers at once where it has ended by the time its runner returns, or leaves the answer to it otherwise (`Answer::Await()`).
   * @param body The request's body, an object.
   * @param answer Where the answer goes.
   */
  void AnswerLookup(const json::Value &body, Answer &answer);

  /**
   * @brief Writes the answer of the lookup that ended, through a body lent to it.
   * @param answer Where the answer goes.
   */
  void SendLookup(Answer &answer);

  /** @brief The lookup's job: asks archive.org about `m_LookupAddress`, keeps what it answered, and logs its reason. */
  void LookUp();

  /**
   * @brief Answers `POST /api/software/download`: starts the download of the entry the body names, and begins its job.
   * @param body The request's body, an object.
   * @param answer Where the answer goes.
   */
  void AnswerDownload(const json::Value &body, Answer &answer);

  /** @brief The download's job: downloads the image `SoftwareDownloads::Start()` started, and logs its host, status and outcome. */
  void Download();

  /**
   * @brief Writes the catalog as `GET /api/software` answers it, as the Python admin's `_software()`.
   * @param body The answer's object, open.
   * @param overlay What is changed; nothing for a file that is absent or cannot be read.
   */
  void WriteListing(json::Writer &body, const SoftwareOverlay &overlay);

  /**
   * @brief Writes a line to the log, where the routes have one.
   * @param line The line.
   */
  void Log(std::string_view line) const;

  /** @brief The file of changes as the store holds it, or why it cannot be read. */
  struct StoredOverlay {
    std::optional<SoftwareOverlay> overlay{};  ///< What is changed: none for an absent file; `std::nullopt` where it cannot be read, the default.
    std::string_view detail{};                 ///< Why it cannot be read: `kDetailCannotRead`, `kDetailNotACatalog` or `kDetailEntryBroken`; empty where it reads.
  };

  /**
   * @brief Reads the file of changes.
   * @return What it says, or why it cannot be read.
   */
  [[nodiscard]] StoredOverlay ReadOverlay();

  /**
   * @brief Which system the machine boots.
   * @return Its identifier; none without `InstalledSystems` or where it boots none.
   */
  [[nodiscard]] std::optional<std::string_view> Booted();

  /**
   * @brief Answers a `POST` that changes the catalog.
   * @param path Which of the three.
   * @param body The request's body, an object.
   * @param answer Where the answer goes.
   */
  void AnswerChange(std::string_view path, const json::Value &body, Answer &answer);

  /**
   * @brief Answers `GET /api/software/cover`.
   * @param query The request's query.
   * @param answer Where the answer goes.
   */
  void AnswerCover(std::string_view query, Answer &answer);

  /**
   * @brief Sends `m_Draft` as the answer's body, through a body lent to it.
   * @param lease The body, taken for this answer.
   * @param answer Where the answer goes; `503` with `kReasonBodiesBusy`, and the body given back, where it cannot hold the draft.
   */
  void SendDraft(BodyLeases<HeldBytesBody, kJsonBodiesMax>::Lease &lease, Answer &answer);

  SoftwareStore *m_pStore;                                ///< Where the file of changes and the covers are; never null.
  InstalledSystems *m_pSystems;                           ///< Which system the machine boots; `nullptr` by default, which boots none.
  SoftwareFetching m_Fetching;                            ///< The transports, runners and log; set by the constructor.
  fetch::NoTransport m_NoTransport{};                     ///< The transport where `m_Fetching` names none.
  SoftwareDownloads m_Downloads;                          ///< The one download that may run, and what came of the last; set by the constructor.
  RoutesJob m_LookupJob{*this, &SoftwareRoutes::LookUp};      ///< The lookup's job.
  RoutesJob m_DownloadJob{*this, &SoftwareRoutes::Download};  ///< The download's job.
  std::optional<std::string> m_LookupAddress{};           ///< What the lookup running or last run was sent as `address`; none where it was no string, and at the start.
  LookupResult m_LookupResult{};                          ///< What the lookup last run answered; empty at the start.
  bool m_bLookupRunning = false;                          ///< Whether a lookup runs; `false` at the start.
  bool m_bLookupAwaited = false;                          ///< Whether a connection waits for the lookup's answer; `false` at the start.
  BodyLeases<HeldBytesBody, kJsonBodiesMax> m_Bodies{};   ///< The bodies of the answers still going out, listings and covers alike; none lent at the start.
  std::string m_Draft{};                                  ///< Where an answer is written before it is copied into its body; empty at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_
