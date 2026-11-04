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
   * @return `true` if the file opened, and then the body is that file from its start; `false` if not, and then the body is empty. Opening again starts a new body.
   */
  [[nodiscard]] bool Open(std::string_view path);

  /**
   * @brief How many bytes the body has.
   * @return The file's size when `Open()` opened it; `0` by default and after a failed `Open()`.
   */
  [[nodiscard]] std::size_t Size() const override { return m_nSize; }

  /**
   * @brief Reads a piece of the file.
   *
   * The connection asks for the pieces in order, and the file is read on from
   * where the last piece ended. A piece at another place reads the file again
   * from its start up to that place, which the card is slow at, so it is for
   * the one case it happens in: a request for the body again.
   *
   * @param offset Where the piece starts, from `0` to `Size()`.
   * @param out Where the piece goes.
   * @return The bytes read, at most the size of @p out and at most what is left of `Size()` after @p offset; `0` if the file cannot be read, which ends the answer.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override;

private:
  /**
   * @brief Opens the file again and moves to a place in it.
   * @param offset Where to stand, from `0` to `m_nSize`; the file is read up to it into @p scratch.
   * @param scratch Where the bytes before @p offset go and are dropped, any size; empty makes the move fail unless @p offset is `0`.
   * @return `true` if the file stands at @p offset.
   */
  [[nodiscard]] bool MoveTo(std::size_t offset, std::span<char> scratch) const;

  std::array<char, card::kPathBytes> m_Path{};  ///< The file's path and its NUL; all `0` until `Open()` has run.
  std::size_t m_nSize = 0;                      ///< The body's bytes; `0` by default.
  // Reading moves the file's position and nothing a caller can see: the same
  // bytes come back for the same offset, so `Read()` stays `const`.
  mutable card::File m_File;                    ///< The file, open at `m_nPosition` between two reads; closed at the start.
  mutable std::size_t m_nPosition = 0;          ///< Where `m_File` stands; `0` by default.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_FILE_BODY_HPP_
