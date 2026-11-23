/**
 * @file host_network.cpp
 * @brief The desktop simulator's network: see `host_network.hpp`.
 *
 * The BSD socket calls take a generic address and its length, which is how
 * an IPv4 address is handed to them; those casts are the API's, marked
 * where they are.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/network/host_network.hpp"

#include "core/text/trim.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>

namespace prvsly::desktop {

namespace {

/// The host's resolver settings: `"/etc/resolv.conf"`, which
/// `HostNameServer()` reads.
constexpr const char *kResolvConf = "/etc/resolv.conf";
/// The most of it read: `65536` bytes, since a resolv.conf is a few lines.
/// `HostNameServer()` looks for a name server in these bytes only.
constexpr std::size_t kResolvConfBytesMax = 65536;
/// The word a name server's line starts with: `"nameserver"`.
/// `NameServerIn()` passes over a line that starts with anything else, and
/// one where it is only the start of a longer word.
constexpr std::string_view kNameServer = "nameserver";
/// What separates the words of a resolv.conf line: a space, a tab and
/// `'\r'`, so a file with Windows line ends reads too. `NameServerIn()`
/// trims them around a line and its address.
constexpr std::string_view kBlanks = " \t\r";

#ifdef MSG_NOSIGNAL
/// `TcpSend()`'s flags where the host has `MSG_NOSIGNAL`, as Linux has:
/// `MSG_DONTWAIT`, so the send never waits, and `MSG_NOSIGNAL`, so a send to
/// a closed connection fails with `kBroken` rather than stopping the
/// program.
constexpr int kSendFlags = MSG_DONTWAIT | MSG_NOSIGNAL;
#else
/// `TcpSend()`'s flags where the host has no `MSG_NOSIGNAL`, as macOS:
/// `MSG_DONTWAIT` alone, since `SO_NOSIGPIPE`, set as `TcpConnect()` makes
/// the connection, keeps a send to a closed one from stopping the program.
constexpr int kSendFlags = MSG_DONTWAIT;
#endif

/**
 * @brief Whether the last call failed only because it would have waited.
 * @return `true` for `EAGAIN`, `EWOULDBLOCK` and `EINTR`, an interrupted
 *         call, which `Moved()` turns into `0`; `false` for any other
 *         `errno`, which it turns into `kBroken`.
 */
bool WouldWait() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

/**
 * @brief A call's answer from the bytes it moved.
 * @param moved What `send()`, `sendto()`, `recv()` or `recvfrom()` returned:
 *        the bytes, `0` up, or `-1` with `errno` set.
 * @return The bytes, `0` if it would have waited, or `kBroken`.
 */
int Moved(ssize_t moved) {
  if (moved >= 0) {
    return static_cast<int>(moved);
  }
  return WouldWait() ? 0 : kBroken;
}

/**
 * @brief Makes a socket take no more than it can send or read without waiting.
 * @param socket The socket.
 * @return `true` if it was set.
 */
bool MakeNonBlocking(int socket) {
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,bugprone-signed-bitwise): fcntl() is variadic and its flags are signed
  const int flags = fcntl(socket, F_GETFL, 0);
  return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,bugprone-signed-bitwise)
}

/**
 * @brief A function given as a C pointer and its argument, which
 *        `RunInBackground()` hands its thread.
 */
struct BackgroundJob {
  void (*function)(void *);  ///< The function, not `NULL`; no default.
  void *argument;            ///< What it gets, any; no default.
};

}  // namespace

void PreventSigpipe(int connection) {
#ifdef SO_NOSIGPIPE
  const int on = 1;
  static_cast<void>(setsockopt(connection, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on));  // without it a send to a closed connection stops the program
#else
  static_cast<void>(connection);  // `kSendFlags` has `MSG_NOSIGNAL`
#endif
}

int TcpConnect(const char *host, const char *port) {
  addrinfo hints{};
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  addrinfo *info = nullptr;
  if (getaddrinfo(host, port, &hints, &info) != 0 || info == nullptr) {
    return kNoSuchHost;
  }
  int connection = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
  if (connection >= 0) {
    PreventSigpipe(connection);
    if (connect(connection, info->ai_addr, info->ai_addrlen) != 0) {
      static_cast<void>(close(connection));
      connection = kCannotConnect;
    }
  } else {
    connection = kCannotConnect;
  }
  freeaddrinfo(info);
  return connection;
}

