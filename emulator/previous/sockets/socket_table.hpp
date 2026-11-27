/**
 * @file socket_table.hpp
 * @brief The sockets of the NeXT's network, and what each holds.
 *
 *   127.0.0.1   in memory: a datagram goes straight to the socket bound to
 *               its port; a TCP connection to a listening socket makes a
 *               pair of sockets, each with a ring of bytes the other
 *               writes into
 *   the rest    the machine's TCP and UDP (`host/networking.h`): UDP sends
 *               and receives without waiting; a TCP connection, which can
 *               take seconds, is made in the background
 *               (`prvsly_run_in_background()`), and the socket turns
 *               writable when it is done, as SLiRP's `connect()` expects
 *
 * Nothing waits: whether a socket is ready is asked, never waited for. Only
 * the emulator's thread calls these; the background connections write
 * nothing but their own job, which `Reap()` takes up. Nothing comes in from
 * outside: a listening socket bound to all addresses (SLiRP's forwarding
 * of the machine's ports to the NeXT's) is reached from 127.0.0.1 alone.
 *
 * `socket_calls.cpp` puts BSD's calls on it and keeps the one table there
 * is; `sockets_test.cpp` tests it on the host, with a network of its own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_TABLE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_TABLE_HPP_

#include "core/memory/heap_array.hpp"
#include "emulator/previous/sockets/byte_ring.hpp"
#include "emulator/previous/sockets/socket_calls.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/** @brief An IPv4 address and port, both in network byte order, as `sockaddr_in` keeps them. */
struct SocketAddress {
  /// The address, any; `0`, `INADDR_ANY`, by default. One on 127.0.0.0/8
  /// stays in memory, any other goes to the machine's network.
  std::uint32_t ip = 0;
  /// The port, any; `0` by default, which `Bind()` takes as one to be
  /// chosen and a datagram's destination as none.
  std::uint16_t port = 0;
};

/** @brief What a call gives: a value, or the error `errno` takes. */
struct SocketResult {
  /// The value, where `error` is `0`: a place, a count of bytes, or `0`;
  /// `-1` with an error. `0` by default.
  std::int64_t value = 0;
  /// The `errno` value, or `0`, the default, for none.
  int error = 0;
};

/** @brief A socket's kind, which `Open()` gives and nothing changes. */
enum class SocketKind : std::uint8_t {
  /// TCP: `0`, `SOCK_STREAM`. It connects, listens, and sends and receives
  /// a stream of bytes.
  kStream,
  /// UDP: `1`, `SOCK_DGRAM`. It sends and receives datagrams; connecting
  /// only sets where `Send()` goes without an address.
  kDatagram,
};

/** @brief A connection out being made in the background. */
struct ConnectJob {
  /// The bytes of `"255.255.255.255"` and its NUL: `16`.
  static constexpr std::size_t kAddressBytes = 16;
  /// The bytes of `"65535"` and its NUL, with room to spare: `8`.
  static constexpr std::size_t kPortBytes = 8;

  /// Set by the background task once `result` is: `false` at the start,
  /// `true` once the connection is made or has failed. `Reap()` looks at
  /// nothing else before it.
  std::atomic<bool> done{false};
  /// `prvsly_tcp_connect()`'s: a connection, `0` or more; `-1` when it
  /// couldn't connect, which fails the socket with `ECONNREFUSED`; `-2` for
  /// no such host or port, which fails it with `EHOSTUNREACH`. `-1` at the
  /// start.
  int result = -1;
  /// Where to, as dotted text; empty at the start.
  std::array<char, kAddressBytes> host{};
  /// Its port, as decimal text, host byte order; empty at the start.
  std::array<char, kPortBytes> port{};
};

