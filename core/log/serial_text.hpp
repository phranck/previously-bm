/**
 * @file serial_text.hpp
 * @brief The log's text on its way to the serial port: each line end as a
 *        terminal reads it, and all of the text, however full the port's
 *        transmit buffer is.
 *
 * The Pi's serial port puts what it is given into a transmit buffer that its
 * interrupt empties, and takes only what fits (Circle's
 * `CSerialDevice::Write()`, `SERIAL_BUF_SIZE`). `SendWhole()` hands the rest
 * over again until all of it is taken, and each call also moves what the
 * buffer holds into the port while the port has room, so the text goes out
 * also on a core whose interrupts are masked. The line ends are written here
 * rather than by the port, so the count the port answers says exactly which
 * bytes it took (`boards/raspberry-pi/log/log_device.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_LOG_SERIAL_TEXT_HPP_
#define PRVSLY_CORE_LOG_SERIAL_TEXT_HPP_

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::serial_text {

/// The bytes one call of the port is given at most: `256`. A line up to
/// about this long reaches the port in one call, which no other core's text
/// cuts into while the buffer has room; a longer one goes in several. The
/// piece lives on the caller's stack, an interrupt's included.
inline constexpr std::size_t kPieceBytes = 256;

/// The line feed in the log's text: `'\n'`.
inline constexpr char kLineFeed = '\n';

/// What the port is given for each `kLineFeed`: `"\n\r"`, a line feed and
/// then a carriage return, the order Circle's `SERIAL_OPTION_ONLCR` sends,
/// which the kernel switches off so these bytes are not doubled
/// (`Kernel::StartLog()`).
inline constexpr std::string_view kLineEnd = "\n\r";

/**
 * @brief Gives all of a piece to the port, again and again until it has
 *        taken the last byte.
 * @tparam Send A callable `int(std::span<const char>)`: it takes bytes from
 *         the front of the span it is given and answers how many, from `0`
 *         to the span's size, or a negative number for an error. An answer
 *         larger than the span counts as all of it.
 * @param piece The bytes.
 * @param send The port.
 * @return `true` once the port took all of it; `false` at its first error,
 *         and the rest is not sent.
 */
template <class Send>
[[nodiscard]] bool SendPiece(std::span<const char> piece, Send &send) {
  while (!piece.empty()) {
    const int taken = send(piece);
    if (taken < 0) {
      return false;
    }
    piece = piece.subspan(std::min(static_cast<std::size_t>(taken), piece.size()));
  }
  return true;
}

/**
 * @brief Sends text to the serial port whole: each `kLineFeed` as
 *        `kLineEnd`, every other byte as it is, in pieces of at most
 *        `kPieceBytes`, each given to the port until it has taken it all
 *        (`SendPiece()`).
 *
 * It returns only once the port has taken the last byte, so while the
 * port's buffer is full the caller waits as long as the port needs to make
 * room.
 *
 * @tparam Send A callable `int(std::span<const char>)` as `SendPiece()`
 *         takes it.
 * @param text The text, any bytes, any length; nothing is sent for none.
 * @param send The port.
 * @return `true` once all of it is sent; `false` at the port's first error,
 *         and the rest of the text is not sent.
 */
template <class Send>
bool SendWhole(std::span<const char> text, Send send) {
  std::array<char, kPieceBytes> piece{};
  std::size_t filled = 0;
  for (const char byte : text) {
    const std::string_view out = byte == kLineFeed ? kLineEnd : std::string_view(&byte, 1);
    if (filled + out.size() > piece.size()) {
      if (!SendPiece(std::span<const char>(piece).first(filled), send)) {
        return false;
      }
      filled = 0;
    }
    std::copy(out.begin(), out.end(), piece.begin() + static_cast<std::ptrdiff_t>(filled));
    filled += out.size();
  }
  return SendPiece(std::span<const char>(piece).first(filled), send);
}

}  // namespace prvsly::serial_text

#endif  // PRVSLY_CORE_LOG_SERIAL_TEXT_HPP_
