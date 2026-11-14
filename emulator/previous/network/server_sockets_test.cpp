/**
 * @file server_sockets_test.cpp
 * @brief Tests checked allocation, rollback, polling and delivery of Previous's server sockets.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/network/rpc_record.hpp"
#include "emulator/previous/network/server_sockets.hpp"
#include "emulator/previous/sockets/socket_calls.h"
#include "host/log.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

extern "C" {
#include <rpc/csocket.h>
#include <rpc/tcpsocket.h>
#include <rpc/udpsocket.h>
#include <rpc/xdr.h>
#include <slirpmain.h>
}

namespace {

using prvsly::test::Check;
using prvsly::test::SetAllocationFailure;
using prvsly::test::SetAllocationFailureAfter;

constexpr const char *kName = "server sockets";
constexpr std::size_t kDescriptorSlots = PRVSLY_SOCKET_COUNT;
constexpr std::uint16_t kChosenPort = 4242;
constexpr std::uint16_t kRemotePort = 12345;
constexpr std::size_t kIoCapacity = 256;
constexpr std::size_t kNoMallocFailure = std::numeric_limits<std::size_t>::max();
constexpr std::size_t kXdrBytes = 1024 * 1024;

std::array<bool, kDescriptorSlots> g_Open{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): descriptor state of the host doubles
std::size_t g_nOpen = 0;                      // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
std::size_t g_nMallocBeforeFailure = kNoMallocFailure;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): C allocation failure state
bool g_bSocketFails = false;                 // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): socket failure controls
bool g_bBindFails = false;                   // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
bool g_bGetsocknameFails = false;            // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
bool g_bListenFails = false;                 // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
int g_nAcceptNext = -1;                      // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the next accepted descriptor, or none
unsigned g_nAcceptCalls = 0;                 // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): calls observed by tests
unsigned g_nReceiveCalls = 0;                // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as above
unsigned g_nLogs = 0;                        // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): log lines observed by tests
unsigned g_nRequests = 0;                    // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): delivered requests
std::array<std::uint8_t, kIoCapacity> g_Receive{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): bytes returned by recv
std::size_t g_nReceiveSize = 0;              // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): bytes available in g_Receive
std::size_t g_nReceiveOffset = 0;            // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): bytes already returned
std::size_t g_nReceiveChunkMax = 0;          // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): largest fragment returned at once
bool g_bReceiveClosed = false;               // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): recv returns an orderly close
bool g_bReceiveError = false;                // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): recv returns EIO
std::array<std::uint8_t, kIoCapacity> g_Datagram{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the next datagram
std::size_t g_nDatagramSize = 0;             // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): its bytes
unsigned g_nSendCalls = 0;                   // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): stream sends
unsigned g_nSendToCalls = 0;                 // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): datagram sends
bool g_bPartialSend = false;                 // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): return one byte less than requested
std::size_t g_nLastSendSize = 0;             // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): last sent bytes
std::array<std::uint8_t, kIoCapacity> g_LastSent{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): last sent content
std::uint16_t g_nLastToPort = 0;             // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): last datagram destination
std::size_t g_nLastRequestSize = 0;          // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): request bytes delivered
std::array<std::uint8_t, kIoCapacity> g_LastRequest{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): request content delivered

/** @brief Resets I/O observations without changing open descriptors. */
void ResetIo() {
  g_nAcceptNext = -1;
  g_nAcceptCalls = 0;
  g_nReceiveCalls = 0;
  g_nLogs = 0;
  g_nRequests = 0;
  g_nReceiveSize = 0;
  g_nReceiveOffset = 0;
  g_nReceiveChunkMax = 0;
  g_bReceiveClosed = false;
  g_bReceiveError = false;
  g_nDatagramSize = 0;
  g_nSendCalls = 0;
  g_nSendToCalls = 0;
  g_bPartialSend = false;
  g_nLastSendSize = 0;
  g_nLastToPort = 0;
  g_nLastRequestSize = 0;
}

