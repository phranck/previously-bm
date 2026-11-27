/**
 * @file host_network.hpp
 * @brief The desktop simulator's network: the host's own sockets for the
 *        NeXT's TCP and UDP, the host's DNS server, and work in the
 *        background on a thread of its own.
 *
 * `host/networking.h`'s calls never wait but to connect, which the emulator
 * does in the background (`RunInBackground()`); every socket here is used
 * without waiting, as the Pi's are. A connection or a UDP handle is the
 * host's socket. `boards/desktop/simulator/host_entry.cpp` passes each
 * `prvsly_tcp_*`, `prvsly_udp_*`, `prvsly_dns_server()` and
 * `prvsly_run_in_background()` call on to the function here; the NeXT's
 * socket table (`emulator/previous/sockets/socket_table.cpp`) makes them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_NETWORK_HOST_NETWORK_HPP_
#define PRVSLY_BOARDS_DESKTOP_NETWORK_HOST_NETWORK_HPP_

#include "host/networking.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::desktop {

/// `TcpConnect()`'s answer when it can't connect, as the host can't make a
/// socket or the connection fails: `PRVSLY_SOCKET_FAILED`, `-1`.
inline constexpr int kCannotConnect = PRVSLY_SOCKET_FAILED;
/// `TcpConnect()`'s answer when there is no such host or port, as
/// `getaddrinfo()` finds no IPv4 address for them:
/// `PRVSLY_SOCKET_NO_SUCH_HOST`, `-2`.
inline constexpr int kNoSuchHost = PRVSLY_SOCKET_NO_SUCH_HOST;
/// A call's answer when the connection or socket is closed or broken:
/// `PRVSLY_SOCKET_FAILED`, `-1`, from `TcpReceive()`, `TcpSend()`,
/// `UdpOpen()` and `UdpSend()`.
inline constexpr int kBroken = PRVSLY_SOCKET_FAILED;
/// What a socket that is not open has for a descriptor: `-1`. A listener
/// holds it before it listens, and `CloseSocket()` leaves it alone.
inline constexpr int kNoSocket = -1;

/** @brief A socket listening on the loopback, and the port it listens on. */
struct LoopbackListener {
  /// The listening socket, `0` or more once made; `kNoSocket` by default.
  int socket = kNoSocket;
  /// The port it listens on, `1` to `65535` once listening; `0` by default.
  std::uint16_t port = 0;
};

/** @brief A connection a listening socket accepted, and where it came from. */
struct AcceptedConnection {
  /// The connected socket, `0` or more; `kNoSocket` by default.
  int connection = kNoSocket;
  /// The peer's IPv4 address, in host byte order, any; `0` by default.
  std::uint32_t source = 0;
};

/**
 * @brief Keeps a send to a connection the peer closed from stopping the program.
 *
 * Where the host has `SO_NOSIGPIPE`, as macOS has, the connection gets it;
 * where it has `MSG_NOSIGNAL`, as Linux has, `TcpSend()` passes that and the
 * call does nothing. `TcpConnect()` calls it for its connection, and a server
 * calls it for each connection it accepts.
 *
 * @param connection A host socket, `0` or more.
 */
void PreventSigpipe(int connection);

/**
 * @brief Connects over TCP, waiting for it.
 *
 * Only on a thread of its own: the socket table runs it in the background
 * (`RunConnect` through `RunInBackground()`). Where the host has
 * `SO_NOSIGPIPE`, as macOS has, the connection gets it, so a send to a
 * closed connection fails rather than stopping the program.
 *
 * @param host The host's name or IPv4 address, as `getaddrinfo()` takes it;
 *        the socket table passes the NeXT's destination as dotted text.
 * @param port The port, as decimal text, or a service's name.
 * @return The connection, the host's socket, `0` or more; `kCannotConnect`
 *         or `kNoSuchHost`.
 */
int TcpConnect(const char *host, const char *port);

/**
 * @brief Takes what a connection received, without waiting.
 * @param connection The connection; any other number counts as broken.
 * @param buffer Where it goes, its size the most taken. The socket table
 *        passes `2048` bytes (`kReadAheadBytes`); an empty one reads
 *        nothing.
 * @return The bytes received, from `1` to the buffer's size; `0` if none
 *         came just now, the call was interrupted or the buffer is empty,
 *         as the Pi answers; or `kBroken` if the
 *         connection is broken, and also when the other end closed it.
 */
int TcpReceive(int connection, std::span<std::byte> buffer);

/**
 * @brief Sends over a connection, without waiting.
 * @param connection The connection; any other number counts as broken.
 * @param data What to send, any bytes; none sends nothing.
 * @return The bytes taken, from `0` to the size of @p data: `0` for no
 *         data and when none could go just now, which fails the NeXT's send
 *         with `EAGAIN`; or `kBroken`.
 */
int TcpSend(int connection, std::span<const std::byte> data);

/**
 * @brief Ends a connection's sending, and keeps it for receiving.
 *
 * The host sends its FIN after what was sent before. A connection that is
 * broken meanwhile shows that at the next `TcpReceive()`.
 *
 * @param connection The connection; any other number is left alone, and a
 *        second call does nothing.
 */
