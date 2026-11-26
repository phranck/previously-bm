/**
 * @file terminal_link.cpp
 * @brief The connection to the NeXT's Telnet: see `terminal_link.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/network/terminal_link.hpp"

#include "core/concurrency/spsc_queue.hpp"
#include "emulator/previous/sockets/socket_calls.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <span>

namespace prvsly::terminal {

namespace {

/// The bytes moved through the connection at most in one go: `1024`, so the
/// copies stay on the emulator thread's stack.
constexpr std::size_t kChunkBytes = 1024;

/// The rounds each way a poll moves at most: `4`, so `kChunkBytes` times it
/// fills a ring in one poll and a busy NeXT cannot hold the poll up.
constexpr unsigned kRoundsPerPoll = 4;

/// No socket: `-1`.
constexpr int kNoSocket = -1;

/** @brief What the admin asked of the emulator's thread. */
enum class Request : std::uint8_t {
  kNone,   ///< Nothing waits; the value at the start and after each answer.
  kOpen,   ///< A connection, asked for by `OpenLink()`.
  kClose,  ///< The connection's end, asked for by `CloseLink()`.
};

/// A ring of `kTerminalRingBytes` bytes; the queue keeps one place free.
using Ring = input::SpscQueue<char, kTerminalRingBytes + 1>;

/** @brief What the admin's thread and the emulator's share. */
struct Link {
  /// Whether SLiRP ran at the emulator's last poll; `false` at the start.
  /// The emulator's thread writes it, the admin's reads it.
  std::atomic<bool> available{false};
  /// What the admin asked; `Request::kNone` at the start. The admin writes
  /// `kOpen` and `kClose`, the emulator's thread puts back `kNone` as it
  /// answers.
  std::atomic<Request> request{Request::kNone};
  /// Where the connection stands; `LinkState::kClosed` at the start. Only the
  /// emulator's thread writes it.
  std::atomic<LinkState> state{LinkState::kClosed};
  /// The bytes for the NeXT: the admin writes, the emulator's thread reads.
  Ring to_next;
  /// The bytes from the NeXT: the emulator's thread writes, the admin reads.
  Ring from_next;
  /// The connection's socket in the socket table; `kNoSocket` while there
  /// is none, which is at the start. Only the emulator's thread touches it.
  int socket = kNoSocket;
};

/**
 * @brief The one link, made at its first use.
 * @return It.
 */
Link &TheLink() {
  static Link link;
  return link;
}

/**
 * @brief Closes the connection's socket, if there is one; the emulator's thread.
 * @param link The link.
 */
void CloseSocket(Link &link) {
  if (link.socket == kNoSocket) {
    return;
  }
  prvsly_socket_shutdown(link.socket, SHUT_RDWR);
  prvsly_socket_close(link.socket);
  link.socket = kNoSocket;
}

/**
 * @brief Drops what waits for the NeXT; the emulator's thread, the ring's reader.
 * @param link The link.
 */
void DropToNext(Link &link) { link.to_next.Drop(link.to_next.Held()); }

/**
 * @brief Connects to the NeXT's Telnet through SLiRP's forward; the emulator's thread.
 * @param link The link, which has no socket.
 * @return Whether the connection is made.
 */
