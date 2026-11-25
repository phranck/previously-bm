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
 *
 * Every route needs a session, unlike the Python admin's, whose `GET` routes
 * are open. A change answers `200` where it went through and `409` where it did
 * not, `{"ok", "reason", ...the values the reason carries, ...the catalog as it
 * stands afterwards}`, as the Python admin's `_keep_software()` and
 * `_change_software()`. A `POST` whose body is not one JSON object is refused
 * `400` with `kReasonUnreadable`. Where the file of changes cannot be read, the
 * catalog is listed as shipped and every change is refused
 * `software.not-readable`. The catalog's listing has none of the Python
 * admin's `downloaded`, `download` and `room`, which belong to the downloads
 * this program does not have.
 *
 * As a `FolderPart` the set writes the Software folder of `GET /api/files`,
 * after Machines: only where the machine boots a system and the catalog
 * offers anything for it, with one folder for each group that holds such an
 * entry, as the Python admin's `files._software_folder()`.
 *
 * The set knows nothing of the card: the file of changes and the covers come
 * from the `SoftwareStore` it is given.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_

#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/installed_systems.hpp"
#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-software/software_catalog.hpp"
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

/** @brief The routes of the software catalog, over a store. */
class SoftwareRoutes final : public Routes, public FolderPart {
public:
  /**
   * @brief The routes over a store.
   * @param store Where the file of changes and the covers are; it outlives the routes.
   * @param systems Which system the machine boots (`DiskRoutes`); it outlives the routes. `nullptr` by default, a machine that boots none, which lists `booted` as `null` and has no Software folder.
   */
  explicit SoftwareRoutes(SoftwareStore &store, InstalledSystems *systems = nullptr) : m_pStore(&store), m_pSystems(systems) {}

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

private:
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
  BodyLeases<HeldBytesBody, kJsonBodiesMax> m_Bodies{};   ///< The bodies of the answers still going out, listings and covers alike; none lent at the start.
  std::string m_Draft{};                                  ///< Where an answer is written before it is copied into its body; empty at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_SOFTWARE_ROUTES_HPP_
