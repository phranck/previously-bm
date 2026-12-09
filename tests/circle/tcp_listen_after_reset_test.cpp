//
// tcp_listen_after_reset_test.cpp
//
// Tests that a listening socket of Circle (lib/net/socket.cpp and
// lib/net/transportlayer.cpp in the pinned integration) keeps listening after
// its clients reset or close connections that it held or had not yet
// accepted. A server that is held for minutes, such as the admin while one
// request reads a whole disk, meets exactly these clients: they connect, send
// their request, give up and reset or close, and the server comes back to them
// only afterwards.
//
// Circle's transport layer deleted a connection once it was closed, and gave
// its handle to the next connection it opened, while the socket that owned the
// connection still held the handle. The listening socket kept the handle of a
// waiting connection that a client had reset, which no longer listened, and
// the socket of an accepted connection that a client had reset closed the
// listening connection that took its handle when the server let it go. Either
// way the socket had one listening connection fewer, until no SYN found one
// and every client got a RST. A connection that a client closed before the
// server accepted it was never closed by the Pi and stayed for good.
//
// The real socket.cpp runs on Circle's real transport layer and TCP
// connections, against the fake network layer of tests/circle/tcp_network.hpp.
// The test calls only what Circle's develop branch has, so it also builds from
// the Circle commit before the change (tests/circle/red_run.py).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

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
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::AnyHas;
using prvsly::test::tcp_wire::kFlagAck;
using prvsly::test::tcp_wire::kFlagFin;
using prvsly::test::tcp_wire::kFlagReset;
using prvsly::test::tcp_wire::kFlagSyn;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP listen after reset";
constexpr u16 kPort = 8810;  ///< The port the socket under test listens on, the admin's.
/// The entries of the socket's listening table in the test of a held server: `2`, so two clients that give up fill it.
constexpr unsigned kHeldBackLog = 2;
constexpr u16 kFirstClientPort = 40000;  ///< The port of the first client of a test.
/// The polls of the listening socket the server makes once it is back, as the admin's steps do: `8`, more than the
/// entries of any table here.
constexpr unsigned kServerPolls = 8;
/// What a client sends after its handshake: the start of a request, `GET`, so the connection holds received data.
const std::vector<u8> kRequest = {'G', 'E', 'T'};

/// @brief How a client that gave up ends its connection.
enum class Ending {
  kReset,  ///< With a RST, as a client does that closes with data unread, or one whose connection is gone.
  kClose,  ///< With a FIN, as a client does that closes after its request.
};

/// @brief A client connects, sends the start of its request, and ends its connection.
/// @param network The network.
/// @param client_port The client's port.
/// @param ending How it ends the connection.
void ClientGivesUp(Network &network, u16 client_port, Ending ending) {
  const u32 acknowledgment = ClientConnects(network, client_port);
  const u32 next = kClientSequence + 1;
  network.ClientSends(client_port, kFlagAck, next, acknowledgment, kRequest);
  const u32 after_request = next + static_cast<u32>(kRequest.size());
  if (ending == Ending::kReset) {
    network.ClientSends(client_port, kFlagReset | kFlagAck, after_request, acknowledgment);
  } else {
    network.ClientSends(client_port, kFlagFin | kFlagAck, after_request, acknowledgment);
  }
}

/// @brief The server polls its listening socket as the admin does: it accepts only when the socket says a client is
/// ready, and lets go of every client it got, since each of them gave up.
/// @param network The network, which gets a pass after each poll.
/// @param socket The listening socket.
/// @param clients Where the accepted clients go.
void ServerPolls(Network &network, CSocket &socket, std::vector<std::unique_ptr<CSocket>> *clients) {
  for (unsigned poll = 0; poll < kServerPolls; ++poll) {
    if (socket.GetStatus().bRxReady) {
      std::unique_ptr<CSocket> client = AcceptClient(socket);
      if (client != nullptr) {
        clients->push_back(std::move(client));
      }
    }
    network.Pass();
  }
  clients->clear();
  network.Process();
}

/// @brief A new client connects and is accepted.
/// @param network The network.
/// @param socket The listening socket.
/// @param client_port The new client's port.
/// @param answered What the check of the SYN/ACK says.
/// @param accepted What the check of the accept says.
void NewClientIsAccepted(Network &network, CSocket &socket, u16 client_port, const char *answered,
                         const char *accepted) {
  const std::vector<Segment> answer = network.ClientSends(client_port, kFlagSyn, kClientSequence, 0);
  Check(answer.size() == 1 && answer.at(0).flags == (kFlagSyn | kFlagAck), kName, answered);
  if (answer.size() != 1) {
    return;
  }
  network.ClientSends(client_port, kFlagAck, kClientSequence + 1, answer.at(0).sequence + 1);
  u16 accepted_port = 0;
  std::unique_ptr<CSocket> client;
  if (socket.GetStatus().bRxReady) {
    client = AcceptClient(socket, &accepted_port);
  }
  Check(client != nullptr && accepted_port == client_port, kName, accepted);
  network.ClientSends(client_port, kFlagReset, kClientSequence + 1, 0);
}

