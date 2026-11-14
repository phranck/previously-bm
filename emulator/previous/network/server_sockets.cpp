/**
 * @file server_sockets.cpp
 * @brief Previous's server socket calls, polled on the emulator's thread:
 *        see server_sockets.hpp.
 *
 * Each server's socket is a `csocket_t` of Previous's, whose fields the
 * servers read (`src/slirp/rpc/rpc.c`, `dns.c`). A UDP server has one; a
 * TCP server a listening socket and `kBacklog` of them for the connections
 * it accepts. A request that has arrived whole goes to the server's
 * listener, which answers through `csocket_send()`. Only the calls
 * something that is built makes are here. Previous's `rpc.c` and `dns.c`
 * open and close the servers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/server_sockets.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/network/rpc_record.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "host/log.h"

// <sys/socket.h> before <arpa/inet.h>, which names socklen_t on the Pi
// without including it.
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <span>

// Previous's headers here declare C functions without saying so.
// slirpmain.h's fd_set is the NeXT network's set, as SLiRP is compiled
// (emulator/previous/sockets/socket_redirect.h).
extern "C" {
#include <rpc/csocket.h>
#include <rpc/tcpsocket.h>
#include <rpc/udpsocket.h>
#include <rpc/xdr.h>
/** SLiRP's fd_set, as its files are compiled. */
#define fd_set prvsly_socket_set
#include <slirpmain.h>
#undef fd_set
}

namespace {

/// The servers' sockets polled at most: `96`, the UDP servers' sockets and
/// the TCP connections open at once. One more is not polled, and the log
/// hears that there are too many connections.
constexpr std::size_t kWatched = 96;
/// The TCP servers at most: `16`. One more does not open, and the log hears
/// that there are too many servers.
constexpr std::size_t kListeners = 16;
/// The connections a TCP server holds at once: `16`, which is also its
/// listening socket's backlog. A connection beyond them is closed, and the
/// log hears that there is no room for another connection.
constexpr std::size_t kBacklog = 16;
/// The reads of a socket each poll: `16`, each a datagram or a piece of a
/// TCP record; what is left waits for the next poll.
constexpr unsigned kRoundsPerPoll = 16;
/// A `csocket_t` without a socket: `INVALID_SOCKET`, `-1`, as Previous's
/// `rpc/csocket.h` has it.
constexpr int kNoSocket = INVALID_SOCKET;

/** @brief A server's socket being polled, and what has arrived of a TCP record. */
struct Watched {
  /// The socket; `nullptr`, the default, for none, a free place.
  csocket_t *socket = nullptr;
  /// The bytes of the record that arrived, from `0` up to the socket's
  /// input buffer, 1 MiB (`MAXDATA` in Previous's `rpc/xdr.c`); `0` by
  /// default and once a record goes to its server. A record that fills the
  /// buffer ends the connection, and the log hears it is too big.
  std::size_t have = 0;
};

/** @brief A TCP server and the sockets of its connections. */
struct Listener {
  /// The server; `nullptr`, the default, for none, a free place.
  tcpsocket_t *server = nullptr;
  /// Its connections' sockets, `kBacklog` of them while it is open, each idle
  /// until a connection is accepted onto it; all `nullptr` while closed.
  std::array<csocket_t *, kBacklog> connections{};
};

/** @brief The servers' sockets; only the emulator's thread touches them. */
struct ServerSockets {
  std::array<Watched, kWatched> watched{};       ///< The sockets polled; all free at the start.
  std::array<Listener, kListeners> listeners{};  ///< The TCP servers; all free at the start.
};

/// The servers' sockets.
ServerSockets s_Servers;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one set of servers, see above

/**
 * @brief Logs a line about the servers.
 * @param text The line, without its source, which is `"network: "`.
 */
void Log(const char *text) {
  prvsly::TextLine line;
  line << "network: " << text;
  prvsly_log(line.CString());
}

/**
 * @brief An address as a sockaddr, for the calls.
 * @param address The address.
 * @return It, the same memory.
 */
sockaddr *Generic(sockaddr_in &address) {
  return reinterpret_cast<sockaddr *>(&address);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): BSD's calls take it so
}

