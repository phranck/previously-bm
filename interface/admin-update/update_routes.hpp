/**
 * @file update_routes.hpp
 * @brief The routes of the update: what runs and what is published, the notes of the releases, and the install of the newest.
 *
 * | Route                     | What it does                                                                                     |
 * |---------------------------|--------------------------------------------------------------------------------------------------|
 * | `GET /api/update`         | `installed`, `published`, `newer` and `progress`; `?check=1` asks for a lookup behind the answer. |
 * | `GET /api/updates`        | `automatic`: whether the machine looks for releases on its own (`UpdateChoice`).                  |
 * | `GET /api/update/notes`   | A release's notes, or those of every release newer than the one that runs, and the list of them. |
 * | `POST /api/update`        | Asks for the install of the newest release, which restarts the machine into it.                   |
 * | `POST /api/updates`       | Keeps `{"automatic": bool}` as the choice, and answers `ok` and the choice as it now stands.      |
 * | `POST /api/updates/look`  | Asks for a lookup behind the answer, and answers `ok` and the choice.                             |
 *
 * The members are the Python admin's `_update()`, `_updates()`,
 * `_release_notes()`, `_ask_to_update()`, `_choose_how_updates_are_found()`
 * and its answer to `/api/updates/look` in phranck/previously, so the page
 * draws them as it does there. While the choice is to look, every `Tick()`
 * hands the time to `ReleaseUpdate::Watch()`; nothing installs on its own.
 *
 * `installed` is the release that runs, `Platform::Version()`. `published` is the newest release the last lookup
 * learned of (`ReleaseUpdate`), `null` before the first answer; `newer` says
 * whether it is newer than the one that runs; `progress` is the install's
 * record, `null` before the first install. Nothing here waits for GitHub:
 * a lookup runs behind the answer, so the answer that asked for it carries
 * what was known before. All six need a session. Pure but for what the
 * update stands on, so `update_routes_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_

#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-update/release_update.hpp"
#include "interface/admin-update/update_choice.hpp"

#include <optional>
#include <string_view>

namespace prvsly::admin {

/// The path of the update: `"/api/update"`, read with `GET` and asked with `POST`.
inline constexpr std::string_view kUpdateRoute = "/api/update";

/// The path of whether the machine looks on its own: `"/api/updates"`.
inline constexpr std::string_view kUpdatesRoute = "/api/updates";

/// The path of the lookup asked for at once: `"/api/updates/look"`, Preferences' Check Now.
inline constexpr std::string_view kUpdatesLookRoute = "/api/updates/look";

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
   * @param choice Where the choice to look on its own is kept; it outlives the set, and is read once, at the first need.
   * @param updating What the update stands on.
   */
  UpdateRoutes(Platform &platform, UpdateChoice &choice, ReleaseUpdating updating) : m_Update(platform, updating), m_pChoice(&choice) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `GET` of `kUpdateRoute`, `kUpdatesRoute` and `kUpdateNotesRoute`, and `POST` of `kUpdateRoute`, `kUpdatesRoute` and `kUpdatesLookRoute`; `kNone` otherwise.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request; its query holds `check`, or `language`, `since` and `version`; the body of `POST /api/updates` holds `automatic`.
   * @param answer Where the answer goes: the update's members; `automatic`; the notes (`WriteNotes()`), through a lent body, or `503` with `server.busy` where none is free; for `POST /api/update` `ok`, `reason` `setup.asked` with `job` `update-tool` and the update's members, or `409` with `ok` `false`, `reason` `setup.one-at-a-time` and the update's members while an install is asked for or runs; for `POST /api/updates` and `kUpdatesLookRoute` `ok` and `automatic` (`AnswerChoice()`, `400` `request.unreadable` for a body without a boolean `automatic`).
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Moves the lookup and the install on (`ReleaseUpdate::Tick()`), and looks on the machine's own while the choice is to look (`ReleaseUpdate::Watch()`).
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now) override;

  /// @brief Record the outcome before the first request. @param result Trial outcome. @param now Server time.
  void ReportTrial(TrialResult result, double now) { m_Update.ReportTrial(result, now); }

private:
  /**
   * @brief Whether the machine looks on its own.
   * @return The choice, read from `m_pChoice` at the first call and kept since; changed only by `POST /api/updates`.
   */
  [[nodiscard]] bool Automatic();

  /**
   * @brief Answers `POST /api/updates`: keeps the choice its body names, as the Python admin's `_choose_how_updates_are_found()`.
   * @param body The request's body.
   * @param answer Where the answer goes: `ok` and `automatic` as it now stands; `409` with `ok` `false` where the choice could not be kept; `400` `request.unreadable` for a body that is no object with a boolean `automatic`.
   */
  void AnswerChoice(std::string_view body, Answer &answer);

  /**
   * @brief Writes `ok` and `automatic` as one object, the page's `UpdatesChosenAnswer`.
   * @param ok Whether what was asked was done.
   * @param body The writer.
   */
  void WriteChosen(bool ok, json::Writer &body);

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

  ReleaseUpdate m_Update;               ///< What is known of the releases, and the lookup and install.
  UpdateChoice *m_pChoice;              ///< Where the choice is kept; never null.
  std::optional<bool> m_Automatic{};    ///< The choice as read or last kept; none until the first need, so the card is read once.
  JsonBodies m_Bodies;                  ///< The bodies the notes are sent in, which outgrow an answer's own.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_UPDATE_ROUTES_HPP_
