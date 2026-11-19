/**
 * @file p157_routes.hpp
 * @brief The measurement routes of #157: a disk image larger than 2 GiB with known blocks, made, read and removed on the card.
 *
 * Only the measurement branch has them. The image is `kP157ImagePath`, of
 * `kP157ImageBlocks` blocks of `kP157BlockBytes`, and holds a known byte in
 * whole blocks below and above 2 GiB, so a NeXT that copies one block onto
 * another shows where its reads and writes landed:
 *
 * | Route                               | What it does                                                    |
 * |-------------------------------------|-----------------------------------------------------------------|
 * | `POST /api/test/p157-image/create`  | Makes the image: block `0` of `kP157FirstByte`, block `kP157HighBlock` of `kP157HighByte`, the last block of `kP157LastByte`; `503 p157.image-not-made` where it cannot. |
 * | `POST /api/test/p157-image/remove`  | Removes the image; `503 p157.image-not-removed` where one stays. |
 * | `GET /api/test/p157-image/blocks`   | `{"blocks":[{"block":0,"first":67,"uniform":true},...]}` for blocks `0`, `kP157CopyBlock`, `kP157HighBlock` and the last; `503 p157.image-unreadable` where it cannot be read. |
 *
 * Every route needs a session. A read of the blocks goes to the card, past
 * what Previous holds in its own buffers, so it is asked for while the NeXT
 * is switched off.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_P157_ROUTES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_P157_ROUTES_HPP_

#include "interface/admin-frame/routes.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly {

/// The image's path on the card: `"/disks/p157-large.img"`.
inline constexpr std::string_view kP157ImagePath = "/disks/p157-large.img";
/// The bytes of one SCSI block: `512`.
inline constexpr std::uint64_t kP157BlockBytes = 512;
/// The image's blocks: `4198400`, 2 GiB and 2 MiB.
inline constexpr std::uint64_t kP157ImageBlocks = 4198400;
/// The block above 2 GiB that holds `kP157HighByte`: `4196352`, 2 GiB and 1 MiB.
inline constexpr std::uint64_t kP157HighBlock = 4196352;
/// The block the NeXT copies `kP157HighBlock` onto, which shows whether its read above 2 GiB came from there: `1`.
inline constexpr std::uint64_t kP157CopyBlock = 1;
/// The byte block `0` is made of: `'C'`; the NeXT copies block `0` onto `kP157HighBlock`.
inline constexpr char kP157FirstByte = 'C';
/// The byte `kP157HighBlock` is made of before the NeXT writes there: `'A'`.
inline constexpr char kP157HighByte = 'A';
/// The byte the last block is made of, which gives the file its whole size: `'D'`.
inline constexpr char kP157LastByte = 'D';

/** @brief The measurement routes of #157 (the table of the file). */
class P157Routes final : public admin::Routes {
public:
  P157Routes() = default;

  /**
   * @brief Which routes the set has.
   * @param method The request's method.
   * @param path The request's path.
   * @return `kSession` for the three routes of the file's table; `kNone` for any other.
   */
  [[nodiscard]] admin::RouteAccess AccessOf(http::Method method, std::string_view path) const override;

  /**
   * @brief Answers a route of the set.
   * @param request The request.
   * @param answer Where the answer goes: `{"ok":true}`, the blocks, or a refusal of the file's table.
   */
  void Handle(const admin::Request &request, admin::Answer &answer) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_TEST_P157_ROUTES_HPP_