/**
 * @brief Starts polling a socket, in the first free one of the `kWatched`
 *        places; with none free it is not polled and the log hears it.
 * @param socket The socket.
 */
void Watch(csocket_t *socket) {
  for (Watched &watched : s_Servers.watched) {
    if (watched.socket == nullptr) {
      watched = {.socket = socket, .have = 0};
      return;
    }
  }
  Log("too many connections to the NeXT's servers");
}

/**
 * @brief Stops polling a socket, and forgets what arrived of its record.
 * @param socket The socket; one not polled changes nothing.
 */
void Unwatch(const csocket_t *socket) {
  for (Watched &watched : s_Servers.watched) {
    if (watched.socket == socket) {
      watched = {};
    }
  }
}

/**
 * @brief Closes a socket's descriptor, both ways.
 * @param fd The descriptor, a socket of the NeXT network's
 *        (`emulator/previous/sockets/socket_calls.h`). For any other the
 *        shutdown fails and the C library's `close()` gets it, which for
 *        `kNoSocket` fails too and changes nothing.
 */
void CloseDescriptor(int fd) {
  prvsly_socket_shutdown(fd, SHUT_RDWR);
  prvsly_socket_close(fd);
}

/**
 * @brief Closes a server's socket, which can be opened again.
 *
 * It is no longer polled, its descriptor is closed and set to `kNoSocket`,
 * and its `m_nActive` is `0`, so a TCP server can accept a connection onto
 * it again.
 *
 * @param socket The socket.
 */
void CloseConnection(csocket_t *socket) {
  Unwatch(socket);
  if (socket->m_Socket != kNoSocket) {
    CloseDescriptor(socket->m_Socket);
    socket->m_Socket = kNoSocket;
  }
  socket->m_nActive = 0;
}

/** @brief What a server socket is for. */
struct ServerSide {
  /// `SOCK_STREAM`, the default, for a TCP connection, whose requests come
  /// as records with a mark; `SOCK_DGRAM` for a UDP server, whose requests
  /// come as datagrams.
  int type = SOCK_STREAM;
  /// The server's port, the one it says it has, host byte order; `0` by
  /// default. Previous's servers read it as `m_serverPort`.
  int port = 0;
  /// The server, Previous's own structure for it; `nullptr` by default.
  void *server = nullptr;
};

/**
 * @brief Closes and frees a complete or partial server socket.
 * @param socket The socket; nothing for `nullptr`.
 * @return `nullptr`, for the field that held it.
 */
csocket_t *DeleteConnection(csocket_t *socket) {
  if (socket != nullptr) {
    CloseConnection(socket);
    xdr_uninit(socket->m_Input);
    xdr_uninit(socket->m_Output);
    delete socket;  // NOLINT(cppcoreguidelines-owning-memory): NewConnection()'s
  }
  return nullptr;
}

/**
 * @brief A new server socket, with Previous's buffers for requests and
 *        answers, 1 MiB each (`xdr_init` in Previous's `rpc/xdr.c`).
 * @param side What it is for.
 * @return The socket, closed and without a descriptor, or `nullptr` without
 *         the memory. Every partial allocation is released first.
 */
csocket_t *NewConnection(const ServerSide &side) {
  auto *socket = new (std::nothrow) csocket_t{};  // NOLINT(cppcoreguidelines-owning-memory): owned through Previous's C structures, freed by DeleteConnection()
  if (socket == nullptr) {
    return nullptr;
  }
  socket->m_nType = side.type;
  socket->m_Socket = kNoSocket;
  socket->m_serverPort = side.port;
  socket->m_pServer = side.server;
  socket->m_Input = xdr_init();
  if (socket->m_Input == nullptr) {
    return DeleteConnection(socket);
  }
  socket->m_Output = xdr_init();
  if (socket->m_Output == nullptr) {
    return DeleteConnection(socket);
  }
  return socket;
}