/** @brief Resets all doubles. */
void ResetDoubles() {
  SetAllocationFailure(false);
  g_nMallocBeforeFailure = kNoMallocFailure;
  g_bSocketFails = false;
  g_bBindFails = false;
  g_bGetsocknameFails = false;
  g_bListenFails = false;
  ResetIo();
}

/**
 * @brief Allows C allocations before failing the next and later ones.
 * @param successful_allocations How many `TestMalloc()` calls may succeed.
 */
void SetMallocFailureAfter(std::size_t successful_allocations) { g_nMallocBeforeFailure = successful_allocations; }

/**
 * @brief Supplies one record to the stream double.
 * @param bytes The record's bytes.
 */
template <std::size_t Size>
void Receive(const std::array<std::uint8_t, Size> &bytes) {
  static_assert(Size <= kIoCapacity);
  std::ranges::copy(bytes, g_Receive.begin());
  g_nReceiveSize = bytes.size();
  g_nReceiveOffset = 0;
  g_nReceiveChunkMax = bytes.size();
}

/**
 * @brief Supplies one datagram to the datagram double.
 * @param bytes Its bytes.
 */
template <std::size_t Size>
void Datagram(const std::array<std::uint8_t, Size> &bytes) {
  static_assert(Size <= kIoCapacity);
  std::ranges::copy(bytes, g_Datagram.begin());
  g_nDatagramSize = bytes.size();
}

/** @brief Receives a request and writes a two-byte response. @param socket The connection. */
void OnRequest(csocket_t *socket) {
  ++g_nRequests;
  g_nLastRequestSize = socket->m_Input->size;
  const std::size_t copied = std::min(g_nLastRequestSize, g_LastRequest.size());
  if (copied != 0) {
    std::memcpy(g_LastRequest.data(), socket->m_Input->data, copied);
  }
  std::array<std::uint8_t, 2> response{'o', 'k'};
  xdr_write_data(socket->m_Output, response.data(), static_cast<std::uint32_t>(response.size()));
}

/** @brief Creates a TCP server before arming allocation failures. @return Its server object. */
tcpsocket_t *NewTcp() {
  tcpsocket_t *server = tcpsocket_init(OnRequest, nullptr);
  Check(server != nullptr, kName, "the TCP server object exists before failure injection");
  return server;
}

/** @brief Creates a UDP server before arming allocation failures. @return Its server object. */
udpsocket_t *NewUdp() {
  udpsocket_t *server = udpsocket_init(OnRequest, nullptr);
  Check(server != nullptr, kName, "the UDP server object exists before failure injection");
  return server;
}

/** @brief Creates one descriptor for `AcceptOne()`. @return The open descriptor. */
int MakeDescriptor() {
  const int descriptor = prvsly_socket(AF_INET, SOCK_STREAM, 0);
  Check(descriptor >= 0, kName, "the test's peer descriptor exists");
  return descriptor;
}

/**
 * @brief Accepts one peer and polls it once without input.
 * @param server The open TCP server.
 * @return The accepted peer's connection object, or `nullptr` after a failed setup.
 */
csocket_t *AcceptOne(tcpsocket_t *server) {
  g_nAcceptNext = MakeDescriptor();
  prvsly::PollServerSockets();
  return server->m_pSockets != nullptr ? server->m_pSockets[0] : nullptr;
}

/** @brief Checks that no listener or watched socket remains after a failed open. */
void CheckNoNetworkState() {
  Check(g_nOpen == 0, kName, "no descriptor remains open after rollback");
  prvsly::PollServerSockets();
  Check(g_nAcceptCalls == 0 && g_nReceiveCalls == 0, kName, "no listener or watch entry remains after rollback");
}

