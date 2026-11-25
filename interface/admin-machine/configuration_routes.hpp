/**
 * @file configuration_routes.hpp
 * @brief The routes of the machine's configuration: what a draft settles into, the machines on the shelf, the saved configurations, the machine chosen, and what the status says it is set to.
 *
 * `GET /api/machine/settled` answers the Config Editor with the machine a
 * draft settles into and what may be chosen beside it. `GET /api/files`
 * answers the File Viewer with its whole tree: the folders of the parts the
 * set is given to come first (`folder_part.hpp`), in their order, then the
 * Machines folder, with System holding the eleven of the catalogue and User
 * holding the saved configurations once there is one, then the folders of the
 * parts given to come after it, such as Software, as the Python admin's
 * `files.tree()` orders them. `POST /api/machine/save`,
 * `/rename` and `/remove` change the saved configurations. `POST /api/machine` writes the machine chosen into
 * `previous.cfg`, so the emulator runs it from its next start; it starts and
 * stops nothing, and its answer carries what the status says of the file
 * afterwards, as the Python admin's does. As a `StatusPart` the set adds to `GET /api/status`
 * what `previous.cfg` says the machine is set to, what the file says about
 * itself and whether the machine is set up. Every route needs a session.
 *
 * Every answer has the shape and the reasons of the Python admin's
 * (`admin/previously/server.py`, `answers.d.ts`). The set knows nothing of
 * the card: both files come from the `MachineStore` it is given.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_CONFIGURATION_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_CONFIGURATION_ROUTES_HPP_

#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/connection_table.hpp"
#include "interface/admin-frame/folder_part.hpp"
#include "interface/admin-frame/installed_systems.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"
#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-machine/machine_store.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// What the status says where `previous.cfg` is not there or cannot be read: `"no such file"`, as the Python admin's `config.NotReadable` begins.
inline constexpr std::string_view kDetailNoSuchFile = "no such file";

/// The `detail` of an answer about a file that could not be read: `"cannot read"`, as the Python admin's begins.
inline constexpr std::string_view kDetailCannotRead = "cannot read";

/// The `detail` of an answer about a file that could not be written: `"cannot write"`, as the Python admin's begins.
inline constexpr std::string_view kDetailCannotWrite = "cannot write";

/// The most bytes the Machines tree takes as JSON: `131072`. The eleven of the catalogue take 6494, and `kSavedMachinesMax` saved ones with the longest names in four-byte characters about 69000 more. The tree's room starts at this and `kFolderPartBytesMax` for each part.
inline constexpr std::size_t kTreeBytesMax = std::size_t{128} * 1024;

/// The most room the tree is given: `8388608` bytes. The room doubles from its start while the tree does not fit, because a part such as the software catalog has no small bound, and a tree that does not fit this either is answered `500`.
inline constexpr std::size_t kTreeRoomMax = std::size_t{8} * 1024 * 1024;

/// How many trees the routes keep while a connection may still be sending one: `kConnectionSlots`, `16`. A tree is kept anew only when its text differs from the newest, so one still being sent is overwritten only after as many changes.
inline constexpr std::size_t kTreesKept = kConnectionSlots;

/** @brief The routes of the machine's configuration, over a store. */
class ConfigurationRoutes final : public Routes, public StatusPart {
public:
  /**
   * @brief The routes over a store.
   * @param store Where `previous.cfg` and the saved configurations are; it outlives the routes.
   * @param folders The parts whose folders the tree's root holds before Machines, in order; neither the span nor the parts are copied, so they outlive the routes. None by default, which leaves Machines the root's one folder.
   * @param systems What the status asks whether a system's disk is on the machine (`DiskRoutes`); it outlives the routes. `nullptr` by default, which answers that none is.
   * @param after The parts whose folders the tree's root holds after Machines, in order, such as `SoftwareRoutes`; kept like @p folders. None by default.
   */
  explicit ConfigurationRoutes(MachineStore &store, std::span<FolderPart *const> folders = {}, InstalledSystems *systems = nullptr,
                               std::span<FolderPart *const> after = {})
      : m_pStore(&store), m_Folders(folders), m_pSystems(systems), m_After(after) {}