/**
 * @brief Opens a server socket on a descriptor, and polls it.
 *
 * Whatever it held is closed first.
 *
 * @param socket The socket.
 * @param fd The descriptor; `kNoSocket` leaves it closed and not polled.
 * @param listener The server's listener, which gets each request; `nullptr`
 *        drops them.
 * @param remote The other end's address; `nullptr` for none yet, as for a
 *        UDP server, whose address is each request's.
 */
void OpenConnection(csocket_t *socket, int fd, socket_listener_t *listener, const sockaddr_in *remote) {
  CloseConnection(socket);
  socket->m_Socket = fd;
  socket->m_pListener = listener;
  if (remote != nullptr) {
    socket->m_RemoteAddr = *remote;
  }
  if (fd != kNoSocket) {
    socket->m_nActive = 1;
    Watch(socket);
  }
}

/**
 * @brief Hands a request that arrived whole to its server.
 *
 * The server reads it from `m_Input` and writes its answer into an empty
 * `m_Output`, both past the `kRecordMarkBytes` a TCP record's mark takes,
 * and at their start for UDP.
 *
 * @param socket The socket it arrived on.
 * @param bytes Its bytes, with a TCP record's mark; from
 *        `prvsly::kRecordMarkBytes` up over TCP, from `1` up over UDP.
 */
void Deliver(csocket_t *socket, std::size_t bytes) {
  const std::size_t skip = socket->m_nType == SOCK_STREAM ? prvsly::kRecordMarkBytes : 0;
  // A TCP answer gets its mark in front of it too (csocket_send()).
  socket->m_Input->data = std::span{socket->m_Input->head, socket->m_Input->capacity}.subspan(skip).data();
  socket->m_Output->data = std::span{socket->m_Output->head, socket->m_Output->capacity}.subspan(skip).data();
  socket->m_Input->size = static_cast<std::uint32_t>(bytes - skip);
  socket->m_Output->size = 0;
  if (socket->m_pListener != nullptr) {
    socket->m_pListener(socket);
  }
}

/**
 * @brief A socket whose other end has gone, or that failed, is done with,
 *        as when Previous's thread for it returns.
 *
 * It is no longer polled, its descriptor is closed, and its `m_nActive` is
 * `0`, so a TCP server can accept a connection onto it again.
 *
 * @param watched The socket being polled; free afterwards.
 */
void Ended(Watched &watched) {
  csocket_t *socket = watched.socket;
  watched = {};
  socket->m_nActive = 0;
  if (socket->m_Socket != kNoSocket) {
    CloseDescriptor(socket->m_Socket);
    socket->m_Socket = kNoSocket;
  }
}

/**
 * @brief Takes the datagrams that arrived on a UDP server's socket, each a
 *        request, up to `kRoundsPerPoll` of them; its sender is where the
 *        answer goes.
 * @param watched The socket being polled.
 */
void PollDatagrams(Watched &watched) {
  csocket_t *socket = watched.socket;
  for (unsigned round = 0; round < kRoundsPerPoll && watched.socket == socket; ++round) {
    socklen_t length = sizeof socket->m_RemoteAddr;
    const ssize_t got = prvsly_socket_recvfrom(socket->m_Socket, socket->m_Input->head, socket->m_Input->capacity, 0,
                                               Generic(socket->m_RemoteAddr), &length);
    if (got <= 0) {
      return;
    }
    Deliver(socket, static_cast<std::size_t>(got));
  }
}

/**
 * @brief Takes what arrived on a TCP connection, and hands each record to
 *        its server once whole: SLiRP, which sends the pieces, runs on this
 *        same thread, so waiting for the rest would wait for ever.
 *
 * It reads up to `kRoundsPerPoll` times. The other end closing, or a
 * failure other than having nothing to read, ends the connection, and so
 * does a record that fills the input buffer, which the log hears is too
 * big. A record of several fragments goes to its server joined into one
 * (`prvsly::JoinRecord()`). Bytes after a whole record are dropped, and the
 * log hears it.
 *
 * @param watched The socket being polled.
 */
