/**
 * @file card_file_body.hpp
 * @brief A file on the card as the body of an answer, read piece by piece.
 *
 * The test loop reads the log this way, and the admin a picture that was
 * kept. The log is a file the kernel keeps open to append to, and it grows
 * while it is read, so the body has the size the file had when it was
 * opened and never reads past it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_FILE_BODY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_FILE_BODY_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-frame/body_source.hpp"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The body of an answer that is a file on the card. */
class CardFileBody final : public admin::BodySource {
public:
  /**
   * @brief Opens a file and takes its size as the body's.
   * @param path The file's path on the card, from its root, no longer than `card::kPathBytes` with the volume.
   * @return `true` if it opened, and then the body is that file from its start; `false` if not, and then the body is empty. Opening again starts a new body.
   */
  [[nodiscard]] bool Open(std::string_view path);

  /**
   * @brief How many bytes the body has.
   * @return The file's size when `Open()` opened it; `0` by default, after a failed `Open()` and after `Release()`.
   */
  [[nodiscard]] std::size_t Size() const override { return m_nSize; }

  /**
   * @brief Reads a piece of the file.
   *
   * Sequential reads keep the current descriptor and position. A changed offset
   * uses the file's checked `Seek()` directly, without reading or reopening the
   * bytes before it.
   *
   * @param offset Where the piece starts, from `0` to `Size()`.
   * @param out Where the piece goes.
   * @return The bytes read, at most the size of @p out and at most what is left of `Size()` after @p offset; `0` if the file cannot be positioned or read, which ends the answer.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override;

  /**
   * @brief Closes the file and resets path, size and position for the next lease.
   *
   * A close failure is deliberately not reported to an HTTP response that was
   * already completed or aborted. The body is reset either way.
   */
  void Release() const override;

private:
  /**
   * @brief Moves directly to a place in the open file.
   * @param offset Where to stand, from `0` to `m_nSize`.
   * @return `true` and `m_nPosition` set to @p offset after a successful seek; `false` otherwise, leaving its previous position untouched.
   */
  [[nodiscard]] bool MoveTo(std::size_t offset) const;

  mutable std::array<char, card::kPathBytes> m_Path{};  ///< The file's path and its NUL; all `0` until `Open()` and after `Release()`.
  mutable std::size_t m_nSize = 0;                      ///< The body's bytes; `0` by default and after release.
  // Reading and releasing move the file's position and lifecycle, not the bytes
  // a caller sees, so `Read()` and `Release()` stay const.
  mutable card::File m_File;                    ///< The file, open at `m_nPosition` between reads; closed at the start and after release.
  mutable std::size_t m_nPosition = 0;          ///< Where `m_File` stands; `0` by default and after open or release.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_FILE_BODY_HPP_
