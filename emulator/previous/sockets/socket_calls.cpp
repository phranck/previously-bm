/**
 * @file socket_calls.cpp
 * @brief BSD's socket calls on the NeXT network's sockets: see
 *        `socket_calls.h`.
 *
 * Turns descriptors into places in the table (`socket_table.hpp`),
 * `sockaddr` into addresses and back, and the table's errors into `errno`.
 * Descriptors below `PRVSLY_SOCKET_FIRST` are files, which `write()`,
 * `close()` and `fcntl()` hand to the C library.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sockets/socket_calls.h"

#include "core/text/copy_text.hpp"
#include "emulator/previous/sockets/socket_table.hpp"
#include "host/networking.h"

// <sys/socket.h> before <arpa/inet.h>, which names socklen_t on the Pi
// without including it.
#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>

namespace {

/// The NeXT network's sockets; only the emulator's thread touches them.
prvsly::SocketTable s_Table;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one network, see above

/// What a call that fails returns, with `errno` set: `-1`, as BSD's calls
/// return.
constexpr int kFailed = -1;

/**
 * @brief A socket's place in the table.
 * @param fd The descriptor, any.
 * @return Its place, `0` to `PRVSLY_SOCKET_COUNT` less one, open or not; or
 *         `std::nullopt` for a descriptor that is no socket here.
 */
std::optional<std::size_t> Place(int fd) {
  const int index = prvsly_socket_index(fd);
  if (index < 0) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(index);
}

/**
 * @brief A socket's descriptor.
 * @param place Its place in the table, `0` to `PRVSLY_SOCKET_COUNT` less
 *        one.
 * @return The descriptor, `PRVSLY_SOCKET_FIRST` plus the place.
 */
int Descriptor(std::int64_t place) {
  return static_cast<int>(place) + PRVSLY_SOCKET_FIRST;
}

/**
 * @brief A table's result as a call gives it.
 * @param result The result.
 * @return Its value, or `-1` with `errno` set to its error.
 */
std::int64_t Report(prvsly::SocketResult result) {
  if (result.error != 0) {
    errno = result.error;
    return kFailed;
  }
  return result.value;
}

/**
 * @brief Fails a call.
 * @param error The `errno` value, any.
 * @return `-1`, `kFailed`.
 */
int Fail(int error) {
  errno = error;
  return kFailed;
}

/**
 * @brief An `AF_INET` address from a `sockaddr`.
 * @param address The `sockaddr`, or `NULL`.
 * @param length Its bytes, at least a `sockaddr_in`'s.
 * @return The address, or `std::nullopt` for `NULL`, a shorter length, or
 *         one that is no `AF_INET` address.
 */
std::optional<prvsly::SocketAddress> ReadAddress(const sockaddr *address, socklen_t length) {
  if (address == nullptr || length < sizeof(sockaddr_in)) {
    return std::nullopt;
  }
  sockaddr_in in{};
  std::memcpy(&in, address, sizeof in);
  if (in.sin_family != AF_INET) {
    return std::nullopt;
  }
  return prvsly::SocketAddress{.ip = in.sin_addr.s_addr, .port = in.sin_port};
}

/**
 * @brief Writes an address as a `sockaddr_in`, cut to fit.
 * @param source The address.
 * @param address Where it goes; nothing for `NULL`.
 * @param length The bytes @p address holds, then a `sockaddr_in`'s;
 *        nothing is written for `NULL`.
 */
void WriteAddress(prvsly::SocketAddress source, sockaddr *address, socklen_t *length) {
  if (address == nullptr || length == nullptr) {
    return;
  }
  sockaddr_in in{};
  in.sin_family = AF_INET;
  in.sin_addr.s_addr = source.ip;
  in.sin_port = source.port;
  std::memcpy(address, &in, std::min<std::size_t>(*length, sizeof in));
  *length = sizeof in;
}

/**
 * @brief Bytes to send, from a C call's pointer and length.
 * @param data The pointer; `NULL` for none, whatever the length.
 * @param length The bytes.
 * @return The bytes; empty for `NULL`.
 */
std::span<const std::uint8_t> Bytes(const void *data, std::size_t length) {
  return data == nullptr ? std::span<const std::uint8_t>{} : std::span{static_cast<const std::uint8_t *>(data), length};
}

