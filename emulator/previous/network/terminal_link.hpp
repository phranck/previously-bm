/**
 * @file terminal_link.hpp
 * @brief One connection to the NeXT's Telnet, kept on the emulator's thread for the admin's Terminal.
 *
 * SLiRP forwards the machine's port `kTelnetForwardPort` to the NeXT's
 * Telnet (`kForwards` in `slirp_calls.cpp`), and the socket table lets a
 * connection to it from the machine itself reach SLiRP in memory. The socket
 * table and SLiRP belong to the emulator's thread, and the admin answers on
 * another, so the two meet here: the admin asks for the connection to open or
 * close, and writes and reads two rings of `kTerminalRingBytes` bytes; the
 * network's poll (`PollTerminalLink()`) opens and closes the connection and
 * moves the bytes between the rings and the socket. A ring that is full holds
 * the bytes back on the side that writes it, so neither side ever drops one.
 *
 * The functions marked "admin" are called from one thread only, the admin's,
 * and `PollTerminalLink()` from the emulator's.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_TERMINAL_LINK_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_TERMINAL_LINK_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::terminal {

/// The machine's port SLiRP forwards to the NeXT's Telnet, port `23`:
/// `42323`, as Previous's `enet_slirp.c` has it.
inline constexpr int kTelnetForwardPort = 42323;

/// The bytes each ring holds at most: `4096`. A ring that is full holds the
/// writer back until the reader has taken some.
inline constexpr std::size_t kTerminalRingBytes = 4096;

/** @brief Where the connection to the NeXT's Telnet stands. */
enum class LinkState : std::uint8_t {
  kClosed,   ///< No connection, and none asked for; the state at the start. Only now may `OpenLink()` ask for one.
  kOpening,  ///< Asked for, and the emulator's thread has not answered yet.
  kOpen,     ///< Connected: the bytes go both ways.
  kEnded,    ///< The connection could not be made, the NeXT ended it, or SLiRP stopped. It stays so until `CloseLink()` is answered.
};

/**
 * @brief Whether SLiRP runs, so a connection could be had; admin.
 * @return `true` from the network's first poll after SLiRP started until its first poll after SLiRP stopped.
 */
[[nodiscard]] bool LinkAvailable();

/**
 * @brief Asks for a connection to the NeXT's Telnet; admin.
 *
 * The bytes the last connection left in the ring from the NeXT are dropped
 * first. The emulator's thread connects at its next poll.
 *
 * @return `true` once asked; `false` if `LinkStateNow()` is anything but `LinkState::kClosed`, and then nothing changes.
 */
[[nodiscard]] bool OpenLink();

/**
 * @brief Asks for the connection to end; admin.
 *
 * The emulator's thread closes it at its next poll, drops what waits for the
 * NeXT, and `LinkStateNow()` turns `LinkState::kClosed`. Asking while closed
 * changes nothing.
 */
void CloseLink();

/**
 * @brief Where the connection stands; admin.
 * @return One of `LinkState`'s values.
 */
[[nodiscard]] LinkState LinkStateNow();

/**
 * @brief Puts bytes in the ring to the NeXT; admin.
 * @param bytes The bytes, in order; any number.
 * @return How many were taken, from the front of @p bytes: as many as the ring has room for. The rest waits with the caller.
 */
[[nodiscard]] std::size_t SendToNext(std::span<const char> bytes);

/**
 * @brief Takes bytes from the ring from the NeXT; admin.
 * @param out Where they go, oldest first; any size.
 * @return How many were taken: as many as @p out has room for, or all the ring holds if that is fewer.
 */
[[nodiscard]] std::size_t ReceiveFromNext(std::span<char> out);

/**
 * @brief Keeps the connection going; the emulator's thread.
 *
 * The network's poll calls it 200 times a second (`prvsly_next_network_poll`
 * in `slirp_calls.cpp`), and with @p network_started `false` while SLiRP is
 * stopped. It answers what the admin asked, then moves what the NeXT sent
 * into the ring from it as long as that has room, and what waits in the ring
 * to it into the connection as long as the connection takes it. A connection
 * the NeXT ended, one that broke, and one SLiRP's stop leaves behind turn
 * `LinkState::kEnded`.
 *
 * @param network_started Whether SLiRP runs.
 */
void PollTerminalLink(bool network_started);

}  // namespace prvsly::terminal

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_TERMINAL_LINK_HPP_