/// @brief A socket the server lets go of after its client reset does not close a connection that listens.
///
/// With one entry: the first client is accepted and resets. The second client takes the listening connection, and the
/// accept opens a new one. The server then lets go of the first client's socket.
void TestLettingGoOfAResetClientKeepsTheListener() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, 1, kName);
    const u16 first_port = kFirstClientPort;
    const u16 second_port = kFirstClientPort + 1;
    ClientConnects(network, first_port);
    std::unique_ptr<CSocket> first = AcceptClient(*socket);
    Check(first != nullptr, kName, "the first client is accepted");
    network.ClientSends(first_port, kFlagReset, kClientSequence + 1, 0);
    ClientConnects(network, second_port);
    std::unique_ptr<CSocket> second = AcceptClient(*socket);
    Check(second != nullptr, kName, "the second client is accepted");
    first.reset();
    second.reset();
    network.Process();
    NewClientIsAccepted(network, *socket, kFirstClientPort + 2,
                        "after the server let go of a reset client, a new client's SYN is answered with a SYN/ACK",
                        "and the new client is accepted");
  }
  network.Process();
}

/// @brief A client that reset a connection the server still holds is accepted again when it comes back from the same
/// port, as a client that polls a held server may.
///
/// With one entry: the client is accepted and resets, and the server holds its socket. The client's new SYN from the
/// same port goes past the connection it reset, which is closed, to the one that listens.
void TestAClientBackOnItsPortIsAccepted() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, 1, kName);
    ClientConnects(network, kFirstClientPort);
    std::unique_ptr<CSocket> held = AcceptClient(*socket);
    Check(held != nullptr, kName, "the client is accepted");
    network.ClientSends(kFirstClientPort, kFlagReset, kClientSequence + 1, 0);
    network.Process();
    NewClientIsAccepted(network, *socket, kFirstClientPort,
                        "while the server holds the socket of a reset client, its SYN from the same port is answered with a SYN/ACK",
                        "and the client is accepted again");
  }
  network.Process();
}

/// @brief A socket keeps listening after the clients that filled its table while the server was held gave up.
/// @param ending How the clients end their connections.
/// @param answered What the check of the SYN/ACK says.
/// @param accepted What the check of the accept says.
void TestTheListenerOutlastsAHold(Ending ending, const char *answered, const char *accepted) {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kHeldBackLog, kName);
    for (unsigned client = 0; client < kHeldBackLog; ++client) {
      ClientGivesUp(network, static_cast<u16>(kFirstClientPort + client), ending);
    }
    std::vector<std::unique_ptr<CSocket>> clients;
    ServerPolls(network, *socket, &clients);
    NewClientIsAccepted(network, *socket, static_cast<u16>(kFirstClientPort + kHeldBackLog), answered, accepted);
  }
  network.Process();
}

/// @brief A connection that its client closed before the server accepted it is closed by the Pi too, once the server
/// is back.
void TestAConnectionClosedBeforeItsAcceptIsClosed() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, 1, kName);
    ClientGivesUp(network, kFirstClientPort, Ending::kClose);
    bool fin = false;
    for (unsigned poll = 0; poll < kServerPolls && !fin; ++poll) {
      if (socket->GetStatus().bRxReady) {
        std::unique_ptr<CSocket> client = AcceptClient(*socket);
      }
      fin = AnyHas(network.Pass(), kFlagFin);
    }
    Check(fin, kName, "the Pi sends its FIN to a client that closed before the server accepted it");
  }
  network.Process();
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestLettingGoOfAResetClientKeepsTheListener();
  TestTheListenerOutlastsAHold(Ending::kReset,
                               "after the clients of a hold reset, a new client's SYN is answered with a SYN/ACK",
                               "and the new client is accepted");
  TestTheListenerOutlastsAHold(Ending::kClose,
                               "after the clients of a hold closed, a new client's SYN is answered with a SYN/ACK",
                               "and the new client is accepted");
  TestAConnectionClosedBeforeItsAcceptIsClosed();
  TestAClientBackOnItsPortIsAccepted();
  return prvsly::test::Finish();
}