/** @brief The sockets, by their place: a descriptor's less `PRVSLY_SOCKET_FIRST`. */
class SocketTable {
public:
  /// The sockets there can be: `PRVSLY_SOCKET_COUNT`, `256`. `Open()` fails
  /// with `EMFILE` once all are taken, and so does a connection to
  /// 127.0.0.1, which takes one more for its other end.
  static constexpr std::size_t kSockets = PRVSLY_SOCKET_COUNT;
  /// The datagrams that wait on a socket at most: `32`; more are dropped,
  /// as a full network would, and the sender is told they went.
  static constexpr std::size_t kQueuedDatagrams = 32;
  /// The connections that wait on a listening socket at most: `16`. One
  /// more is refused with `ECONNREFUSED`.
  static constexpr std::size_t kWaitingConnections = 16;

  SocketTable() = default;
  ~SocketTable();
  SocketTable(const SocketTable &) = delete;             ///< One table owns its sockets.
  SocketTable &operator=(const SocketTable &) = delete;  ///< As above.
  SocketTable(SocketTable &&) = delete;                  ///< As above.
  SocketTable &operator=(SocketTable &&) = delete;       ///< As above.

  /**
   * @brief Makes a socket.
   * @param kind Its kind.
   * @return Its place, `0` to `kSockets` less one, the lowest free; or
   *         `EMFILE` when all are taken.
   */
  SocketResult Open(SocketKind kind);

  /**
   * @brief Gives a socket its address.
   * @param socket The socket, its place; any place that is not open fails
   *        with `EBADF`, as in every call below.
   * @param address The address; port `0` for one chosen here, from `49152`
   *        up. A port another socket of its kind has fails with
   *        `EADDRINUSE`.
   * @return `0`, or `EBADF` or `EADDRINUSE`.
   */
  SocketResult Bind(std::size_t socket, SocketAddress address);

  /**
   * @brief Has a TCP socket take connections, up to `kWaitingConnections`
   *        waiting; without a port it gets one from `49152` up.
   * @param socket The socket.
   * @return `0`, or `EBADF` or `EOPNOTSUPP` for a UDP socket.
   */
  SocketResult Listen(std::size_t socket);

  /**
   * @brief Takes a connection that waits, the oldest.
   * @param socket The listening socket.
   * @param peer Where the other end's address goes; left alone on an error.
   * @return The connection's place, or `EBADF`, `EINVAL` for a socket that
   *         doesn't listen, or `EAGAIN` for none.
   */
  SocketResult Accept(std::size_t socket, SocketAddress &peer);

  /**
   * @brief Connects a socket.
   * @param socket The socket.
   * @param address Where to: on 127.0.0.0/8 a socket here listening on its
   *        port, anywhere else the machine's network.
   * @return `0` when connected: a UDP socket's default destination, or
   *         127.0.0.1; `EINPROGRESS` while a connection out is made in the
   *         background; or `EBADF`, `EALREADY` while one is made already,
   *         `EISCONN` for a socket past new, `ECONNREFUSED` with nothing
   *         listening or no room to wait, `EMFILE`, `ENOMEM`, or
   *         `ENETUNREACH` when nothing can be run in the background.
   */
  SocketResult Connect(std::size_t socket, SocketAddress address);

  /**
   * @brief Sends.
   * @param socket The socket.
   * @param data What to send, any number of bytes.
   * @param to A datagram's destination; `nullptr` for where `Connect()`
   *        said. A TCP socket leaves it aside.
   * @return The bytes taken, or `EBADF`, `EAGAIN`, `EPIPE`, `ENOTCONN`,
   *         `EDESTADDRREQ`, `ENOMEM`, `ENETUNREACH`, or the error a
   *         connection failed with. A datagram counts as sent whole even
   *         where nobody takes it or a full queue drops it.
   */
  SocketResult Send(std::size_t socket, std::span<const std::uint8_t> data, const SocketAddress *to);

  /**
   * @brief Takes what arrived.
   * @param socket The socket.
   * @param data Where it goes; a datagram is cut to fit, and the rest of it
   *        is lost.
   * @param from Where the sender's address goes; `nullptr` for nowhere. For
   *        TCP it is the other end's.
   * @return The bytes, `0` at the end of a connection, or `EBADF`, `EAGAIN`,
   *         `ENOTCONN`, or the error a connection failed with.
   */
  SocketResult Receive(std::size_t socket, std::span<std::uint8_t> data, SocketAddress *from);

