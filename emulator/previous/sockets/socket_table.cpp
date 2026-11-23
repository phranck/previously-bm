/**
 * @file socket_table.cpp
 * @brief The sockets of the NeXT's network: see `socket_table.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sockets/socket_table.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "host/networking.h"
#include "host/system.h"

// <sys/socket.h> before <arpa/inet.h>, which names socklen_t on the Pi
// without including it.
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>

#include <algorithm>
#include <bit>
#include <cerrno>
#include <new>
#include <string_view>

namespace prvsly {

namespace {

/// The first of the dynamic ports (RFC 6335): `49152`, where
/// `SocketTable::EphemeralPort()` chooses from.
constexpr std::uint16_t kFirstEphemeralPort = 49152;
/// The last port: `65535`, after which the choice starts again from
/// `kFirstEphemeralPort`.
constexpr std::uint16_t kLastPort = 65535;
/// The dynamic ports there are: `16384`, more than `SocketTable::kSockets`,
/// so a free one is always found.
constexpr std::size_t kEphemeralPorts = kLastPort - kFirstEphemeralPort + 1;
/// 127.0.0.0/8's mask, host byte order: `0xFF000000`.
constexpr std::uint32_t kLoopbackMask = 0xFF000000U;
/// 127.0.0.0/8, host byte order: `0x7F000000`. An address in it stays in
/// memory; any other goes to the machine's network.
constexpr std::uint32_t kLoopbackNet = 0x7F000000U;
/// What the machine's TCP is read in at a time: `2048` bytes, the size of a
/// socket's read ahead.
constexpr std::size_t kReadAheadBytes = 2048;
/// The longest datagram from outside that is taken whole: `2048` bytes.
constexpr std::size_t kOutsideDatagramBytes = 2048;
/// An IPv4 address's bytes: `4`, written as dotted text for the connection.
constexpr std::size_t kAddressBytes = 4;

/**
 * @brief Whether an address is on 127.0.0.0/8.
 * @param ip The address, network byte order.
 * @return `true` if it is, `false` if not.
 */
bool IsLoopback(std::uint32_t ip) {
  return (ntohl(ip) & kLoopbackMask) == kLoopbackNet;
}

/**
 * @brief A call that succeeded.
 * @param value What it gives, `0` by default.
 * @return The result, without an error.
 */
SocketResult Ok(std::int64_t value = 0) {
  return {.value = value};
}

/**
 * @brief A call that failed.
 * @param error The `errno` value, not `0`.
 * @return The result: `-1` and the error.
 */
SocketResult Fail(int error) {
  return {.value = -1, .error = error};
}

/**
 * @brief Makes a connection out, in the background
 *        (`prvsly_run_in_background()`).
 *
 * It waits in `prvsly_tcp_connect()`, sets the job's `result`, and then its
 * `done`, after which it touches the job no more.
 *
 * @param argument The `ConnectJob`.
 */
void RunConnect(void *argument) {
  auto *job = static_cast<ConnectJob *>(argument);
  job->result = prvsly_tcp_connect(job->host.data(), job->port.data());
  job->done.store(true, std::memory_order_release);
}

}  // namespace

SocketTable::~SocketTable() {
  for (Socket &socket : m_Sockets) {
    // A job the background still works on stays: the background writes into it.
    if (socket.job != nullptr && socket.job->done.load(std::memory_order_acquire)) {
      delete socket.job;  // NOLINT(cppcoreguidelines-owning-memory): made in Connect(), see above
      socket.job = nullptr;
    }
  }
}

SocketTable::Socket *SocketTable::Find(std::size_t socket) {
  if (socket >= kSockets) {
    return nullptr;
  }
  Socket &found = At(std::span{m_Sockets}, socket);
  return found.state == State::kFree || found.state == State::kOrphan ? nullptr : &found;
}

int SocketTable::FreePlace() const {
  for (std::size_t place = 0; place < kSockets; ++place) {
    if (At(std::span{m_Sockets}, place).state == State::kFree) {
      return static_cast<int>(place);
    }
  }
  return kNone;
}

void SocketTable::Release(Socket &socket) {
  socket = Socket{};
}

bool SocketTable::PortInUse(SocketKind kind, std::uint16_t port) const {
  return std::ranges::any_of(m_Sockets, [&](const Socket &socket) {
    return socket.state != State::kFree && socket.kind == kind && socket.local.port == port;
  });
}