int TcpReceive(int connection, std::span<std::byte> buffer) {
  // The host's recv() gives 0 for an empty buffer as for the peer's end, so
  // nothing asked for is answered before it is asked.
  if (buffer.empty()) {
    return 0;
  }
  const ssize_t received = recv(connection, buffer.data(), buffer.size(), MSG_DONTWAIT);
  // 0 is the peer's end of the connection, which the emulator sees as broken.
  return received == 0 ? kBroken : Moved(received);
}

int TcpSend(int connection, std::span<const std::byte> data) {
  if (data.empty()) {
    return 0;
  }
  return Moved(send(connection, data.data(), data.size(), kSendFlags));
}

void TcpShutdown(int connection) {
  if (connection >= 0) {
    static_cast<void>(shutdown(connection, SHUT_WR));  // a broken connection shows at the next TcpReceive()
  }
}

void CloseSocket(int socket) {
  if (socket >= 0) {
    static_cast<void>(close(socket));  // nothing is left to do about a socket that fails to close
  }
}

std::optional<LoopbackListener> ListenOnLoopback(std::uint16_t port, int backlog) {  // NOLINT(bugprone-easily-swappable-parameters): the port, then the backlog, as bind() and listen() take them
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) {
    return std::nullopt;
  }
  const int on = 1;
  static_cast<void>(setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on));  // a failure only means a restart waits for the old port
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = htons(port);
  socklen_t length = sizeof address;
  // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API takes an IPv4 address as a sockaddr
  const bool ready = bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof address) == 0 && listen(listener, backlog) == 0 &&
                     getsockname(listener, reinterpret_cast<sockaddr *>(&address), &length) == 0 && MakeNonBlocking(listener);
  // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
  if (!ready) {
    CloseSocket(listener);
    return std::nullopt;
  }
  return LoopbackListener{.socket = listener, .port = ntohs(address.sin_port)};
}

std::optional<AcceptedConnection> AcceptWaiting(int listener) {
  sockaddr_in peer{};
  socklen_t length = sizeof peer;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API gives an IPv4 address as a sockaddr
  const int accepted = accept(listener, reinterpret_cast<sockaddr *>(&peer), &length);
  if (accepted < 0) {
    return std::nullopt;
  }
  PreventSigpipe(accepted);
  return AcceptedConnection{.connection = accepted, .source = ntohl(peer.sin_addr.s_addr)};
}

int UdpOpen() { return socket(AF_INET, SOCK_DGRAM, 0); }

int UdpSend(int handle, UdpAddress to, std::span<const std::byte> data) {
  if (data.empty()) {
    return 0;
  }
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(to.port));
  address.sin_addr.s_addr = to.ip;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API takes an IPv4 address as a sockaddr
  return Moved(sendto(handle, data.data(), data.size(), MSG_DONTWAIT, reinterpret_cast<const sockaddr *>(&address),
                      sizeof address));
}

int UdpReceive(int handle, std::span<std::byte> buffer, UdpAddress &from) {
  sockaddr_in address{};
  socklen_t length = sizeof address;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the BSD socket API gives an IPv4 address as a sockaddr
  const ssize_t received = recvfrom(handle, buffer.data(), buffer.size(), MSG_DONTWAIT, reinterpret_cast<sockaddr *>(&address),
                                    &length);
  if (received >= 0) {
    from.ip = address.sin_addr.s_addr;
    from.port = ntohs(address.sin_port);
  }
  return Moved(received);
}

std::optional<std::uint32_t> NameServerIn(std::string_view text) {
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = TrimmedText(text.substr(0, end), kBlanks);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    if (!line.starts_with(kNameServer)) {
      continue;
    }
    const std::string_view rest = line.substr(kNameServer.size());
    if (rest.empty() || kBlanks.find(rest.front()) == std::string_view::npos) {
      continue;  // a word that only starts with "nameserver"
    }
    const std::string address{TrimmedText(rest, kBlanks)};
    in_addr parsed{};
    if (inet_pton(AF_INET, address.c_str(), &parsed) == 1) {
      return parsed.s_addr;
    }
  }
  return std::nullopt;
}

std::optional<std::uint32_t> HostNameServer() {
  std::ifstream file(kResolvConf);
  if (!file) {
    return std::nullopt;
  }
  std::string text(kResolvConfBytesMax, '\0');
  file.read(text.data(), static_cast<std::streamsize>(text.size()));
  text.resize(static_cast<std::size_t>(file.gcount()));
  return NameServerIn(text);
}

bool RunInBackground(void (*function)(void *), void *argument) {
  try {
    std::thread([job = BackgroundJob{.function = function, .argument = argument}] { job.function(job.argument); }).detach();
  } catch (const std::system_error &) {
    return false;
  }
  return true;
}

}  // namespace prvsly::desktop
