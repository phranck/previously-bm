/**
 * @file sockets.cpp
 * @brief The emulator's TCP connections and UDP sockets on the Pi's network
 *        (`host/networking.h`'s `prvsly_tcp_*`, `prvsly_udp_*` and
 *        `prvsly_dns_server()`).
 *
 * The NeXT's network (`emulator/previous/sockets/`) uses Circle's own
 * sockets, not the C library's, whose calls hold the lock on the table of
 * open files while they wait. Core 0 owns every call and both socket tables;
 * calls from core 1 reach them through the kernel's blocking handoff. A
 * received segment is kept until it has all been read, as
 * `CSocket::Receive()` drops what doesn't fit the buffer it is given.
 * `host/networking.h` says what each call answers and what the NeXT's
 * socket table does with it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/network/link.hpp"

#include "boards/raspberry-pi/circle/core0_call.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "host/networking.h"

#include <circle/net/in.h>


#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace {

/// The most TCP connections the emulator holds at once: `16`, numbered `0`
/// to `15`. `prvsly_tcp_connect()` answers `kCannotConnect` while all are
/// taken, and the NeXT's connect fails with `ECONNREFUSED`.
constexpr std::size_t kTcpConnections = 16;
/// The most UDP sockets it holds at once: `16`, numbered `0` to `15`.
/// `prvsly_udp_open()` answers `kBroken` while all are taken, and the
/// NeXT's send fails with `ENETUNREACH`.
constexpr std::size_t kUdpSockets = 16;
/// `prvsly_tcp_connect()`'s answer when it can't connect, as without a
/// running network, with all connections taken, or when the connection
/// fails: `PRVSLY_SOCKET_FAILED`, `-1`.
constexpr int kCannotConnect = PRVSLY_SOCKET_FAILED;
/// `prvsly_tcp_connect()`'s answer when there is no such host or port, for
/// a `NULL` host or port, a port that isn't `1` to `65535`, or a name that
/// doesn't resolve: `PRVSLY_SOCKET_NO_SUCH_HOST`, `-2`.
constexpr int kNoSuchHost = PRVSLY_SOCKET_NO_SUCH_HOST;
/// The answer of a call on a connection or socket that is closed or broken,
/// or a number that names none: `PRVSLY_SOCKET_FAILED`, `-1`.
constexpr int kBroken = PRVSLY_SOCKET_FAILED;
/// The highest TCP or UDP port: `65535`. `ParsePort()` takes none above it,
/// and `prvsly_udp_send()` refuses a port above it with `kBroken`.
constexpr unsigned kPortMax = 65535;
/// The base of a port's digits: `10`.
constexpr int kDecimal = 10;

/** @brief One TCP connection and what it received but wasn't read yet. */
struct TcpConnection {
  /// The connection, while open; none at the start, after a failed connect
  /// and after `prvsly_tcp_close()`.
  std::optional<CSocket> socket;
  /// The last segment, up to Circle's `FRAME_BUFFER_SIZE`, `1600` bytes;
  /// all `0` at the start.
  std::array<std::uint8_t, FRAME_BUFFER_SIZE> received{};
  /// How much of it was read, from `0` to `length`; `0` at the start and
  /// after a connect.
  std::size_t position = 0;
  /// How long it is, from `0` to `1600`; `0` at the start and after a
  /// connect. A new segment is received only once `position` reaches it.
  std::size_t length = 0;
};

// Core 0 alone, see the file's comment.
/// The emulator's TCP connections, by the numbers `prvsly_tcp_connect()`
/// gives; all closed at the start.
std::array<TcpConnection, kTcpConnections> s_Tcp;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the emulator's connections
/// The emulator's UDP sockets, by the handles `prvsly_udp_open()` gives;
/// all closed at the start.
std::array<std::optional<CSocket>, kUdpSockets> s_Udp;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the emulator's sockets

/**
 * @brief The network, once it runs.
 * @return It, or `nullptr` without a network, and before it runs; the
 *         calls here then connect, open and name no DNS server.
 */