/**
 * @brief Room for bytes, from a C call's pointer and length.
 * @param data The pointer; `NULL` for none, whatever the length.
 * @param length The bytes it holds.
 * @return The room; empty for `NULL`.
 */
std::span<std::uint8_t> Room(void *data, std::size_t length) {
  return data == nullptr ? std::span<std::uint8_t>{} : std::span{static_cast<std::uint8_t *>(data), length};
}

}  // namespace

// NOLINTBEGIN(bugprone-easily-swappable-parameters): BSD's calls, their parameters as BSD has them
extern "C" {

int prvsly_socket(int domain, int type, int /*protocol*/) {
  if (domain != AF_INET || (type != SOCK_STREAM && type != SOCK_DGRAM)) {
    return Fail(EAFNOSUPPORT);  // no raw (ICMP) sockets: no ping
  }
  const prvsly::SocketResult opened =
      s_Table.Open(type == SOCK_STREAM ? prvsly::SocketKind::kStream : prvsly::SocketKind::kDatagram);
  return opened.error != 0 ? static_cast<int>(Report(opened)) : Descriptor(opened.value);
}

int prvsly_socket_bind(int fd, const struct sockaddr *address, socklen_t length) {
  const std::optional<std::size_t> place = Place(fd);
  const std::optional<prvsly::SocketAddress> local = ReadAddress(address, length);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  if (!local.has_value()) {
    return Fail(EINVAL);
  }
  return static_cast<int>(Report(s_Table.Bind(*place, *local)));
}

int prvsly_socket_listen(int fd, int /*backlog*/) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? static_cast<int>(Report(s_Table.Listen(*place))) : Fail(EBADF);
}

int prvsly_socket_accept(int fd, struct sockaddr *address, socklen_t *length) {
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  prvsly::SocketAddress peer;
  const prvsly::SocketResult accepted = s_Table.Accept(*place, peer);
  if (accepted.error != 0) {
    return static_cast<int>(Report(accepted));
  }
  WriteAddress(peer, address, length);
  return Descriptor(accepted.value);
}

int prvsly_socket_connect(int fd, const struct sockaddr *address, socklen_t length) {
  const std::optional<std::size_t> place = Place(fd);
  const std::optional<prvsly::SocketAddress> remote = ReadAddress(address, length);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  if (!remote.has_value()) {
    return Fail(EINVAL);
  }
  return static_cast<int>(Report(s_Table.Connect(*place, *remote)));
}

ssize_t prvsly_socket_send(int fd, const void *data, size_t length, int /*flags*/) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? Report(s_Table.Send(*place, Bytes(data, length), nullptr)) : Fail(EBADF);
}

ssize_t prvsly_socket_recv(int fd, void *data, size_t length, int /*flags*/) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? Report(s_Table.Receive(*place, Room(data, length), nullptr)) : Fail(EBADF);
}

ssize_t prvsly_socket_sendto(int fd, const void *data, size_t length, int /*flags*/, const struct sockaddr *to,
                             socklen_t to_length) {
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  if (to == nullptr) {
    return Report(s_Table.Send(*place, Bytes(data, length), nullptr));
  }
  const std::optional<prvsly::SocketAddress> destination = ReadAddress(to, to_length);
  if (!destination.has_value()) {
    return Fail(EINVAL);
  }
  return Report(s_Table.Send(*place, Bytes(data, length), &*destination));
}

ssize_t prvsly_socket_recvfrom(int fd, void *data, size_t length, int /*flags*/, struct sockaddr *from,
                               socklen_t *from_length) {
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  prvsly::SocketAddress sender;
  const prvsly::SocketResult received = s_Table.Receive(*place, Room(data, length), &sender);
  if (received.error == 0) {
    WriteAddress(sender, from, from_length);
  }
  return Report(received);
}

int prvsly_socket_shutdown(int fd, int how) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? static_cast<int>(Report(s_Table.Shutdown(*place, how == SHUT_WR || how == SHUT_RDWR)))
                           : Fail(EBADF);
}

int prvsly_socket_setsockopt(int fd, int /*level*/, int /*name*/, const void * /*value*/, socklen_t /*length*/) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() && s_Table.Exists(*place) ? 0 : Fail(EBADF);
}