/** @brief Checks the common failed TCP state and frees the server. @param server The server. */
void RefusedTcp(tcpsocket_t *server) {
  Check(server->m_nClosed == 1 && server->m_ServerSocket == INVALID_SOCKET && server->m_pSockets == nullptr, kName,
        "a failed TCP open leaves a closed server with no connection array");
  CheckNoNetworkState();
  Check(tcpsocket_uninit(server) == nullptr, kName, "and its server object can be released normally");
}

/**
 * @brief Fails one allocation at one connection position and checks full rollback.
 * @param position The zero-based connection position.
 * @param phase `0` for its object, `1` through `4` for input structure, input buffer, output structure and output buffer.
 */
void TestTcpFailure(std::size_t position, unsigned phase) {
  ResetIo();
  tcpsocket_t *server = NewTcp();
  if (phase == 0) {
    SetAllocationFailureAfter(position);
  } else {
    SetMallocFailureAfter(position * 4 + phase - 1);
  }
  Check(tcpsocket_open(server, 0) == 0, kName, "a partial TCP allocation returns zero");
  ResetDoubles();
  RefusedTcp(server);
}

/** @brief Fails UDP connection creation and checks descriptor rollback. @param outer Whether to fail the C++ object. */
void TestUdpFailure(bool outer) {
  ResetIo();
  udpsocket_t *server = NewUdp();
  if (outer) {
    SetAllocationFailureAfter(0);
  } else {
    SetMallocFailureAfter(3);
  }
  Check(udpsocket_open(server, 0) == 0, kName, "a UDP connection allocation failure returns zero");
  ResetDoubles();
  Check(server->m_nClosed == 1 && server->m_Socket == INVALID_SOCKET && server->m_pSocket == nullptr && g_nOpen == 0, kName,
        "the UDP descriptor and connection are rolled back");
  CheckNoNetworkState();
  Check(udpsocket_uninit(server) == nullptr, kName, "and the UDP server is released normally");
}

}  // namespace

/** @brief The loopback address used by the production adapter. */
extern "C" in_addr loopback_addr = {.s_addr = htonl(0x7F000001U)};

/**
 * @brief Allocates through C with an independent failure countdown.
 * @param size The bytes to allocate.
 * @return The bytes, or `nullptr` when the countdown has expired.
 */
extern "C" void *TestMalloc(std::size_t size) {
  if (g_nMallocBeforeFailure == 0) {
    return nullptr;
  }
  if (g_nMallocBeforeFailure != kNoMallocFailure) {
    --g_nMallocBeforeFailure;
  }
  return std::malloc(size);
}

/** @brief Frees C test allocations. @param memory The allocation, possibly null. */
extern "C" void TestFree(void *memory) { std::free(memory); }

/** @brief Creates a tracked descriptor. @return It, or `-1` when refused. */
extern "C" int prvsly_socket(int domain, int type, int protocol) {
  static_cast<void>(domain);
  static_cast<void>(type);
  static_cast<void>(protocol);
  if (g_bSocketFails) {
    return -1;
  }
  for (std::size_t index = 0; index < g_Open.size(); ++index) {
    if (!g_Open[index]) {
      g_Open[index] = true;
      ++g_nOpen;
      return PRVSLY_SOCKET_FIRST + static_cast<int>(index);
    }
  }
  return -1;
}

/** @brief Applies the bind failure switch. @return `0`, or `-1` when refused. */
extern "C" int prvsly_socket_bind(int fd, const sockaddr *address, socklen_t length) {
  static_cast<void>(fd);
  static_cast<void>(address);
  static_cast<void>(length);
  return g_bBindFails ? -1 : 0;
}

/** @brief Applies the listen failure switch. @return `0`, or `-1` when refused. */
extern "C" int prvsly_socket_listen(int fd, int backlog) {
  static_cast<void>(fd);
  static_cast<void>(backlog);
  return g_bListenFails ? -1 : 0;
}