std::uint16_t SocketTable::EphemeralPort(SocketKind kind) {
  // There are fewer sockets than dynamic ports, so one of the next
  // kSockets + 1 is free.
  static_assert(kSockets < kEphemeralPorts, "more dynamic ports than sockets");
  while (true) {
    if (m_nNextPort < kFirstEphemeralPort) {
      m_nNextPort = kFirstEphemeralPort;
    }
    const std::uint16_t port = htons(m_nNextPort);
    m_nNextPort = m_nNextPort == kLastPort ? kFirstEphemeralPort : static_cast<std::uint16_t>(m_nNextPort + 1);
    if (!PortInUse(kind, port)) {
      return port;
    }
  }
}

SocketResult SocketTable::Open(SocketKind kind) {
  const int place = FreePlace();
  if (place == kNone) {
    return Fail(EMFILE);
  }
  Socket &socket = At(std::span{m_Sockets}, static_cast<std::size_t>(place));
  Release(socket);
  socket.state = State::kNew;
  socket.kind = kind;
  return Ok(place);
}

SocketResult SocketTable::Bind(std::size_t socket, SocketAddress address) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (address.port == 0) {
    address.port = EphemeralPort(found->kind);
  } else if (PortInUse(found->kind, address.port)) {
    return Fail(EADDRINUSE);
  }
  found->local = address;
  found->loopback = IsLoopback(address.ip);
  return Ok();
}

SocketResult SocketTable::Listen(std::size_t socket) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->kind != SocketKind::kStream) {
    return Fail(EOPNOTSUPP);
  }
  if (found->local.port == 0) {
    found->local.port = EphemeralPort(SocketKind::kStream);
  }
  found->state = State::kListening;
  return Ok();
}

SocketResult SocketTable::Accept(std::size_t socket, SocketAddress &peer) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->state != State::kListening) {
    return Fail(EINVAL);
  }
  if (found->waiting_count == 0) {
    return Fail(EAGAIN);
  }
  const int accepted = found->waiting.front();
  std::shift_left(found->waiting.begin(), found->waiting.end(), 1);
  --found->waiting_count;
  peer = At(std::span{m_Sockets}, static_cast<std::size_t>(accepted)).remote;
  return Ok(accepted);
}

SocketResult SocketTable::ConnectLoopback(std::size_t socket, SocketAddress address) {
  Socket &connecting = At(std::span{m_Sockets}, socket);
  for (Socket &listener : m_Sockets) {
    if (listener.state != State::kListening || listener.local.port != address.port ||
        !(listener.loopback || listener.local.ip == htonl(INADDR_ANY))) {
      continue;
    }
    if (listener.waiting_count == kWaitingConnections) {
      break;
    }
    const int place = FreePlace();
    if (place == kNone) {
      return Fail(EMFILE);
    }
    Socket &accepted = At(std::span{m_Sockets}, static_cast<std::size_t>(place));
    Release(accepted);
    if (connecting.local.port == 0) {
      connecting.local.port = EphemeralPort(SocketKind::kStream);
    }
    connecting.local.ip = htonl(INADDR_LOOPBACK);
    connecting.loopback = true;
    connecting.remote = address;
    connecting.state = State::kConnected;
    connecting.peer = place;
    accepted.state = State::kConnected;
    accepted.kind = SocketKind::kStream;
    accepted.loopback = true;
    accepted.local = {.ip = htonl(INADDR_LOOPBACK), .port = address.port};
    accepted.remote = connecting.local;
    accepted.peer = static_cast<int>(socket);
    At(std::span{listener.waiting}, listener.waiting_count) = place;
    ++listener.waiting_count;
    return Ok();
  }
  connecting.state = State::kFailed;
  connecting.error = ECONNREFUSED;
  return Fail(ECONNREFUSED);
}