int prvsly_socket_getsockname(int fd, struct sockaddr *address, socklen_t *length) {
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return Fail(EBADF);
  }
  prvsly::SocketAddress local;
  const prvsly::SocketResult found = s_Table.LocalAddress(*place, local);
  if (found.error == 0) {
    WriteAddress(local, address, length);
  }
  return static_cast<int>(Report(found));
}

int prvsly_socket_select(int count, prvsly_socket_set *read_set, prvsly_socket_set *write_set, prvsly_socket_set *error_set,
                         struct timeval * /*timeout*/) {
  s_Table.Reap();
  prvsly_socket_set readable{};
  prvsly_socket_set writable{};
  int ready = 0;
  const int end = std::min(count, PRVSLY_SOCKET_FIRST + PRVSLY_SOCKET_COUNT);
  for (int fd = PRVSLY_SOCKET_FIRST; fd < end; ++fd) {
    const auto place = static_cast<std::size_t>(fd - PRVSLY_SOCKET_FIRST);  // within the table, as the loop's bounds are
    if (!s_Table.Exists(place)) {
      continue;
    }
    if (prvsly_socket_set_has(fd, read_set) != 0 && s_Table.Readable(place)) {
      prvsly_socket_set_put(fd, &readable, 1);
      ++ready;
    }
    if (prvsly_socket_set_has(fd, write_set) != 0 && s_Table.Writable(place)) {
      prvsly_socket_set_put(fd, &writable, 1);
      ++ready;
    }
  }
  if (read_set != nullptr) {
    *read_set = readable;
  }
  if (write_set != nullptr) {
    *write_set = writable;
  }
  if (error_set != nullptr) {
    *error_set = prvsly_socket_set{};
  }
  return ready;
}

int prvsly_socket_close(int fd) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? static_cast<int>(Report(s_Table.Close(*place))) : close(fd);
}

ssize_t prvsly_socket_write(int fd, const void *data, size_t length) {
  const std::optional<std::size_t> place = Place(fd);
  return place.has_value() ? Report(s_Table.Send(*place, Bytes(data, length), nullptr)) : write(fd, data, length);
}

int prvsly_socket_ioctl(int fd, unsigned long request, ...) {
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return Fail(ENOTTY);  // nothing here asks it of a file
  }
  if (!s_Table.Exists(*place)) {
    return Fail(EBADF);
  }
  if (request == FIONBIO) {
    return 0;  // no socket here waits anyway
  }
  if (request != FIONREAD) {
    return Fail(EINVAL);
  }
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay): BSD's ioctl() takes its argument so
  va_list arguments;
  va_start(arguments, request);
  int *available = va_arg(arguments, int *);
  va_end(arguments);
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay)
  if (available == nullptr) {
    return Fail(EINVAL);
  }
  *available = static_cast<int>(s_Table.ReadableBytes(*place));
  return 0;
}

int prvsly_socket_fcntl(int fd, int command, ...) {
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay): BSD's fcntl() takes its argument so
  va_list arguments;
  va_start(arguments, command);
  const int argument = va_arg(arguments, int);
  va_end(arguments);
  const std::optional<std::size_t> place = Place(fd);
  if (!place.has_value()) {
    return fcntl(fd, command, argument);
  }
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,cppcoreguidelines-pro-bounds-array-to-pointer-decay)
  if (!s_Table.Exists(*place)) {
    return Fail(EBADF);
  }
  return command == F_GETFL ? O_RDWR | O_NONBLOCK : 0;  // F_SETFL O_NONBLOCK: no socket here waits anyway
}

int prvsly_socket_gethostname(char *name, size_t length) {
  if (name == nullptr || length == 0) {
    return Fail(EINVAL);
  }
  prvsly::CopyText(prvsly_network_name(), std::span<char>{name, length});
  return 0;
}

int prvsly_socket_getaddrinfo(const char * /*node*/, const char * /*service*/, const struct addrinfo * /*hints*/,
                              struct addrinfo ** /*result*/) {
  return EAI_FAIL;
}

}  // extern "C"
// NOLINTEND(bugprone-easily-swappable-parameters)
