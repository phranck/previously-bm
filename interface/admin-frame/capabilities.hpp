/**
 * @file capabilities.hpp
 * @brief What the shared interface may offer on this admin: a terminal, the Installer's requests to put something on the card or take it off, the software catalog and the bundled NeXTdimension ROM, each answered from the routes the admin registers.
 *
 * The page is the same on the Python service and on this admin, and it offers
 * the Terminal, the Installer's own actions, the catalog and the ROM only where
 * the backend answering it says it has them
 * (`admin/interface/app/capabilities.js`). Nothing here is
 * written down by hand: each capability is whether one of the admin's sets of
 * routes has the route it stands on (`IsRegistered()`), so a set that comes to
 * register that route turns its capability on with no other change. The
 * setup's member is the list of jobs that set's route takes
 * (`Routes::SetupJobs()`), so the page offers a button for each of them and
 * for no other.
 *
 * | Member     | Route               | What the page offers with it                                      |
 * |------------|---------------------|-------------------------------------------------------------------|
 * | `terminal` | `GET /api/terminal` | The Terminal, whose login opens a shell session on a WebSocket.   |
 * | `software` | `GET /api/software` | The Software module of Preferences, and the catalog the Software folder's Info window reads. |
 * | `dimension_rom` | `GET /api/dimension-rom` | The Config Editor's group about the bundled NeXTdimension ROM. |
 * | `setup`    | `POST /api/setup`   | The Installer's button for each job named, such as `fetch` for a system's Download; `[]` without the route. |
 *
 * As a `StatusPart` the object writes `capabilities` into `GET /api/status` and
 * every answer that carries the status. `GET /api/setup` and the outcomes that
 * carry it write the same member through the same writer (`WriteSetupFields()`
 * in `interface/admin-disks/setup_fields.hpp`), so both answers say the same.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_CAPABILITIES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_CAPABILITIES_HPP_

#include "interface/admin-frame/routes.hpp"
#include "interface/admin-frame/status_part.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <span>
#include <string_view>

namespace prvsly::admin {

/// The route a shell session is opened on, a `GET` that a WebSocket handshake upgrades: `"/api/terminal"`. A set that registers it turns `terminal` on.
inline constexpr std::string_view kPathTerminal = "/api/terminal";

/// The Installer's route: `"/api/setup"`. Its `GET` reads what is on the card (`DiskRoutes`), and a set that registers its `POST`, which asks for something to be installed or removed, names the jobs `setup` lists.
inline constexpr std::string_view kPathSetup = "/api/setup";

/// The software catalog's route: `"/api/software"`. Its `GET` answers the catalog and its `POST` adds or writes over an entry (`SoftwareRoutes`); a set that registers the `GET` turns `software` on.
inline constexpr std::string_view kPathSoftware = "/api/software";

/// The bundled NeXTdimension ROM's route: `"/api/dimension-rom"`. Its `GET` answers what the ROM is and whether its file is on the card, and its `POST` writes it there (`DimensionRomRoutes`); a set that registers the `GET` turns `dimension_rom` on.
inline constexpr std::string_view kPathDimensionRom = "/api/dimension-rom";

/** @brief Whether the admin has a terminal, takes the Installer's requests, has the software catalog and the bundled ROM, read from its sets of routes at every question. */
class Capabilities final : public StatusPart {
public:
  /**
   * @brief The capabilities of an admin's sets of routes.
   * @param sets The sets the frame is given, in any order; neither the span nor the sets are copied, so they outlive the object. They are read only when a capability is asked for, which is at a request, so a set may change in the span after the object is made and is then answered for.
   */
  explicit Capabilities(std::span<Routes *const> sets) : m_Sets(sets) {}

  /**
   * @brief Whether the admin has a terminal.
   * @return `true` if any set has `GET kPathTerminal`, as `TerminalRoutes` has while the NeXT's network runs on SLiRP; `false` otherwise.
   */
  [[nodiscard]] bool Terminal() const;

  /**
   * @brief Whether the admin has the software catalog.
   * @return `true` if any set has `GET kPathSoftware`, as `SoftwareRoutes` has; `false` otherwise.
   */
  [[nodiscard]] bool Software() const;

  /**
   * @brief Whether the admin has the bundled NeXTdimension ROM.
   * @return `true` if any set has `GET kPathDimensionRom`, as `DimensionRomRoutes` has; `false` otherwise.
   */
  [[nodiscard]] bool DimensionRom() const;

  /**
   * @brief The jobs the Installer may ask for.
   * @return The `Routes::SetupJobs()` of the first set that has `POST kPathSetup`; empty where no set has it, as for `DiskRoutes` given no `SystemFetcher`.
   */
  [[nodiscard]] std::span<const std::string_view> SetupJobs() const;

  /**
   * @brief Whether the admin takes any of the Installer's requests.
   * @return `true` where `SetupJobs()` names one or more; `false` otherwise.
   */
  [[nodiscard]] bool Setup() const { return !SetupJobs().empty(); }

  /**
   * @brief Writes `capabilities` and its object, `{"terminal": Terminal(), "software": Software(), "dimension_rom": DimensionRom(), "setup": [SetupJobs()...]}`, as a member of an object that is open.
   * @param body The writer, inside the object; it is left there.
   */
  void WriteMember(json::Writer &body) const;

  /**
   * @brief Writes the member into the status (`WriteMember()`).
   * @param body The writer, inside the status's object; it is left there.
   */
  void WriteStatus(json::Writer &body) const override { WriteMember(body); }

private:
  std::span<Routes *const> m_Sets;  ///< The admin's sets of routes; never copied.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_CAPABILITIES_HPP_
