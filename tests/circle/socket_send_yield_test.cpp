//
// socket_send_yield_test.cpp
//
// Tests of when Circle's CSocket::Send() and SendTo() (lib/net/socket.cpp in
// the pinned integration) give the other tasks a turn. A send that may wait
// yields after each segment it queues, so the protocol handlers keep working
// while a long message is queued. A send with MSG_DONTWAIT must not wait: it
// queues the whole message and yields once afterwards, so its caller, such as
// a server that serves several clients from one task, is held for one round
// of the other tasks, and not for one round for each segment.
//
// The real socket.cpp runs on Circle's real transport layer and TCP
// connections, against the fake network layer of tests/circle/tcp_network.hpp,
// and CScheduler::Yield() counts its calls (tests/circle/stubs/socket_host.hpp).
// The test calls only what Circle's develop branch has, so it also builds from
// the Circle commit before the change (tests/circle/red_run.py).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/in.h>
#include <circle/net/ipaddress.h>
#include <circle/net/socket.h>
#include <circle/types.h>

#include <memory>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/stubs/socket_host.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::socket_host::AcceptClient;
using prvsly::test::socket_host::ClientConnects;
using prvsly::test::socket_host::kClientSequence;
using prvsly::test::socket_host::ListeningSocket;
using prvsly::test::socket_host::Yields;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kPeerMss;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "socket send yield";
constexpr u16 kPort = 8820;         ///< The port the socket under test listens on.
constexpr unsigned kBackLog = 1;    ///< Entries of the socket's listening table.
constexpr u16 kClientPort = 40000;  ///< The port of the client the socket accepts.
/// The segments the message fills: `8`, each of the client's MSS, so a send that yields after each one yields more
/// than once.
constexpr unsigned kMessageSegments = 8;
/// The bytes of the message: `kMessageSegments` times the client's MSS, `tcp_wire::kPeerMss`. It stays below Circle's
/// threshold of bytes a connection queues before a send that may wait waits, so no wait yields.
constexpr unsigned kMessageBytes = kMessageSegments * kPeerMss;

/// @brief How a send hands the message to the socket.
enum class Call {
  kSend,    ///< With `CSocket::Send()`.
  kSendTo,  ///< With `CSocket::SendTo()`, to the client's address and port, which a TCP socket ignores.
};

/// @brief Sends a message on a connected socket and counts the yields of the call.
/// @param socket The socket.
/// @param call `Send()` or `SendTo()`.
/// @param flags The flags of the call: `MSG_DONTWAIT`, or `0` for a send that may wait.
/// @param yields Where the count of `CScheduler::Yield()` calls during the send goes.
/// @return What the call returned: the bytes queued, or a negative error.
int SendMessage(CSocket &socket, Call call, int flags, unsigned *yields) {
  const std::vector<u8> message(kMessageBytes);
  const unsigned before = Yields();
  int sent = 0;
  if (call == Call::kSend) {
    sent = socket.Send(message.data(), kMessageBytes, flags);
  } else {
    const CIPAddress any;
    sent = socket.SendTo(message.data(), kMessageBytes, flags, any, kClientPort);
  }
  *yields = Yields() - before;
  return sent;
}

/// @brief The bytes of data among segments.
/// @param segments The segments.
/// @return The sum of their data lengths.
u32 DataBytes(const std::vector<Segment> &segments) {
  u32 bytes = 0;
  for (const Segment &segment : segments) {
    bytes += segment.data_length;
  }
  return bytes;
}

/// @brief A send with `MSG_DONTWAIT` queues the whole message and yields once afterwards, and the network task sends
/// it.
/// @param call `Send()` or `SendTo()`.
/// @param queued What the check of the queued message says.
/// @param yielded_once What the check of the yields says.
void TestASendThatMustNotWaitYieldsOnce(Call call, const char *queued, const char *yielded_once) {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    const u32 acknowledgment = ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    Check(client != nullptr, kName, "the client that connected is accepted");
    if (client != nullptr) {
      unsigned yields = 0;
      Check(SendMessage(*client, call, MSG_DONTWAIT, &yields) == static_cast<int>(kMessageBytes), kName, queued);
      Check(yields == 1, kName, yielded_once);
      const std::vector<Segment> sent = network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, acknowledgment);
      Check(DataBytes(sent) > 0, kName, "and the network task's next pass sends it");
    }
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

/// @brief A send that may wait gives the other tasks a turn while it queues the message, so the protocol handlers
/// keep working.
void TestASendThatMayWaitYields() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    Check(client != nullptr, kName, "the client that connected is accepted");
    if (client != nullptr) {
      unsigned yields = 0;
      Check(SendMessage(*client, Call::kSend, 0, &yields) == static_cast<int>(kMessageBytes), kName,
            "a send that may wait queues the whole message");
      Check(yields > 1, kName, "and gives the other tasks a turn between its segments");
    }
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestASendThatMustNotWaitYieldsOnce(Call::kSend, "Send() with MSG_DONTWAIT queues the whole message",
                                     "and yields once, not after each segment");
  TestASendThatMustNotWaitYieldsOnce(Call::kSendTo, "SendTo() with MSG_DONTWAIT queues the whole message",
                                     "and yields once, not after each segment");
  TestASendThatMayWaitYields();
  return prvsly::test::Finish();
}