void PollStream(Watched &watched) {
  csocket_t *socket = watched.socket;
  const std::span<std::uint8_t> input{socket->m_Input->head, socket->m_Input->capacity};
  for (unsigned round = 0; round < kRoundsPerPoll && watched.socket == socket; ++round) {
    if (watched.have >= input.size()) {
      Log("a request to the NeXT's servers is too big");
      Ended(watched);
      return;
    }
    const std::span<std::uint8_t> room = input.subspan(watched.have);
    const ssize_t got = prvsly_socket_recv(socket->m_Socket, room.data(), room.size(), 0);
    if (got == 0) {
      Ended(watched);  // closed by the other end
      return;
    }
    if (got < 0) {
      if (errno != EAGAIN && errno != EWOULDBLOCK) {
        Ended(watched);
      }
      return;
    }
    watched.have += static_cast<std::size_t>(got);
    const std::optional<prvsly::JoinedRecord> record = prvsly::JoinRecord(input.first(watched.have));
    if (!record.has_value()) {
      continue;  // more to come
    }
    if (watched.have > record->received) {
      // The next record has begun: a client waits for each answer, and
      // Previous's own servers don't keep it either.
      Log("a request to the NeXT's servers came with more after it, which is dropped");
    }
    watched.have = 0;
    Deliver(socket, record->joined);
  }
}

/**
 * @brief Accepts a connection that waits for a TCP server, onto one of its
 *        idle sockets; with none idle it is closed and the log hears it.
 * @param listener The server, open.
 */
void AcceptWaiting(Listener &listener) {
  sockaddr_in remote{};
  socklen_t length = sizeof remote;
  const int fd = prvsly_socket_accept(listener.server->m_ServerSocket, Generic(remote), &length);
  if (fd < 0) {
    return;
  }
  for (csocket_t *socket : listener.connections) {
    if (socket != nullptr && socket->m_nActive == 0) {
      OpenConnection(socket, fd, listener.server->m_pListener, &remote);
      return;
    }
  }
  Log("no room for another connection to the NeXT's servers");
  CloseDescriptor(fd);
}

/**
 * @brief Binds a new socket to 127.0.0.1 (SLiRP's `loopback_addr`) on a
 *        port chosen for it.
 * @param type `SOCK_STREAM` for TCP or `SOCK_DGRAM` for UDP.
 * @param port Where its port goes, host byte order; left as it was when
 *        the socket can't be made or bound.
 * @return The descriptor, or `kNoSocket`.
 */
int OpenLoopback(int type, std::uint16_t &port) {
  const int fd = prvsly_socket(AF_INET, type, 0);
  if (fd == kNoSocket) {
    return kNoSocket;
  }
  sockaddr_in local{};
  local.sin_family = AF_INET;
  local.sin_addr = loopback_addr;
  socklen_t length = sizeof local;
  if (prvsly_socket_bind(fd, Generic(local), sizeof local) < 0 ||
      prvsly_socket_getsockname(fd, Generic(local), &length) < 0) {
    CloseDescriptor(fd);
    return kNoSocket;
  }
  port = ntohs(local.sin_port);
  return fd;
}

}  // namespace

namespace prvsly {

void PollServerSockets() {
  for (Listener &listener : s_Servers.listeners) {
    if (listener.server != nullptr && listener.server->m_nClosed == 0) {
      AcceptWaiting(listener);
    }
  }
  for (Watched &watched : s_Servers.watched) {
    if (watched.socket == nullptr) {
      continue;
    }
    if (watched.socket->m_nType == SOCK_DGRAM) {
      PollDatagrams(watched);
    } else {
      PollStream(watched);
    }
  }
}

}  // namespace prvsly