SocketResult SocketTable::Connect(std::size_t socket, SocketAddress address) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->kind == SocketKind::kDatagram) {
    found->remote = address;  // where send() goes
    return Ok();
  }
  if (found->state != State::kNew) {
    return Fail(found->state == State::kConnecting ? EALREADY : EISCONN);
  }
  if (IsLoopback(address.ip)) {
    return ConnectLoopback(socket, address);
  }
  auto *job = new (std::nothrow) ConnectJob{};  // NOLINT(cppcoreguidelines-owning-memory): shared with the background task, freed by Reap()
  if (job == nullptr) {
    return Fail(ENOMEM);
  }
  const auto bytes = std::bit_cast<std::array<std::uint8_t, kAddressBytes>>(address.ip);
  TextLine host;
  host << std::get<0>(bytes) << '.' << std::get<1>(bytes) << '.' << std::get<2>(bytes) << '.' << std::get<3>(bytes);
  CopyText(host.View(), job->host);
  TextLine port;
  port << ntohs(address.port);
  CopyText(port.View(), job->port);
  found->remote = address;
  found->job = job;
  found->state = State::kConnecting;
  if (prvsly_run_in_background(RunConnect, job) == 0) {
    delete job;  // NOLINT(cppcoreguidelines-owning-memory): never handed to the background
    found->job = nullptr;
    found->state = State::kFailed;
    found->error = ENETUNREACH;
    return Fail(ENETUNREACH);
  }
  return Fail(EINPROGRESS);
}

SocketResult SocketTable::SendStream(Socket &socket, std::span<const std::uint8_t> data) {
  switch (socket.state) {
    case State::kConnecting:
      return Fail(EAGAIN);
    case State::kFailed:
      return Fail(socket.error != 0 ? socket.error : ECONNREFUSED);
    case State::kConnected:
      break;
    default:
      return Fail(socket.state == State::kClosed ? EPIPE : ENOTCONN);
  }
  if (socket.sending_ended) {
    return Fail(EPIPE);
  }
  if (data.empty()) {
    return Ok();
  }
  if (socket.loopback) {
    // The other end's shutdown() ends only its sending: this end still sends.
    if (socket.peer == kNone) {
      return Fail(EPIPE);
    }
    const std::size_t taken = At(std::span{m_Sockets}, static_cast<std::size_t>(socket.peer)).ring.Put(data);
    return taken > 0 ? Ok(static_cast<std::int64_t>(taken)) : Fail(EAGAIN);
  }
  const int sent = prvsly_tcp_send(socket.tcp, data.data(), static_cast<unsigned>(data.size()));
  if (sent < 0) {
    socket.state = State::kClosed;
    return Fail(EPIPE);
  }
  return sent > 0 ? Ok(sent) : Fail(EAGAIN);
}

SocketResult SocketTable::ReceiveStream(Socket &socket, std::span<std::uint8_t> data) {
  if (socket.state == State::kConnecting) {
    return Fail(EAGAIN);
  }
  if (socket.state == State::kFailed) {
    return Fail(socket.error != 0 ? socket.error : ECONNREFUSED);
  }
  if (socket.state == State::kNew || socket.state == State::kListening) {
    return Fail(ENOTCONN);
  }
  if (data.empty()) {
    return Ok();
  }
  if (socket.loopback) {
    const std::size_t taken = socket.ring.Take(data);
    if (taken > 0) {
      return Ok(static_cast<std::int64_t>(taken));
    }
    return socket.peer_gone || socket.peer == kNone ? Ok() : Fail(EAGAIN);
  }
  const int filled = FillStream(socket);
  if (filled < 0) {
    return Ok();  // the end of the connection
  }
  if (filled == 0) {
    return Fail(EAGAIN);
  }
  const std::size_t count = std::min(data.size(), socket.read_length - socket.read_position);
  std::ranges::copy(socket.read_ahead.Span().subspan(socket.read_position, count), data.begin());
  socket.read_position += count;
  return Ok(static_cast<std::int64_t>(count));
}

SocketResult SocketTable::SendLoopback(Socket &socket, std::span<const std::uint8_t> data, std::uint16_t port) {
  if (socket.local.port == 0) {
    socket.local.port = EphemeralPort(SocketKind::kDatagram);
  }
  const auto length = static_cast<std::int64_t>(data.size());
  for (Socket &receiver : m_Sockets) {
    if (receiver.state == State::kFree || receiver.state == State::kOrphan || receiver.kind != SocketKind::kDatagram ||
        receiver.local.port != port || !(receiver.loopback || receiver.local.ip == htonl(INADDR_ANY))) {
      continue;
    }
    if (receiver.queue_count == kQueuedDatagrams) {
      return Ok(length);  // dropped, as a full network would
    }
    Datagram &datagram = At(std::span{receiver.queue}, (receiver.queue_first + receiver.queue_count) % kQueuedDatagrams);
    if (!datagram.bytes.Allocate(data.size())) {
      return Fail(ENOMEM);
    }
    std::ranges::copy(data, datagram.bytes.Span().begin());
    datagram.from = {.ip = htonl(INADDR_LOOPBACK), .port = socket.local.port};
    ++receiver.queue_count;
    return Ok(length);
  }
  return Ok(length);  // nobody there: lost, as UDP is
}

