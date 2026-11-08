/**
 * @file dimension_rom_routes.hpp
 * @brief The NeXTdimension ROM's provenance and its installation on the card.
 *
 * `GET /api/dimension-rom` reports the pinned image, its source, its digest and
 * whether the card holds it. `POST /api/dimension-rom` writes that image to
 * `roms/ND_step1_v43.BIN` through the listed-file store's whole-file rule.
 * The file itself is downloaded at `/api/file/dimension-rom`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_LISTED_FILES_DIMENSION_ROM_ROUTES_HPP_
#define PRVSLY_INTERFACE_ADMIN_LISTED_FILES_DIMENSION_ROM_ROUTES_HPP_

#include "interface/admin-frame/json_bodies.hpp"
#include "interface/admin-frame/routes.hpp"
#include "interface/admin-listed-files/listed_file_store.hpp"

namespace prvsly::admin {

/** @brief The NeXTdimension ROM's metadata and installation routes. */
class DimensionRomRoutes final : public Routes {
public:
  /**
   * @brief Gives the routes their store and response bodies.
   * @param store Where the ROM is read and replaced.
   * @param bodies The JSON response bodies; it outlives the routes.
   */
  DimensionRomRoutes(ListedFileStore &store, JsonBodies &bodies) : m_pStore(&store), m_pBodies(&bodies) {}

  /**
   * @brief Whether a request is the metadata read or the install.
   * @param method The request's method.
   * @param path The request's path without its query.
   * @return `kSession` for GET or POST `/api/dimension-rom`, otherwise `kNone`.
   */
  [[nodiscard]] RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Reports or installs the pinned ROM.
   * @param request The request, with no query or body.
   * @param answer Where the JSON answer goes.
   */
  void Handle(const Request &request, Answer &answer) override;

private:
  /**
   * @brief Writes the current metadata after opening the ROM to see if it exists.
   * @param answer Where the answer goes.
   */
  void Show(Answer &answer);

  ListedFileStore *m_pStore;  ///< Where the ROM is kept; never null.
  JsonBodies *m_pBodies;      ///< The metadata responses available; never null.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_LISTED_FILES_DIMENSION_ROM_ROUTES_HPP_