extern "C" {

/**
 * @brief Sends a server's answer: over TCP as a record with its mark, over
 *        UDP to where the request came from.
 *
 * The TCP mark is one last fragment, `prvsly::kRecordLastFragment` with the
 * answer's length. An answer not sent whole is logged, and nothing else is
 * done about it.
 *
 * @param cs The socket the request came on, its answer in `m_Output`; one
 *        without a descriptor sends nothing.
 */
void csocket_send(struct csocket_t *cs) {
  if (cs->m_Socket == kNoSocket) {
    return;
  }
  ssize_t sent = 0;
  if (cs->m_nType == SOCK_STREAM) {
    xdr_write_long_at(cs->m_Output->head, prvsly::kRecordLastFragment | cs->m_Output->size);
    cs->m_Output->size += prvsly::kRecordMarkBytes;
    sent = prvsly_socket_send(cs->m_Socket, cs->m_Output->head, cs->m_Output->size, 0);
  } else {
    sent = prvsly_socket_sendto(cs->m_Socket, cs->m_Output->head, cs->m_Output->size, 0, Generic(cs->m_RemoteAddr),
                                sizeof cs->m_RemoteAddr);
  }
  if (sent != static_cast<ssize_t>(cs->m_Output->size)) {
    Log("an answer of the NeXT's servers was not sent whole");
  }
}

/**
 * @brief A new UDP server, closed.
 * @param pListener What its requests go to.
 * @param pServer The server, Previous's own structure for it.
 * @return It, or `nullptr` without the memory.
 */
struct udpsocket_t *udpsocket_init(socket_listener_t *pListener, void *pServer) {
  auto *server = new (std::nothrow) udpsocket_t{};  // NOLINT(cppcoreguidelines-owning-memory): owned by Previous's server, freed by udpsocket_uninit()
  if (server != nullptr) {
    server->m_Server = pServer;
    server->m_Socket = kNoSocket;
    server->m_nClosed = 1;
    server->m_pListener = pListener;
  }
  return server;
}

/**
 * @brief Closes and frees a UDP server.
 * @param us The server, from `udpsocket_init()`.
 * @return `nullptr`, for the field that held it.
 */
struct udpsocket_t *udpsocket_uninit(struct udpsocket_t *us) {
  udpsocket_close(us);
  delete us;  // NOLINT(cppcoreguidelines-owning-memory): udpsocket_init()'s
  return nullptr;
}

/**
 * @brief Opens a UDP server on 127.0.0.1.
 *
 * Previous's `rpc.c` opens each of its UDP servers so and maps the server's
 * port to the port it got (`rpc_udp_port_map`), where the NeXT's requests
 * then arrive; `dns.c` opens its DNS on `PORT_DNS`. Whatever it had open is
 * closed first.
 *
 * @param us The server.
 * @param nPort The port it says it has, host byte order, which its socket
 *        is given as `m_serverPort`; `0` for the one it gets.
 * @return The port it got, host byte order, or `0` if it can't open.
 */
uint16_t udpsocket_open(struct udpsocket_t *us, uint16_t nPort) {
  udpsocket_close(us);
  std::uint16_t port = 0;
  const int fd = OpenLoopback(SOCK_DGRAM, port);
  if (fd == kNoSocket) {
    return 0;
  }
  us->m_Socket = fd;
  us->m_nPort = nPort != 0 ? nPort : port;
  us->m_pSocket = NewConnection({.type = SOCK_DGRAM, .port = us->m_nPort, .server = us->m_Server});
  if (us->m_pSocket == nullptr) {
    CloseDescriptor(fd);
    us->m_Socket = kNoSocket;
    return 0;
  }
  us->m_nClosed = 0;
  OpenConnection(us->m_pSocket, fd, us->m_pListener, nullptr);
  return port;
}

/**
 * @brief Closes a UDP server, and frees its socket.
 * @param us The server; one closed already changes nothing.
 */
void udpsocket_close(struct udpsocket_t *us) {
  if (us->m_nClosed != 0) {
    return;
  }
  us->m_nClosed = 1;
  us->m_pSocket = DeleteConnection(us->m_pSocket);  // closes m_Socket, its descriptor
  us->m_Socket = kNoSocket;
}

/**
 * @brief A new TCP server, closed.
 * @param pListener What its requests go to.
 * @param pServer The server, Previous's own structure for it.
 * @return It, or `nullptr` without the memory.
 */
struct tcpsocket_t *tcpsocket_init(socket_listener_t *pListener, void *pServer) {
  auto *server = new (std::nothrow) tcpsocket_t{};  // NOLINT(cppcoreguidelines-owning-memory): owned by Previous's server, freed by tcpsocket_uninit()
  if (server != nullptr) {
    server->m_Server = pServer;
    server->m_ServerSocket = kNoSocket;
    server->m_nClosed = 1;
    server->m_pListener = pListener;
  }
  return server;
}

/**
 * @brief Closes and frees a TCP server.
 * @param ts The server, from `tcpsocket_init()`.
 * @return `nullptr`, for the field that held it.
 */
struct tcpsocket_t *tcpsocket_uninit(struct tcpsocket_t *ts) {
  tcpsocket_close(ts);
  delete ts;  // NOLINT(cppcoreguidelines-owning-memory): tcpsocket_init()'s
  return nullptr;
}

/**
 * @brief Opens a TCP server on 127.0.0.1, with `kBacklog` sockets for its
 *        connections.
 *
 * Previous's `rpc.c` opens each of its TCP servers so and maps the server's
 * port to the port it got (`rpc_tcp_port_map`), where the NeXT's
 * connections then arrive. Whatever it had open is closed first. With
 * `kListeners` servers open already it does not open, and the log hears it.
 *
 * @param ts The server.
 * @param nPort The port it says it has, host byte order, which its sockets
 *        are given as `m_serverPort`; `0` for the one it gets.
 * @return The port it got, host byte order, or `0` if it can't open.
 */
uint16_t tcpsocket_open(struct tcpsocket_t *ts, uint16_t nPort) {
  tcpsocket_close(ts);
  Listener *slot = nullptr;
  for (Listener &listener : s_Servers.listeners) {
    if (listener.server == nullptr) {
      slot = &listener;
      break;
    }
  }
  if (slot == nullptr) {
    Log("too many of the NeXT's servers");
    return 0;
  }
  std::uint16_t port = 0;
  const int fd = OpenLoopback(SOCK_STREAM, port);
  if (fd == kNoSocket) {
    return 0;
  }
  if (prvsly_socket_listen(fd, static_cast<int>(kBacklog)) < 0) {
    CloseDescriptor(fd);
    return 0;
  }
  for (csocket_t *&socket : slot->connections) {
    socket = NewConnection({.type = SOCK_STREAM, .port = nPort != 0 ? nPort : port, .server = ts->m_Server});
    if (socket == nullptr) {
      for (csocket_t *&created : slot->connections) {
        created = DeleteConnection(created);
      }
      CloseDescriptor(fd);
      return 0;
    }
  }
  ts->m_ServerSocket = fd;
  ts->m_nPort = nPort != 0 ? nPort : port;
  slot->server = ts;
  ts->m_pSockets = slot->connections.data();
  ts->m_nClosed = 0;
  return port;
}

/**
 * @brief Closes a TCP server and its connections, and frees their sockets.
 * @param ts The server; one closed already changes nothing.
 */
void tcpsocket_close(struct tcpsocket_t *ts) {
  if (ts->m_nClosed != 0) {
    return;
  }
  ts->m_nClosed = 1;
  CloseDescriptor(ts->m_ServerSocket);
  ts->m_ServerSocket = kNoSocket;
  for (Listener &listener : s_Servers.listeners) {
    if (listener.server == ts) {
      for (csocket_t *&socket : listener.connections) {
        socket = DeleteConnection(socket);
      }
      listener.server = nullptr;
    }
  }
  ts->m_pSockets = nullptr;
}

}  // extern "C"