CNetSubSystem *RunningNetwork() {
  CNetSubSystem *network = prvsly::NetworkStack();
  return network != nullptr && network->IsRunning() ? network : nullptr;
}

/**
 * @brief An open TCP connection by its number.
 * @param connection The number `prvsly_tcp_connect()` gave, `0` to `15`;
 *        any other names none.
 * @return It, or `nullptr` if there is none.
 */
TcpConnection *OpenConnection(int connection) {
  if (connection < 0 || static_cast<std::size_t>(connection) >= s_Tcp.size()) {
    return nullptr;
  }
  TcpConnection &slot = s_Tcp.at(static_cast<std::size_t>(connection));
  return slot.socket ? &slot : nullptr;
}

/**
 * @brief An open UDP socket by its handle.
 * @param handle The handle `prvsly_udp_open()` gave, `0` to `15`; any other
 *        names none.
 * @return It, or `nullptr` if there is none.
 */
CSocket *OpenSocket(int handle) {
  if (handle < 0 || static_cast<std::size_t>(handle) >= s_Udp.size()) {
    return nullptr;
  }
  std::optional<CSocket> &slot = s_Udp.at(static_cast<std::size_t>(handle));
  return slot ? &*slot : nullptr;
}

/**
 * @brief Reads a port.
 * @param text The port's decimal digits, all of the text; no sign and no
 *        blanks.
 * @return The port, or `std::nullopt` if the text is none from `1` to
 *         `kPortMax`.
 */
std::optional<std::uint16_t> ParsePort(std::string_view text) {
  unsigned port = 0;
  const char *const last = std::to_address(text.end());
  const std::from_chars_result result = std::from_chars(std::to_address(text.begin()), last, port, kDecimal);
  if (result.ec != std::errc{} || result.ptr != last || port == 0 || port > kPortMax) {
    return std::nullopt;
  }
  return static_cast<std::uint16_t>(port);
}

}  // namespace