SocketResult SocketTable::Send(std::size_t socket, std::span<const std::uint8_t> data, const SocketAddress *to) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->kind == SocketKind::kStream) {
    return SendStream(*found, data);
  }
  const SocketAddress destination = to != nullptr ? *to : found->remote;
  if (destination.port == 0) {
    return Fail(EDESTADDRREQ);
  }
  if (IsLoopback(destination.ip)) {
    return SendLoopback(*found, data, destination.port);
  }
  if (found->udp == kNone) {
    found->udp = prvsly_udp_open();
    if (found->udp == kNone) {
      return Fail(ENETUNREACH);
    }
  }
  const int sent = prvsly_udp_send(found->udp, destination.ip, ntohs(destination.port), data.data(),
                                   static_cast<unsigned>(data.size()));
  if (sent < 0) {
    return Fail(ENETUNREACH);
  }
  return Ok(sent > 0 ? sent : static_cast<std::int64_t>(data.size()));  // a full queue drops it
}

SocketResult SocketTable::Receive(std::size_t socket, std::span<std::uint8_t> data, SocketAddress *from) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->kind == SocketKind::kStream) {
    const SocketResult received = ReceiveStream(*found, data);
    if (received.error == 0 && from != nullptr) {
      *from = found->remote;
    }
    return received;
  }
  Datagram *datagram = nullptr;
  if (found->queue_count > 0) {
    datagram = &At(std::span{found->queue}, found->queue_first);
    found->queue_first = (found->queue_first + 1) % kQueuedDatagrams;
    --found->queue_count;
  } else if (FillDatagram(*found)) {
    datagram = &found->outside;
  } else {
    return Fail(EAGAIN);
  }
  const std::span<const std::uint8_t> bytes = datagram->bytes.Span();
  const std::size_t count = std::min(data.size(), bytes.size());
  std::ranges::copy(bytes.first(count), data.begin());
  if (from != nullptr) {
    *from = datagram->from;
  }
  datagram->bytes.Reset();
  return Ok(static_cast<std::int64_t>(count));
}

SocketResult SocketTable::Shutdown(std::size_t socket, bool sending) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (!sending || found->kind != SocketKind::kStream || found->state != State::kConnected || found->sending_ended) {
    return Ok();
  }
  found->sending_ended = true;
  if (found->loopback) {
    if (found->peer != kNone) {
      At(std::span{m_Sockets}, static_cast<std::size_t>(found->peer)).peer_gone = true;
    }
  } else {
    prvsly_tcp_shutdown(found->tcp);
  }
  return Ok();
}

SocketResult SocketTable::Close(std::size_t socket) {
  Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  if (found->loopback && found->peer != kNone) {
    Socket &other = At(std::span{m_Sockets}, static_cast<std::size_t>(found->peer));
    other.peer_gone = true;
    other.peer = kNone;
  }
  if (found->state == State::kListening) {
    // Connections nobody accepted: their other ends see the end.
    for (const int place : std::span{found->waiting}.first(found->waiting_count)) {
      Socket &waiting = At(std::span{m_Sockets}, static_cast<std::size_t>(place));
      if (waiting.peer != kNone) {
        Socket &other = At(std::span{m_Sockets}, static_cast<std::size_t>(waiting.peer));
        other.peer_gone = true;
        other.peer = kNone;
      }
      Release(waiting);
    }
  }
  if (found->tcp != kNone) {
    prvsly_tcp_close(found->tcp);
  }
  if (found->udp != kNone) {
    prvsly_udp_close(found->udp);
  }
  if (found->state == State::kConnecting && found->job != nullptr) {
    // The connection goes on in the background: Reap() frees it once done.
    found->state = State::kOrphan;
    found->tcp = kNone;
    found->udp = kNone;
    return Ok();
  }
  Release(*found);
  return Ok();
}

SocketResult SocketTable::LocalAddress(std::size_t socket, SocketAddress &address) {
  const Socket *found = Find(socket);
  if (found == nullptr) {
    return Fail(EBADF);
  }
  address = found->local;
  return Ok();
}