/** @brief Returns a fixed loopback port, or the configured failure. @return `0`, or `-1` when refused. */
extern "C" int prvsly_socket_getsockname(int fd, sockaddr *address, socklen_t *length) {
  static_cast<void>(fd);
  if (g_bGetsocknameFails) {
    return -1;
  }
  if (address != nullptr && length != nullptr && *length >= static_cast<socklen_t>(sizeof(sockaddr_in))) {
    const sockaddr_in local{.sin_family = AF_INET, .sin_port = htons(kChosenPort), .sin_addr = loopback_addr};
    std::memcpy(address, &local, sizeof local);
    *length = sizeof local;
  }
  return 0;
}

/** @brief Returns the one configured peer, then no more. @return Its descriptor, or `-1` with `EAGAIN`. */
extern "C" int prvsly_socket_accept(int fd, sockaddr *address, socklen_t *length) {
  static_cast<void>(fd);
  ++g_nAcceptCalls;
  const int peer = std::exchange(g_nAcceptNext, -1);
  if (peer < 0) {
    errno = EAGAIN;
    return -1;
  }
  if (address != nullptr && length != nullptr && *length >= static_cast<socklen_t>(sizeof(sockaddr_in))) {
    const sockaddr_in remote{.sin_family = AF_INET, .sin_port = htons(kRemotePort), .sin_addr = loopback_addr};
    std::memcpy(address, &remote, sizeof remote);
    *length = sizeof remote;
  }
  return peer;
}

/** @brief Copies the configured stream bytes or reports close, error or no input. @return The bytes returned. */
extern "C" ssize_t prvsly_socket_recv(int fd, void *data, size_t length, int flags) {
  static_cast<void>(fd);
  static_cast<void>(flags);
  ++g_nReceiveCalls;
  if (g_bReceiveClosed) {
    return 0;
  }
  if (g_bReceiveError) {
    errno = EIO;
    return -1;
  }
  if (g_nReceiveOffset >= g_nReceiveSize) {
    errno = EAGAIN;
    return -1;
  }
  const std::size_t count = std::min({length, g_nReceiveSize - g_nReceiveOffset, g_nReceiveChunkMax});
  std::memcpy(data, g_Receive.data() + g_nReceiveOffset, count);
  g_nReceiveOffset += count;
  return static_cast<ssize_t>(count);
}

/** @brief Copies one datagram and records its fixed sender. @return The bytes returned, or `-1` for none. */
extern "C" ssize_t prvsly_socket_recvfrom(int fd, void *data, size_t length, int flags, sockaddr *from, socklen_t *from_length) {
  static_cast<void>(fd);
  static_cast<void>(flags);
  ++g_nReceiveCalls;
  if (g_nDatagramSize == 0) {
    errno = EAGAIN;
    return -1;
  }
  const std::size_t count = std::min(length, g_nDatagramSize);
  std::memcpy(data, g_Datagram.data(), count);
  g_nDatagramSize = 0;
  if (from != nullptr && from_length != nullptr && *from_length >= static_cast<socklen_t>(sizeof(sockaddr_in))) {
    const sockaddr_in remote{.sin_family = AF_INET, .sin_port = htons(kRemotePort), .sin_addr = loopback_addr};
    std::memcpy(from, &remote, sizeof remote);
    *from_length = sizeof remote;
  }
  return static_cast<ssize_t>(count);
}

/** @brief Records a stream send. @return Its size, or one byte less for a partial-send test. */
extern "C" ssize_t prvsly_socket_send(int fd, const void *data, size_t length, int flags) {
  static_cast<void>(fd);
  static_cast<void>(flags);
  ++g_nSendCalls;
  g_nLastSendSize = length;
  const std::size_t copied = std::min(length, g_LastSent.size());
  if (copied != 0) {
    std::memcpy(g_LastSent.data(), data, copied);
  }
  return static_cast<ssize_t>(g_bPartialSend && length != 0 ? length - 1 : length);
}

