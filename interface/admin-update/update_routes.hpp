/**
 * @file update_routes.hpp
 * @brief The routes of the update: what runs and what is published, the notes of the releases, and the install of the newest.
 *
 * | Route                    | What it does                                                                                     |
 * |--------------------------|--------------------------------------------------------------------------------------------------|
 * | `GET /api/update`        | `installed`, `published`, `newer` and `progress`; `?check=1` asks for a lookup behind the answer. |
 * | `GET /api/updates`       | `automatic`, always `false`: the machine looks only when the page asks it to.                     |
 * | `GET /api/update/notes`  | A release's notes, or those of every release newer than the one that runs, and the list of them. |
 * | `POST /api/update`       | Asks for the install of the newest release, which restarts the machine into it.                   |
 *
 * The members are the Python admin's `_update()`, `_updates()`,
 * `_release_notes()` and `_ask_to_update()` in phranck/previously, so the
 * page draws them as it does there. `installed` is the release that runs,
 * `Platform::Version()`. `published` is the newest release the last lookup
 * learned of (`ReleaseUpdate`), `null` before the first answer; `newer` says
 * whether it is newer than the one that runs; `progress` is the install's
 * record, `null` before the first install. Nothing here waits for GitHub:
 * a lookup runs behind the answer, so the answer that asked for it carries
 * what was known before. All four need a session. Pure but for what the
 * update stands on, so `update_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_

#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-update/release_update.hpp"

#include <string_view>

namespace prvsly::admin {

/// The path of the update: `"/api/update"`, read with `GET` and asked with `POST`.
inline constexpr std::string_view kUpdateRoute = "/api/update";

/// The path of whether the machine looks on its own: `"/api/updates"`.
inline constexpr std::string_view kUpdatesRoute = "/api/updates";

/// The path of the releases' notes: `"/api/update/notes"`.
inline constexpr std::string_view kUpdateNotesRoute = "/api/update/notes";

/// The most bytes of a version a request for notes names: `64`. A longer one names none.
inline constexpr std::size_t kNotesVersionBytesMax = 64;

/** @brief The set of routes of the update. */
class UpdateRoutes final : public Routes {
public:
  /**
   * @brief The routes over a machine and what the update stands on.
   * @param platform The machine, as `ReleaseUpdate` reads and restarts it; it outlives the set.
   * @param updating What the update stands on.
   */
  UpdateRoutes(Platform &platform, ReleaseUpdating updating) : m_Update(platform, updating) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `GET` of `kUpdateRoute`, `kUpdatesRoute` and `kUpdateNotesRoute`, and `POST` of `kUpdateRoute`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request; its query holds `check`, or `language`, `since` and `version`.
   * @param answer Where the answer goes: the update's members; `automatic`; the notes (`WriteNotes()`), through a lent body, or `503` with `server.busy` where none is free; or for the `POST` `ok`, `reason` `setup.asked` with `job` `update-tool` and the update's members, or `409` with `ok` `false`, `reason` `setup.one-at-a-time` and the update's members while an install is asked for or runs.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Moves the lookup and the install on (`ReleaseUpdate::Tick()`).
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override { m_Update.Tick(now); }

private:
  /**
   * @brief Writes the update's members: `installed`, `published`, `newer` and `progress`.
   * @param body The writer, inside an object that is open; it is left there.
   */
  void WriteUpdate(json::Writer &body) const;

  /**
   * @brief Answers the notes, as the Python admin's `_release_notes()`.
   * @param query The request's query: `language`, the page's code for its language, English for any other; `since=1` for every release newer than the one that runs as one document, where there is any; `version` for one release, the newest where it names none that is known.
   * @param now The time in seconds on the server's clock, at which a lookup is asked for where no release is known yet.
   * @param answer Where the answer goes: `version`, `notes`, `since`, `versions` (`first` and `last` of each run of `NotesRuns()`), `installed` and `newer` (the versions newer than the one that runs).
   */
  void WriteNotes(std::string_view query, double now, Answer &answer);

  ReleaseUpdate m_Update;  ///< What is known of the releases, and the lookup and install.
  JsonBodies m_Bodies;     ///< The bodies the notes are sent in, which outgrow an answer's own.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_