// host/networking.h fixes these functions' signatures, which are C.
// NOLINTBEGIN(bugprone-easily-swappable-parameters)
extern "C" {

int prvsly_tcp_connect(const char *host, const char *port) {
  return prvsly::EvaluateOnCore0<int>([&] {
    CNetSubSystem *network = RunningNetwork();
    if (network == nullptr) {
      return kCannotConnect;
    }
    const std::optional<std::uint16_t> number = ParsePort(port != nullptr ? port : "");
    CIPAddress address;
    CDNSClient dns(network);
    if (!number || host == nullptr || !dns.Resolve(host, &address)) {
      return kNoSuchHost;
    }
    const auto free = std::find_if(s_Tcp.begin(), s_Tcp.end(), [](const TcpConnection &slot) { return !slot.socket; });
    if (free == s_Tcp.end()) {
      return kCannotConnect;
    }
    // The slot is taken before Connect() waits, so that a connection made
    // meanwhile by a background task gets another.
    free->socket.emplace(network, IPPROTO_TCP);
    free->position = free->length = 0;
    if (free->socket->Connect(address, *number) < 0) {
      free->socket.reset();
      return kCannotConnect;
    }
    return static_cast<int>(free - s_Tcp.begin());
  });
}

int prvsly_tcp_recv(int connection, void *buffer, unsigned size) {
  return prvsly::EvaluateOnCore0<int>([&] {
    TcpConnection *open = OpenConnection(connection);
    if (open == nullptr || !open->socket) {
      return kBroken;
    }
    if (open->position >= open->length) {
      const int got = open->socket->Receive(open->received.data(), static_cast<unsigned>(open->received.size()), MSG_DONTWAIT);
      if (got < 0) {
        return kBroken;
      }
      open->position = 0;
      open->length = static_cast<std::size_t>(got);
    }
    const std::size_t count = std::min<std::size_t>(open->length - open->position, size);
    const std::span<const std::uint8_t> waiting = std::span<const std::uint8_t>{open->received}.subspan(open->position, count);
    std::copy(waiting.begin(), waiting.end(), static_cast<std::uint8_t *>(buffer));
    open->position += count;
    return static_cast<int>(count);
  });
}

int prvsly_tcp_send(int connection, const void *buffer, unsigned size) {
  return prvsly::EvaluateOnCore0<int>([&] {
    TcpConnection *open = OpenConnection(connection);
    if (open == nullptr || !open->socket) {
      return kBroken;
    }
    if (size == 0) {
      return 0;
    }
    const int sent = open->socket->Send(buffer, size, MSG_DONTWAIT);
    return sent < 0 ? kBroken : sent;
  });
}

void prvsly_tcp_shutdown(int connection) {
  prvsly::CallOnCore0([&] {
    TcpConnection *open = OpenConnection(connection);
    if (open != nullptr) {
      // A connection broken meanwhile shows at the next prvsly_tcp_recv().
      static_cast<void>(open->socket->ShutdownSend());
    }
  });
}

void prvsly_tcp_close(int connection) {
  prvsly::CallOnCore0([&] {
    TcpConnection *open = OpenConnection(connection);
    if (open != nullptr) {
      open->socket.reset();
    }
  });
}

int prvsly_udp_open(void) {
  return prvsly::EvaluateOnCore0<int>([&] {
    CNetSubSystem *network = RunningNetwork();
    const auto free = std::find_if(s_Udp.begin(), s_Udp.end(), [](const std::optional<CSocket> &slot) { return !slot; });
    if (network == nullptr || free == s_Udp.end()) {
      return kBroken;
    }
    free->emplace(network, IPPROTO_UDP);
    if ((*free)->Bind(0) < 0) {
      free->reset();
      return kBroken;
    }
    return static_cast<int>(free - s_Udp.begin());
  });
}

int prvsly_udp_send(int handle, uint32_t ip, unsigned port, const void *data, unsigned size) {
  return prvsly::EvaluateOnCore0<int>([&] {
    CSocket *socket = OpenSocket(handle);
    if (socket == nullptr || port > kPortMax) {
      return kBroken;
    }
    if (size == 0) {
      return 0;
    }
    CIPAddress address;
    address.Set(ip);  // Network byte order, as Circle keeps it.
    const int sent = socket->SendTo(data, size, MSG_DONTWAIT, address, static_cast<std::uint16_t>(port));
    return sent < 0 ? kBroken : sent;
  });
}

int prvsly_udp_recv(int handle, void *buffer, unsigned size, uint32_t *ip, unsigned *port) {
  return prvsly::EvaluateOnCore0<int>([&] {
    CSocket *socket = OpenSocket(handle);
    if (socket == nullptr) {
      return kBroken;
    }
    CIPAddress address;
    std::uint16_t from_port = 0;
    const int got = socket->ReceiveFrom(buffer, size, MSG_DONTWAIT, &address, &from_port);
    if (got <= 0) {
      return got < 0 ? kBroken : 0;
    }
    *ip = static_cast<std::uint32_t>(address);
    *port = from_port;
    return got;
  });
}

void prvsly_udp_close(int handle) {
  prvsly::CallOnCore0([&] {
    std::optional<CSocket> *slot =
        handle >= 0 && static_cast<std::size_t>(handle) < s_Udp.size() ? &s_Udp.at(static_cast<std::size_t>(handle)) : nullptr;
    if (slot != nullptr) {
      slot->reset();
    }
  });
}

int prvsly_dns_server(uint32_t *ip) {
  return prvsly::EvaluateOnCore0<int>([&] {
    CNetSubSystem *network = RunningNetwork();
    const CIPAddress *dns = network != nullptr ? network->GetConfig()->GetDNSServer() : nullptr;
    if (dns == nullptr || dns->IsNull()) {
      return 0;
    }
    *ip = static_cast<std::uint32_t>(*dns);
    return 1;
  });
}

}  // extern "C"
// NOLINTEND(bugprone-easily-swappable-parameters)
