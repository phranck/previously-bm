/**
 * @file card_pictures.hpp
 * @brief The kept pictures of the screen on the Pi's card, in `/Documents/Pictures` (`kPicturesFolder`).
 *
 * A picture is written whole into the folder, which is made where it is not
 * there yet, and named for the moment in the Pi's local time, which the
 * network's clock sets (`boards/raspberry-pi/network/clock.hpp`); before the
 * clock is set that moment is early in 1970. A picture is sent back from the
 * card piece by piece (`CardFileBody`), and taken away only if a file of that
 * name is there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_CARD_PICTURES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_CARD_PICTURES_HPP_

#include "boards/raspberry-pi/storage/card_file_body.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-emulator/pictures.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The kept pictures on the card. */
class CardPictures final : public admin::PictureStore {
public:
  /**
   * @brief Writes a picture into the folder under its name for now, replacing one of that name.
   * @param png The picture's file.
   * @return The name; none if the folder cannot be made or the card does not take the whole file, and then nothing of it stays.
   */
  [[nodiscard]] std::optional<std::array<char, admin::kKeptNameBytes>> Keep(std::span<const std::uint8_t> png) override;

  /**
   * @brief A kept picture as the body of an answer, in a body of its own that no other answer is given while its connection reads it.
   * @param name Its name.
   * @return The body over the file, lent until its connection gives it back; `kAbsent` if the card has no such file; `kBusy` if `admin::kBodiesPerConnection` bodies are lent.
   */
  [[nodiscard]] admin::OpenedBody Open(std::string_view name) override;

  /**
   * @brief Takes a kept picture away.
   * @param name Its name.
   * @return `true` if a file of that name was in the folder and the card removed it; a folder of that name is left alone.
   */
  bool Remove(std::string_view name) override;

private:
  /// The bodies the store lends, one per connection the admin keeps: each holds a path of `card::kPathBytes`, `640` bytes, and a FatFs file with its sector buffer of `FF_MAX_SS`, `512` bytes.
  using Bodies = admin::BodyLeases<CardFileBody, admin::kBodiesPerConnection>;

  Bodies m_Bodies;  ///< The bodies lent to answers; none lent at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_EMULATOR_CARD_PICTURES_HPP_