bool SocketTable::Exists(std::size_t socket) const {
  if (socket >= kSockets) {
    return false;
  }
  const State state = At(std::span{m_Sockets}, socket).state;
  return state != State::kFree && state != State::kOrphan;
}

bool SocketTable::Readable(std::size_t socket) {
  Socket &found = At(std::span{m_Sockets}, socket);
  switch (found.state) {
    case State::kListening:
      return found.waiting_count > 0;
    case State::kFailed:
    case State::kClosed:
      return true;
    case State::kConnecting:
      return false;
    default:
      break;
  }
  if (found.kind == SocketKind::kDatagram) {
    return found.queue_count > 0 || FillDatagram(found);
  }
  if (found.state != State::kConnected) {
    return false;
  }
  if (found.loopback) {
    return found.ring.Size() > 0 || found.peer_gone || found.peer == kNone;
  }
  return FillStream(found) != 0;
}

bool SocketTable::Writable(std::size_t socket) {
  const Socket &found = At(std::span{m_Sockets}, socket);
  if (found.kind == SocketKind::kDatagram || found.state == State::kFailed) {
    return true;
  }
  if (found.state != State::kConnected) {
    return false;
  }
  if (!found.loopback) {
    return true;
  }
  return found.peer != kNone && !At(std::span{m_Sockets}, static_cast<std::size_t>(found.peer)).ring.Full();
}

std::size_t SocketTable::ReadableBytes(std::size_t socket) {
  Socket &found = At(std::span{m_Sockets}, socket);
  if (found.kind == SocketKind::kDatagram) {
    if (found.queue_count > 0) {
      return At(std::span{found.queue}, found.queue_first).bytes.Span().size();
    }
    return FillDatagram(found) ? found.outside.bytes.Span().size() : 0;
  }
  if (found.loopback) {
    return found.ring.Size();
  }
  return found.state == State::kConnected && FillStream(found) > 0 ? found.read_length - found.read_position : 0;
}

int SocketTable::FillStream(Socket &socket) {
  if (socket.read_position < socket.read_length) {
    return 1;
  }
  if (socket.tcp == kNone) {
    return -1;
  }
  if (socket.read_ahead.Empty() && !socket.read_ahead.Allocate(kReadAheadBytes)) {
    return 0;
  }
  const std::span<std::uint8_t> buffer = socket.read_ahead.Span();
  const int got = prvsly_tcp_recv(socket.tcp, buffer.data(), static_cast<unsigned>(buffer.size()));
  if (got < 0) {
    prvsly_tcp_close(socket.tcp);
    socket.tcp = kNone;
    socket.state = State::kClosed;
    return -1;
  }
  socket.read_position = 0;
  socket.read_length = static_cast<std::size_t>(got);
  return got > 0 ? 1 : 0;
}

bool SocketTable::FillDatagram(Socket &socket) {
  if (!socket.outside.bytes.Empty()) {
    return true;
  }
  if (socket.udp == kNone) {
    return false;
  }
  std::array<std::uint8_t, kOutsideDatagramBytes> buffer{};
  std::uint32_t ip = 0;
  unsigned port = 0;
  const int got = prvsly_udp_recv(socket.udp, buffer.data(), static_cast<unsigned>(buffer.size()), &ip, &port);
  if (got <= 0 || !socket.outside.bytes.Allocate(static_cast<std::size_t>(got))) {
    return false;
  }
  std::ranges::copy(std::span{buffer}.first(static_cast<std::size_t>(got)), socket.outside.bytes.Span().begin());
  socket.outside.from = {.ip = ip, .port = htons(static_cast<std::uint16_t>(port))};
  return true;
}

void SocketTable::Reap() {
  for (Socket &socket : m_Sockets) {
    if (socket.job == nullptr || !socket.job->done.load(std::memory_order_acquire)) {
      continue;
    }
    const int result = socket.job->result;
    delete socket.job;  // NOLINT(cppcoreguidelines-owning-memory): made in Connect(), done in the background
    socket.job = nullptr;
    if (socket.state == State::kOrphan) {
      if (result >= 0) {
        prvsly_tcp_close(result);
      }
      Release(socket);
      continue;
    }
    if (result >= 0) {
      socket.tcp = result;
      socket.state = State::kConnected;
    } else {
      socket.state = State::kFailed;
      socket.error = result == PRVSLY_SOCKET_NO_SUCH_HOST ? EHOSTUNREACH : ECONNREFUSED;
    }
  }
}

}  // namespace prvsly