  /**
   * @brief Which routes the set has.
   * @param method The method.
   * @param path The path.
   * @return `kSession` for `GET /api/machine/settled`, `GET /api/files`, and `POST` to `/api/machine`, `/api/machine/save`, `/api/machine/rename` and `/api/machine/remove`; `kNone` for anything else, another method on those paths too.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   *
   * A `POST` whose body is not one JSON object is refused `400` with
   * `kReasonUnreadable`; an empty body reads as an object with no members,
   * as the Python admin reads it. Every other answer is `200` where it
   * worked and `409` where it did not, `{"ok": ..., "reason": ...}` with the
   * values the reason carries.
   *
   * @param request The request.
   * @param answer Where the answer goes; the tree goes out as a `BodySource`, being larger than an answer's own buffer.
   */
  void Handle(const Request &request, Answer &answer) override;

  /**
   * @brief Adds what `previous.cfg` says the machine is set to, what the file says about itself, and whether the machine is set up.
   *
   * `configuration`: the machine as `WriteDescription()` writes it, with
   * `disk`, the disk it boots or `null`, and `catalogue`, the identifier of
   * the catalogue's machine or the name of the saved configuration the file
   * holds exactly, or `null`. Where the file is not there or cannot be read,
   * `configuration` is `null` and `error` says `kDetailNoSuchFile`; where it
   * is no configuration, `error` is `ConfigProblemText()` of its problem.
   *
   * `file`: `changed_at`, when the store says the file was last written, in
   * seconds since 1970 UTC, or `null` where it does not know;
   * `newer_than_the_machine` and `written_by_us`, both `null`, because
   * nothing on the device records when Previous last read the file or who
   * wrote it last. The page reads `null` as neither.
   *
   * `ready`: `emulator`, `kEmulatorInstalled`; `system`, whether the
   * `InstalledSystems` the routes were given finds a system's disk, `false`
   * without one; `configuration`, whether `configuration` above is a
   * machine; and `set_up`, all three together.
   *
   * @param body The status object, open.
   */
  void WriteStatus(json::Writer &body) const override;

private:
  /** @brief One tree as JSON, and the body it is sent as. */
  struct Tree {
    std::string json{};   ///< The tree; empty until it is made.
    TextBody body{json};  ///< `json`, as the body of an answer.
    bool made = false;    ///< Whether the tree was made; `false` until it is.
  };

  /**
   * @brief Answers `GET /api/machine/settled`.
   * @param query The request's query.
   * @param answer Where the answer goes.
   */
  static void AnswerSettled(std::string_view query, Answer &answer);

  /**
   * @brief Answers `GET /api/files` with the tree made now, or with the one kept from before where the two are the same text.
   *
   * The tree is written whole for every request, because a part's folders
   * change with what it shows, such as the card, which the saved file does
   * not say.
   *
   * @param answer Where the answer goes.
   */
  void AnswerFiles(Answer &answer);

  /**
   * @brief Answers a `POST` that changes the saved configurations.
   * @param path Which of the three.
   * @param body The request's body, an object.
   * @param answer Where the answer goes.
   */
  void AnswerSavedChange(std::string_view path, const json::Value &body, Answer &answer);

  /**
   * @brief Answers `POST /api/machine`.
   * @param body The request's body, an object.
   * @param answer Where the answer goes.
   */
  void AnswerMachine(const json::Value &body, Answer &answer);

  MachineStore *m_pStore;                    ///< Where both files are; never null.
  std::span<FolderPart *const> m_Folders;    ///< The parts whose folders come before Machines; none by default.
  InstalledSystems *m_pSystems;              ///< Whether a system's disk is on the machine; `nullptr` by default, which answers that none is.
  std::span<FolderPart *const> m_After;      ///< The parts whose folders come after Machines; none by default.
  std::array<Tree, kTreesKept> m_Trees{};    ///< The trees made, the newest at `m_nNewest`; none made at the start.
  std::size_t m_nNewest = 0;                 ///< The place of the newest tree in `m_Trees`; `0` at the start.
  std::string m_Draft{};                     ///< Where a tree is written before it is compared with the newest; empty at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_CONFIGURATION_ROUTES_HPP_