void TcpShutdown(int connection);

/**
 * @brief Closes a connection or a UDP socket.
 *
 * The socket table closes one when the NeXT closes its socket, when it
 * broke, and when it was made for a socket the NeXT closed meanwhile.
 *
 * @param socket It, any host socket from `0` up; one below `0` is none and
 *        is left alone.
 */
void CloseSocket(int socket);

/**
 * @brief Makes a socket that listens on the loopback, `127.0.0.1`, and
 *        accepts without waiting.
 *
 * The admin's listener (`HostListener` in
 * `boards/desktop/admin/host_peer.hpp`) and the live page's server
 * (`LiveServer` in `boards/desktop/live/live_server.hpp`) listen this way.
 * The socket takes its port even while an earlier one's connections still
 * close (`SO_REUSEADDR`), so a simulator started again gets its port at once.
 *
 * @param port The port; `0` for any port that is free, which the answer
 *        names.
 * @param backlog The most connections kept waiting until they are accepted,
 *        from `1` up.
 * @return The socket and its port; `std::nullopt` if the socket cannot be
 *         made, bound or put to listen, as when another socket listens on
 *         @p port.
 */
[[nodiscard]] std::optional<LoopbackListener> ListenOnLoopback(std::uint16_t port, int backlog);

/**
 * @brief Takes one connection waiting on a listening socket, without waiting
 *        for one.
 *
 * The connection gets `PreventSigpipe()`, and `TcpReceive()` and `TcpSend()`
 * use it without waiting.
 *
 * @param listener The listening socket, from `ListenOnLoopback()`.
 * @return The connection, which the caller closes (`CloseSocket()`);
 *         `std::nullopt` if none is waiting or the host's `accept()` fails.
 */
[[nodiscard]] std::optional<AcceptedConnection> AcceptWaiting(int listener);

/**
 * @brief Makes a UDP socket, for the NeXT's DNS and whatever else it sends.
 * @return It, the host's socket, `0` or more, or `kBroken`.
 */
int UdpOpen();

/** @brief Where a datagram goes or came from. */
struct UdpAddress {
  /// The IPv4 address, any, in network byte order; `0` by default.
  std::uint32_t ip = 0;
  /// The port, in host byte order, `0` to `65535`; `0` by default.
  /// `UdpSend()` keeps its low 16 bits, so a larger one wraps.
  unsigned port = 0;
};

/**
 * @brief Sends a datagram, without waiting.
 * @param handle The socket, from `UdpOpen()`; any other one is an error.
 * @param to Where to.
 * @param data The datagram, any bytes; none sends nothing.
 * @return The bytes sent; `0` for an empty datagram and for one that
 *         can't go just now, which the socket table counts as sent and
 *         dropped; or `kBroken` on an error.
 */
int UdpSend(int handle, UdpAddress to, std::span<const std::byte> data);

/**
 * @brief Takes a datagram that has arrived, without waiting.
 * @param handle The socket, from `UdpOpen()`; any other one is an error.
 * @param buffer Where it goes, its size the most taken; the socket table
 *        passes `2048` bytes (`kOutsideDatagramBytes`). The host's
 *        `recvfrom()` drops the rest of a longer datagram.
 * @param from Where its sender's address goes; written only with a
 *        datagram.
 * @return Its length, from `0` up to the buffer's size; `0` also if none
 *         has arrived or the call was interrupted; or `kBroken` on an error.
 */
int UdpReceive(int handle, std::span<std::byte> buffer, UdpAddress &from);

/**
 * @brief The first name server a resolv.conf names.
 * @param text The file, any text; lines end at `'\n'`. A line counts whose
 *        first word, after blanks (`kBlanks`), is `nameserver` and whose
 *        rest, without the blanks around it, is an IPv4 address; any other
 *        line, one naming an IPv6 server, and one with a comment after the
 *        address, is passed over.
 * @return The address of the first such line, in network byte order, or
 *         `std::nullopt` without one.
 */
[[nodiscard]] std::optional<std::uint32_t> NameServerIn(std::string_view text);

/**
 * @brief The host's DNS server, from `/etc/resolv.conf`.
 *
 * `prvsly_dns_server()` gives it to SLiRP, which takes it as the NeXT's DNS
 * server (`emulator/previous/network/slirp_calls.cpp`).
 *
 * @return The first name server in the file's first `65536` bytes
 *         (`kResolvConfBytesMax`), as `NameServerIn()` reads it; or
 *         `std::nullopt` without one, as without the file.
 */
[[nodiscard]] std::optional<std::uint32_t> HostNameServer();

/**
 * @brief Runs a function once on a thread of its own, which nothing waits for.
 *
 * The socket table connects this way (`prvsly_run_in_background()`).
 *
 * @param function The function, not `NULL`.
 * @param argument What it gets, any, passed on as it is.
 * @return `true` once the thread runs; `false` if the host can't start one,
 *         and then the function never runs, and the socket table fails the
 *         NeXT's connect with `ENETUNREACH`.
 */
bool RunInBackground(void (*function)(void *), void *argument);

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_NETWORK_HOST_NETWORK_HPP_