/** @brief Records a datagram send and its destination. @return Its size, or one byte less for a partial-send test. */
extern "C" ssize_t prvsly_socket_sendto(int fd, const void *data, size_t length, int flags, const sockaddr *to, socklen_t to_length) {
  static_cast<void>(fd);
  static_cast<void>(flags);
  ++g_nSendToCalls;
  g_nLastSendSize = length;
  const std::size_t copied = std::min(length, g_LastSent.size());
  if (copied != 0) {
    std::memcpy(g_LastSent.data(), data, copied);
  }
  if (to != nullptr && to_length >= static_cast<socklen_t>(sizeof(sockaddr_in))) {
    sockaddr_in remote{};
    std::memcpy(&remote, to, sizeof remote);
    g_nLastToPort = ntohs(remote.sin_port);
  }
  return static_cast<ssize_t>(g_bPartialSend && length != 0 ? length - 1 : length);
}

/** @brief Accepts shutdown without changing descriptor state. @return `0`. */
extern "C" int prvsly_socket_shutdown(int fd, int how) {
  static_cast<void>(fd);
  static_cast<void>(how);
  return 0;
}

/** @brief Closes a tracked descriptor. @return Always `0`. */
extern "C" int prvsly_socket_close(int fd) {
  const int index = prvsly_socket_index(fd);
  if (index >= 0 && g_Open[static_cast<std::size_t>(index)]) {
    g_Open[static_cast<std::size_t>(index)] = false;
    --g_nOpen;
  }
  return 0;
}

/** @brief Counts log lines. @param message The line, unused. */
extern "C" void prvsly_log(const char *message) {
  static_cast<void>(message);
  ++g_nLogs;
}