  /**
   * @brief Ends a TCP connection's sending: the other end reads to its end,
   *        and can still send, which this end reads.
   *
   * A send afterwards fails with `EPIPE`. On 127.0.0.1 the other end reads
   * its end once it has read what was sent before; a connection out ends
   * the sending of the machine's connection (`prvsly_tcp_shutdown()`).
   *
   * @param socket The socket.
   * @param sending `true` ends the sending; with `false`, for a UDP socket,
   *        and for a TCP socket that isn't connected, nothing happens.
   * @return `0`, or `EBADF`.
   */
  SocketResult Shutdown(std::size_t socket, bool sending);

  /**
   * @brief Closes a socket. A connection out still being made goes on in
   *        the background, and its socket is freed once it ends.
   *
   * The other end of a 127.0.0.1 connection reads to its end, and so do the
   * other ends of the connections a listening socket had not accepted. The
   * machine's TCP connection and UDP socket are closed.
   *
   * @param socket The socket.
   * @return `0`, or `EBADF`.
   */
  SocketResult Close(std::size_t socket);

  /**
   * @brief A socket's own address.
   * @param socket The socket.
   * @param address Where it goes: what it was bound to or was given, ip `0`
   *        and port `0` before either.
   * @return `0`, or `EBADF`.
   */
  SocketResult LocalAddress(std::size_t socket, SocketAddress &address);

  /**
   * @brief Whether a socket is open.
   * @param socket The socket, any place.
   * @return `true` if it is; `false` for a free place, one closed while
   *         connecting, and any place from `kSockets` on.
   */
  [[nodiscard]] bool Exists(std::size_t socket) const;

  /**
   * @brief Whether reading a socket would give something now: data, a
   *        connection waiting, the end, or an error.
   *
   * It may read from the machine's network to know, and keeps what it read.
   *
   * @param socket An open socket.
   * @return `true` if it would, `false` if not, and while a connection out
   *         is made.
   */
  bool Readable(std::size_t socket);

  /**
   * @brief Whether writing a socket would do something now.
   * @param socket An open socket.
   * @return `true` for a UDP socket, a failed connection, a connection to
   *         the machine's network, and a 127.0.0.1 connection whose other
   *         end has room; `false` otherwise, as while a connection out is
   *         made.
   */
  bool Writable(std::size_t socket);

  /**
   * @brief The bytes reading a socket would give now.
   * @param socket An open socket.
   * @return The bytes: the next datagram's, or what a connection holds,
   *         `0` for none.
   */
  std::size_t ReadableBytes(std::size_t socket);

  /** @brief Takes up the connections out the background has finished.
   *         `prvsly_socket_select()` calls it each time. A socket connects
   *         or fails, and one closed meanwhile is freed. */
  void Reap();

private:
  /** @brief Where a socket is in its life. */
  enum class State : std::uint8_t {
    /// No socket: `0`, every place at the start and once freed. `Open()`
    /// takes the lowest such place.
    kFree,
    /// Made, not connected or listening: `1`, from `Open()`. A TCP socket
    /// can connect or listen from here; it neither reads nor writes.
    kNew,
    /// Taking connections: `2`, from `Listen()`. Readable while a
    /// connection waits.
    kListening,
    /// A connection out is made in the background: `3`, from `Connect()`.
    /// Sends and receives fail with `EAGAIN`, and it is neither readable
    /// nor writable, until `Reap()` makes it connected or failed.
    kConnecting,
    /// Connected: `4`, on 127.0.0.1 at once, and outside once `Reap()`
    /// finds the connection made. A UDP socket stays `kNew`.
    kConnected,
    /// Its connection failed, with `error`: `5`. Readable and writable, so
    /// SLiRP notices, and sends and receives give the error.
    kFailed,
    /// The other end has gone: `6`, after the machine's TCP connection
    /// broke. Readable, which gives the end; a send fails with `EPIPE`.
    kClosed,
    /// Closed while connecting: `7`, freed once the connection is done
    /// (`Reap()`). No call finds it, as if it were free, but `Open()` does
    /// not take its place.
    kOrphan,
  };