bool Connect(Link &link) {
  const int socket = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  if (socket < 0) {
    return false;
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(kTelnetForwardPort));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the socket call takes the C library's address type
  if (prvsly_socket_connect(socket, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
    prvsly_socket_close(socket);
    return false;
  }
  link.socket = socket;
  return true;
}

/**
 * @brief Moves what the NeXT sent into the ring from it, as long as that has room; the emulator's thread.
 * @param link The link, which has a socket.
 * @return `false` once the connection has ended or broken.
 */
bool PumpFromNext(Link &link) {
  std::array<char, kChunkBytes> chunk{};
  for (unsigned round = 0; round < kRoundsPerPoll; ++round) {
    const std::size_t room = std::min(chunk.size(), kTerminalRingBytes - link.from_next.Held());
    if (room == 0) {
      return true;
    }
    const ssize_t count = prvsly_socket_recv(link.socket, chunk.data(), room, 0);
    if (count == 0) {
      return false;
    }
    if (count < 0) {
      return errno == EAGAIN || errno == EWOULDBLOCK;
    }
    static_cast<void>(link.from_next.PushAll(std::span<const char>(chunk).first(static_cast<std::size_t>(count))));
  }
  return true;
}

/**
 * @brief Moves what waits in the ring to the NeXT into the connection, as long as it takes it; the emulator's thread.
 * @param link The link, which has a socket.
 * @return `false` once the connection has broken.
 */
bool PumpToNext(Link &link) {
  std::array<char, kChunkBytes> chunk{};
  for (unsigned round = 0; round < kRoundsPerPoll; ++round) {
    const std::size_t waiting = link.to_next.Peek(chunk);
    if (waiting == 0) {
      return true;
    }
    const ssize_t count = prvsly_socket_send(link.socket, chunk.data(), waiting, 0);
    if (count < 0) {
      return errno == EAGAIN || errno == EWOULDBLOCK;
    }
    link.to_next.Drop(static_cast<std::size_t>(count));
    if (static_cast<std::size_t>(count) < waiting) {
      return true;
    }
  }
  return true;
}

/**
 * @brief Ends the connection from this side, as the NeXT ended it, it broke or SLiRP stopped; the emulator's thread.
 * @param link The link.
 */
void End(Link &link) {
  CloseSocket(link);
  link.state.store(LinkState::kEnded);
}

}  // namespace

bool LinkAvailable() { return TheLink().available.load(); }

bool OpenLink() {
  Link &link = TheLink();
  if (link.state.load() != LinkState::kClosed) {
    return false;
  }
  link.from_next.Drop(link.from_next.Held());
  Request expected = Request::kNone;
  return link.request.compare_exchange_strong(expected, Request::kOpen);
}

void CloseLink() {
  Link &link = TheLink();
  if (link.state.load() == LinkState::kClosed && link.request.load() == Request::kNone) {
    return;
  }
  link.request.store(Request::kClose);
}

LinkState LinkStateNow() {
  const Link &link = TheLink();
  if (link.request.load() == Request::kOpen) {
    return LinkState::kOpening;
  }
  return link.state.load();
}

std::size_t SendToNext(std::span<const char> bytes) {
  Link &link = TheLink();
  std::size_t taken = 0;
  for (const char byte : bytes) {
    if (!link.to_next.Push(byte)) {
      break;
    }
    ++taken;
  }
  return taken;
}

std::size_t ReceiveFromNext(std::span<char> out) {
  Link &link = TheLink();
  const std::size_t count = link.from_next.Peek(out);
  link.from_next.Drop(count);
  return count;
}

void PollTerminalLink(bool network_started) {
  Link &link = TheLink();
  link.available.store(network_started);
  const Request request = link.request.load();
  if (request == Request::kClose) {
    CloseSocket(link);
    DropToNext(link);
    link.state.store(LinkState::kClosed);
    Request expected = Request::kClose;
    link.request.compare_exchange_strong(expected, Request::kNone);
    return;
  }
  if (request == Request::kOpen) {
    // The state turns `kOpening` before the request is answered, so the admin never reads `kClosed` between them.
    link.state.store(LinkState::kOpening);
    Request expected = Request::kOpen;
    link.request.compare_exchange_strong(expected, Request::kNone);
    link.state.store(network_started && Connect(link) ? LinkState::kOpen : LinkState::kEnded);
  }
  if (link.state.load() != LinkState::kOpen) {
    return;
  }
  if (!network_started) {
    End(link);
    return;
  }
  if (!PumpToNext(link) || !PumpFromNext(link)) {
    End(link);
  }
}

}  // namespace prvsly::terminal