namespace {

/** @brief Covers independent XDR structure and buffer failure and null-safe cleanup. */
void TestXdrAllocationFailures() {
  ResetDoubles();
  SetMallocFailureAfter(0);
  Check(xdr_init() == nullptr, kName, "an XDR structure allocation failure returns null");
  SetMallocFailureAfter(1);
  Check(xdr_init() == nullptr, kName, "an XDR buffer allocation failure returns null and frees the structure");
  SetMallocFailureAfter(kNoMallocFailure);
  xdr_t *xdr = xdr_init();
  Check(xdr != nullptr && xdr->capacity == kXdrBytes && xdr->size == 0 && xdr->head == xdr->data, kName, "a complete XDR object has its full buffer and empty contents");
  xdr_uninit(xdr);
  xdr_uninit(nullptr);
  Check(true, kName, "null XDR cleanup is accepted");
}

/** @brief Covers all allocation phases at the first, middle and last TCP connection and every position. */
void TestTcpAllocationRollback() {
  constexpr std::array<std::size_t, 3> positions{0, 7, 15};
  for (const std::size_t position : positions) {
    for (unsigned phase = 0; phase <= 4; ++phase) {
      TestTcpFailure(position, phase);
    }
  }
  for (std::size_t position = 0; position < 16; ++position) {
    TestTcpFailure(position, 0);
  }
}

/** @brief Covers UDP object and XDR allocation rollback. */
void TestUdpAllocationRollback() {
  TestUdpFailure(true);
  TestUdpFailure(false);
}

/** @brief Covers descriptor creation, bind, address-query and listen failure. */
void TestDescriptorFailures() {
  ResetDoubles();
  g_bSocketFails = true;
  tcpsocket_t *no_socket = NewTcp();
  Check(tcpsocket_open(no_socket, 0) == 0, kName, "a descriptor creation failure returns zero");
  RefusedTcp(no_socket);

  ResetDoubles();
  g_bBindFails = true;
  tcpsocket_t *no_bind = NewTcp();
  Check(tcpsocket_open(no_bind, 0) == 0, kName, "a bind failure returns zero");
  RefusedTcp(no_bind);

  ResetDoubles();
  g_bGetsocknameFails = true;
  tcpsocket_t *no_name = NewTcp();
  Check(tcpsocket_open(no_name, 0) == 0, kName, "an address-query failure returns zero");
  RefusedTcp(no_name);

  ResetDoubles();
  g_bListenFails = true;
  tcpsocket_t *no_listen = NewTcp();
  Check(tcpsocket_open(no_listen, 0) == 0, kName, "a listen failure returns zero");
  RefusedTcp(no_listen);
}

/** @brief Delivers a UDP request and sends its response to the recorded sender. */
void TestUdpRequestAndResponse() {
  ResetDoubles();
  udpsocket_t *server = NewUdp();
  Check(udpsocket_open(server, 0) == kChosenPort && server->m_nClosed == 0 && g_nOpen == 1, kName, "a UDP server opens with one descriptor");
  Datagram(std::array<std::uint8_t, 3>{'a', 'b', 'c'});
  prvsly::PollServerSockets();
  Check(g_nRequests == 1 && g_nLastRequestSize == 3 && std::array<std::uint8_t, 3>{g_LastRequest[0], g_LastRequest[1], g_LastRequest[2]} == std::array<std::uint8_t, 3>{'a', 'b', 'c'}, kName,
        "a datagram reaches the listener whole");
  csocket_send(server->m_pSocket);
  Check(g_nSendToCalls == 1 && g_nLastSendSize == 4 && g_nLastToPort == kRemotePort && g_LastSent[0] == 'o' && g_LastSent[1] == 'k', kName,
        "and its response goes to the request's sender");
  g_bPartialSend = true;
  csocket_send(server->m_pSocket);
  Check(g_nLogs == 1, kName, "a partial datagram response is logged");
  Check(udpsocket_uninit(server) == nullptr && g_nOpen == 0, kName, "closing the UDP server releases its descriptor");
}

/** @brief Accepts TCP, delivers a record and sends a marked response. */
void TestTcpRequestAndResponse() {
  ResetDoubles();
  tcpsocket_t *server = NewTcp();
  Check(tcpsocket_open(server, 0) == kChosenPort && server->m_nClosed == 0 && g_nOpen == 1, kName, "a TCP listener opens with one descriptor");
  csocket_t *connection = AcceptOne(server);
  Check(connection != nullptr && connection->m_nActive == 1 && g_nOpen == 2, kName, "an accepted peer becomes active and watched");
  Receive(std::array<std::uint8_t, 8>{0x80, 0, 0, 4, 't', 'e', 's', 't'});
  prvsly::PollServerSockets();
  Check(g_nRequests == 1 && g_nLastRequestSize == 4 && std::array<std::uint8_t, 4>{g_LastRequest[0], g_LastRequest[1], g_LastRequest[2], g_LastRequest[3]} == std::array<std::uint8_t, 4>{'t', 'e', 's', 't'}, kName,
        "a whole TCP record reaches the listener without its mark");
  csocket_send(connection);
  std::uint32_t mark = 0;
  std::memcpy(&mark, g_LastSent.data(), sizeof mark);
  Check(g_nSendCalls == 1 && g_nLastSendSize == 8 && ntohl(mark) == (prvsly::kRecordLastFragment | 4U) && g_LastSent[4] == 'o' && g_LastSent[5] == 'k', kName,
        "the TCP response carries a last-fragment mark and its payload");
  g_bPartialSend = true;
  csocket_send(connection);
  Check(g_nLogs == 1, kName, "a partial TCP response is logged");
  g_bReceiveClosed = true;
  prvsly::PollServerSockets();
  const unsigned sends = g_nSendCalls;
  csocket_send(connection);
  Check(g_nSendCalls == sends, kName, "a connection without a descriptor sends nothing");
  Check(tcpsocket_uninit(server) == nullptr && g_nOpen == 0, kName, "closing TCP releases listener and connection descriptors");
}

/** @brief Joins fragmented records and reports trailing bytes. */
void TestTcpFragmentAndTrailingBytes() {
  ResetDoubles();
  tcpsocket_t *server = NewTcp();
  Check(tcpsocket_open(server, 0) != 0, kName, "the fragmented-record listener opens");
  csocket_t *connection = AcceptOne(server);
  Receive(std::array<std::uint8_t, 12>{0, 0, 0, 2, 't', 'e', 0x80, 0, 0, 2, 's', 't'});
  g_nReceiveChunkMax = 3;
  prvsly::PollServerSockets();
  Check(g_nRequests == 1 && g_nLastRequestSize == 4 && std::array<std::uint8_t, 4>{g_LastRequest[0], g_LastRequest[1], g_LastRequest[2], g_LastRequest[3]} == std::array<std::uint8_t, 4>{'t', 'e', 's', 't'}, kName,
        "fragments are joined before delivery");
  Receive(std::array<std::uint8_t, 9>{0x80, 0, 0, 4, 't', 'e', 's', 't', 0xFF});
  prvsly::PollServerSockets();
  Check(g_nRequests == 2 && g_nLogs == 1, kName, "bytes after a whole record are dropped and logged");
  Check(connection->m_nActive == 1, kName, "the connection stays open after both valid records");
  Check(tcpsocket_uninit(server) == nullptr && g_nOpen == 0, kName, "and normal cleanup releases both descriptors");
}

/** @brief Ends TCP connections on peer close and receive error. */
void TestTcpDisconnects() {
  ResetDoubles();
  tcpsocket_t *server = NewTcp();
  Check(tcpsocket_open(server, 0) != 0, kName, "the disconnect-test listener opens");
  csocket_t *connection = AcceptOne(server);
  g_bReceiveClosed = true;
  prvsly::PollServerSockets();
  Check(connection->m_nActive == 0 && connection->m_Socket == INVALID_SOCKET && g_nOpen == 1, kName, "a peer close ends and unwatches the connection");
  g_bReceiveClosed = false;
  connection = AcceptOne(server);
  Check(connection->m_nActive == 1 && g_nOpen == 2, kName, "the idle connection can accept another peer");
  g_bReceiveError = true;
  prvsly::PollServerSockets();
  Check(connection->m_nActive == 0 && connection->m_Socket == INVALID_SOCKET && g_nOpen == 1, kName, "a receive error also closes the connection");
  Check(tcpsocket_uninit(server) == nullptr && g_nOpen == 0, kName, "and listener cleanup leaves no descriptor");
}

/** @brief Refuses a seventeenth simultaneous TCP connection without disturbing the first sixteen. */
void TestBacklogIsBounded() {
  ResetDoubles();
  tcpsocket_t *server = NewTcp();
  Check(tcpsocket_open(server, 0) != 0, kName, "the backlog listener opens");
  for (unsigned connection = 0; connection < 16; ++connection) {
    AcceptOne(server);
    Check(server->m_pSockets[connection]->m_nActive == 1, kName, "each free connection position accepts a peer");
  }
  const int rejected = MakeDescriptor();
  g_nAcceptNext = rejected;
  prvsly::PollServerSockets();
  Check(g_nLogs == 1 && g_nOpen == 17, kName, "the seventeenth peer is closed while listener and sixteen connections remain");
  Check(tcpsocket_uninit(server) == nullptr && g_nOpen == 0, kName, "and closing the listener releases every accepted descriptor");
}

}  // namespace

int main() {
  TestXdrAllocationFailures();
  TestTcpAllocationRollback();
  TestUdpAllocationRollback();
  TestDescriptorFailures();
  TestUdpRequestAndResponse();
  TestTcpRequestAndResponse();
  TestTcpFragmentAndTrailingBytes();
  TestTcpDisconnects();
  TestBacklogIsBounded();
  return prvsly::test::Finish();
}