  /** @brief A datagram waiting to be read. */
  struct Datagram {
    SocketAddress from;                ///< Its sender; `0` and port `0` by default.
    HeapArray<std::uint8_t> bytes;     ///< Its bytes; empty by default and once it is read.
  };

  /// No socket, no connection, no handle: `-1`, the start of `peer`, `tcp`
  /// and `udp`, and what `FreePlace()` gives with none free.
  static constexpr int kNone = -1;

  /** @brief A socket and what it holds. */
  struct Socket {
    /// Where it is in its life; `kFree` at the start and once freed.
    State state = State::kFree;
    /// TCP or UDP; `kStream` until `Open()` sets it.
    SocketKind kind = SocketKind::kStream;
    /// Its connection's error in `kFailed`, an `errno` value:
    /// `ECONNREFUSED`, `EHOSTUNREACH` or `ENETUNREACH`; `0` otherwise.
    int error = 0;
    /// Its own address, from `Bind()` or given when it listens, connects or
    /// first sends to 127.0.0.1; all `0` at the start.
    SocketAddress local;
    /// The other end's, from `Connect()` or an accepted connection; all `0`
    /// at the start.
    SocketAddress remote;
    /// Whether it is on 127.0.0.1: bound there, or connected there; `false`
    /// at the start. A TCP connection's bytes then go through `ring`.
    bool loopback = false;
    /// The other end's place, on 127.0.0.1; `kNone` at the start and once
    /// the other end closed.
    int peer = kNone;
    /// The other end has stopped sending, by `Shutdown()` or `Close()`:
    /// once `ring` is empty a read gives the end. `false` at the start.
    bool peer_gone = false;
    /// This end has stopped sending, by `Shutdown()`: a send fails with
    /// `EPIPE`, and a read goes on. `false` at the start.
    bool sending_ended = false;
    /// What the other end sent, on 127.0.0.1, up to `ByteRing::kCapacity`.
    ByteRing ring;
    /// Datagrams from 127.0.0.1, a ring of `kQueuedDatagrams`.
    std::array<Datagram, kQueuedDatagrams> queue{};
    /// The oldest of them, from `0` to `kQueuedDatagrams` less one; `0` at
    /// the start.
    std::size_t queue_first = 0;
    /// How many wait, from `0` to `kQueuedDatagrams`; `0` at the start.
    std::size_t queue_count = 0;
    /// Connections not yet accepted, their places, the oldest first.
    std::array<int, kWaitingConnections> waiting{};
    /// How many, from `0` to `kWaitingConnections`; `0` at the start.
    std::size_t waiting_count = 0;
    /// The machine's TCP connection, from `prvsly_tcp_connect()`; `kNone`
    /// without one.
    int tcp = kNone;
    /// The machine's UDP socket, from `prvsly_udp_open()` on the first send
    /// outside 127.0.0.0/8; `kNone` without one.
    int udp = kNone;
    /// The connection out being made, owned with the background task until
    /// `Reap()` frees it; `nullptr` without one.
    ConnectJob *job = nullptr;
    /// What the machine's TCP gave, `2048` bytes once a read needs it
    /// (`kReadAheadBytes` in `socket_table.cpp`); empty at the start.
    HeapArray<std::uint8_t> read_ahead;
    /// The next byte of it, from `0` to `read_length`; `0` at the start.
    std::size_t read_position = 0;
    /// How many it holds, from `0` to `2048`; `0` at the start.
    std::size_t read_length = 0;
    /// A datagram from outside, taken from the machine's UDP and not read
    /// yet; empty without one.
    Datagram outside;
  };

  /**
   * @brief A socket, if it is open.
   * @param socket Its place, any.
   * @return The socket, or `nullptr` for a place that is free, an orphan,
   *         or from `kSockets` on.
   */
  Socket *Find(std::size_t socket);

  /**
   * @brief The place of a free socket, the lowest.
   * @return Its place, or `kNone`.
   */
  int FreePlace() const;

  /**
   * @brief Frees a socket and all it holds: it becomes `Socket`'s default,
   *        `kFree`, and its memory is given back.
   * @param socket The socket.
   */
  void Release(Socket &socket);

  /**
   * @brief Whether a port is bound by a socket of a kind.
   * @param kind The kind; TCP and UDP ports are apart.
   * @param port The port, network byte order.
   * @return `true` if any socket that isn't free has it, an orphan too;
   *         `false` if none.
   */
  bool PortInUse(SocketKind kind, std::uint16_t port) const;

  /**
   * @brief A port no socket of a kind has, from 49152 up, tried in turn
   *        from where the last search stopped and round again after 65535.
   * @param kind The kind.
   * @return The port, network byte order. There is always one, as there
   *         are fewer sockets than ports.
   */
  std::uint16_t EphemeralPort(SocketKind kind);

  /**
   * @brief Connects to a listening socket on 127.0.0.1.
   *
   * The first socket listening on the port, bound to 127.0.0.0/8 or to
   * `INADDR_ANY`, gets the new connection's other end to accept, and both
   * ends are connected at once.
   *
   * @param socket The connecting socket's place.
   * @param address Where to, on 127.0.0.0/8.
   * @return `0`, or `EMFILE` with no place for the other end, or
   *         `ECONNREFUSED` with nothing listening or its queue full, which
   *         also fails the socket.
   */
  SocketResult ConnectLoopback(std::size_t socket, SocketAddress address);

  /**
   * @brief Sends on a TCP connection.
   * @param socket The socket.
   * @param data What to send; none sends nothing and gives `0`.
   * @return As `Send()`.
   */
  SocketResult SendStream(Socket &socket, std::span<const std::uint8_t> data);

  /**
   * @brief Takes what arrived on a TCP connection.
   * @param socket The socket.
   * @param data Where it goes; no room gives `0`.
   * @return As `Receive()`.
   */
  SocketResult ReceiveStream(Socket &socket, std::span<std::uint8_t> data);

  /**
   * @brief Sends a datagram to 127.0.0.1: to the socket bound to its port,
   *        or lost, as UDP is, if there is none.
   *
   * The first UDP socket bound to the port, on 127.0.0.0/8 or `INADDR_ANY`,
   * gets it, from 127.0.0.1 and the sender's port, which the sender gets
   * now if it has none. With `kQueuedDatagrams` waiting there it is
   * dropped.
   *
   * @param socket The sending socket.
   * @param data The datagram.
   * @param port The port, network byte order.
   * @return Its bytes, or `ENOMEM`.
   */
  SocketResult SendLoopback(Socket &socket, std::span<const std::uint8_t> data, std::uint16_t port);

  /**
   * @brief Fills a socket's read ahead from the machine's TCP.
   *
   * A broken connection is closed, and the socket becomes `kClosed`.
   *
   * @param socket The socket.
   * @return `1` when bytes wait, `0` when none or without the memory, `-1`
   *         when the connection has ended or there is none.
   */
  int FillStream(Socket &socket);

  /**
   * @brief Takes a datagram from the machine's UDP, if one arrived, into
   *        `Socket::outside`.
   *
   * It reads at most `2048` bytes of it (`kOutsideDatagramBytes` in
   * `socket_table.cpp`).
   *
   * @param socket The socket.
   * @return `true` if one waits, `false` if none, without a UDP socket, and
   *         without the memory.
   */
  bool FillDatagram(Socket &socket);

  std::array<Socket, kSockets> m_Sockets{};  ///< The sockets; all free at the start.
  /// The next ephemeral port to try, host byte order, from `49152` to
  /// `65535`; `0` before the first.
  std::uint16_t m_nNextPort = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_SOCKETS_SOCKET_TABLE_HPP_
