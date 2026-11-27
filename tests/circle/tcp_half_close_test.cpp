//
// tcp_half_close_test.cpp
//
// Tests of a TCP connection that ends its sending and goes on receiving (lib/net/tcpconnection.cpp and
// lib/net/socket.cpp in the pinned integration). Closing a TCP connection ends only the closing side's sending: the
// other side may go on sending until it closes too (RFC 793 section 3.5). CSocket::ShutdownSend() closes the connection
// in that way and keeps the socket for receiving until the other side's FIN. Deleting the socket closes the connection
// as Circle always has, also after ShutdownSend(), and a connection that ended stops its timers.
//
// The real socket, transport layer and TCP connections run against the fake network layer of
// tests/circle/tcp_network.hpp, so every check reads what the client on the other side of the wire would see.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>
#include <circle/net/in.h>
#include <circle/net/netbuffer.h>
#include <circle/net/socket.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/timer.h>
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
using prvsly::test::tcp_wire::kPeerMss;
using prvsly::test::tcp_wire::Segment;

constexpr const char *kName = "TCP half close";
constexpr u16 kPort = 8830;          ///< The port the Pi's side listens on.
constexpr u16 kClientPort = 40000;   ///< The port of the client.
constexpr int kHandle = 0;           ///< The handle of the only connection of the transport layer test.
constexpr unsigned kBackLog = 1;     ///< Entries of the listening socket's table.
constexpr unsigned kDataBytes = 100; ///< The bytes the client sends after the Pi's side has closed.

/// @brief The FIN among the segments the Pi sent.
/// @param segments The segments.
/// @return Its sequence number, or `0` when none of them is a FIN; the check of `AnyHas()` reports that case.
u32 FinSequence(const std::vector<Segment> &segments) {
  for (const Segment &segment : segments) {
    if ((segment.flags & kFlagFin) != 0) {
      return segment.sequence;
    }
  }
  return 0;
}

/// @brief A connection whose sending ended through the transport layer keeps receiving until the client's FIN.
void TestAHalfClosedConnectionReceivesUntilTheClientCloses() {
  Network network(kPort);
  Check(network.Listen() == kHandle, kName, "the connection waits with the handle 0");
  const std::vector<Segment> synack = network.ClientSends(kClientPort, kFlagSyn, kClientSequence, 0);
  const u32 acknowledgment = synack.empty() ? 0 : synack.at(0).sequence + 1;
  network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, acknowledgment);
  Check(network.Transport().ShutdownSend(kHandle) == 0, kName, "the transport layer ends the sending");
  const std::vector<Segment> fin = network.Pass();
  Check(AnyHas(fin, kFlagFin), kName, "ending the sending sends a FIN");
  CNetBuffer *buffer = nullptr;
  Check(network.Transport().Receive(&buffer, MSG_DONTWAIT, kHandle) == 0, kName,
        "a reader waits while the client has sent nothing");
  const std::vector<u8> data(kDataBytes);
  network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, FinSequence(fin) + 1, data);
  const int received = network.Transport().Receive(&buffer, MSG_DONTWAIT, kHandle);
  Check(received == static_cast<int>(kDataBytes), kName, "and reads what the client sends afterwards");
  delete buffer;
  buffer = nullptr;
  network.ClientSends(kClientPort, kFlagFin | kFlagAck, kClientSequence + 1 + kDataBytes, FinSequence(fin) + 1);
  Check(network.Transport().Receive(&buffer, MSG_DONTWAIT, kHandle) < 0, kName,
        "and reads the end once the client has closed too");
  network.Transport().Disconnect(kHandle);
}

/// @brief A socket deleted right after `ShutdownSend()`, before its FIN has gone out, closes its connection as one that
/// never called it.
void TestASocketGoesRightAfterShutdownSend() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    if (client != nullptr) {
      client->ShutdownSend();
      client.reset();
      const std::vector<Segment> fin = network.Pass();
      Check(AnyHas(fin, kFlagFin), kName, "the FIN goes out after the socket is gone");
      network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, FinSequence(fin) + 1);
      network.Pass();
    }
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
  }
  network.Process();
}

/// @brief `CSocket::ShutdownSend()` sends a FIN, refuses to send more, and the socket goes on receiving.
void TestShutdownSendEndsOnlyTheSending() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    Check(client != nullptr, kName, "the client that connected is accepted");
    if (client != nullptr) {
      Check(client->ShutdownSend() == 0, kName, "ShutdownSend() succeeds");
      const std::vector<u8> data(kDataBytes);
      Check(client->Send(data.data(), kDataBytes, MSG_DONTWAIT) < 0, kName,
            "a send afterwards fails, before the FIN has gone out");
      const std::vector<Segment> fin = network.Pass();
      Check(AnyHas(fin, kFlagFin), kName, "the FIN goes out");
      Check(client->ShutdownSend() == 0, kName, "a second call succeeds");
      Check(network.Pass().empty(), kName, "and sends nothing");
      std::vector<u8> received(kPeerMss);
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) == 0, kName,
            "a receive waits while the client has sent nothing");
      network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, FinSequence(fin) + 1, data);
      Check(client->GetStatus().bRxReady != FALSE, kName, "the status reports the data that came");
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) == static_cast<int>(kDataBytes), kName,
            "and the receive returns it");
    }
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1 + kDataBytes, 0);
  }
  network.Process();
}

/// @brief A connection whose sending ended stays for its socket past the FIN-WAIT-2 time, and the time runs once the
/// socket is gone.
void TestTheFinWait2TimeWaitsForTheSocket() {
  // The TIME-WAIT of an earlier test's connection may still be live.
  const unsigned earlier_timers = CTimer::Get()->LiveTimers();
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    if (client != nullptr) {
      client->ShutdownSend();
      const u32 fin = FinSequence(network.Pass());
      network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, fin + 1);
      Check(CTimer::Get()->LiveTimers() == earlier_timers, kName, "FIN-WAIT-2 starts no time while the socket reads");
      CTimer::Get()->ExpireAll();
      network.Pass();
      const std::vector<u8> data(kDataBytes);
      const std::vector<Segment> answer = network.ClientSends(kClientPort, kFlagAck, kClientSequence + 1, fin + 1, data);
      Check(!AnyHas(answer, kFlagReset), kName, "data that comes later is taken");
      std::vector<u8> received(kPeerMss);
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) == static_cast<int>(kDataBytes), kName,
            "and the socket reads it");
      client.reset();
      Check(CTimer::Get()->LiveTimers() == 1, kName, "once the socket is gone, the FIN-WAIT-2 time runs");
      CTimer::Get()->ExpireAll();
      network.Pass();
    }
  }
  network.Process();
}

/// @brief The data a client sent before its FIN stays readable after the last ACK, when the socket ended its sending
/// after the client.
void TestTheLastAckKeepsTheDataForTheSocket() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    const u32 server_sequence = ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    if (client != nullptr) {
      const std::vector<u8> data(kDataBytes);
      network.ClientSends(kClientPort, kFlagFin | kFlagAck, kClientSequence + 1, server_sequence, data);
      client->ShutdownSend();
      const u32 fin = FinSequence(network.Pass());
      network.ClientSends(kClientPort, kFlagAck, kClientSequence + 2 + kDataBytes, fin + 1);
      network.Pass();
      std::vector<u8> received(kPeerMss);
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) == static_cast<int>(kDataBytes), kName,
            "the data before the client's FIN is read after the last ACK");
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) < 0, kName, "and then the end");
    }
  }
  network.Process();
}

/// @brief A reset while the socket's FIN waits for its ACK ends the connection, and its retransmission timer with it,
/// although the socket keeps the connection.
void TestAResetStopsTheTimersOfTheKeptConnection() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    if (client != nullptr) {
      client->ShutdownSend();
      Check(AnyHas(network.Pass(), kFlagFin), kName, "the FIN goes out and waits for its ACK");
      network.ClientSends(kClientPort, kFlagReset, kClientSequence + 1, 0);
      network.Pass();
      const unsigned written = CLogger::Get()->Written();
      CTimer::Get()->ExpireAll();
      network.Pass();
      Check(CLogger::Get()->Written() == written, kName, "no timer of the reset connection fires");
      std::vector<u8> received(kPeerMss);
      Check(client->Receive(received.data(), kPeerMss, MSG_DONTWAIT) < 0, kName, "and the socket reads the end");
    }
  }
  network.Process();
}

/// @brief A reader that waits is woken by the client's FIN before the client has acknowledged the socket's FIN.
void TestAWaitingReaderSeesASimultaneousClose() {
  Network network(kPort);
  {
    auto socket = ListeningSocket(network, kPort, kBackLog, kName);
    const u32 server_sequence = ClientConnects(network, kClientPort);
    auto client = AcceptClient(*socket);
    if (client != nullptr) {
      client->ShutdownSend();
      network.Pass();
      bool sent = false;
      CSynchronizationEvent::SetWaitHook([&] {
        if (!sent) {
          sent = true;
          network.ClientSends(kClientPort, kFlagFin | kFlagAck, kClientSequence + 1, server_sequence);
        }
      });
      std::vector<u8> received(kPeerMss);
      Check(client->Receive(received.data(), kPeerMss, 0) < 0, kName,
            "a waiting reader reads the end of a close from both sides at once");
      CSynchronizationEvent::SetWaitHook({});
    }
    network.ClientSends(kClientPort, kFlagReset, kClientSequence + 2, 0);
  }
  network.Process();
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAHalfClosedConnectionReceivesUntilTheClientCloses();
  TestShutdownSendEndsOnlyTheSending();
  TestASocketGoesRightAfterShutdownSend();
  TestTheFinWait2TimeWaitsForTheSocket();
  TestTheLastAckKeepsTheDataForTheSocket();
  TestAResetStopsTheTimersOfTheKeptConnection();
  // Last, as a wait that never ends makes the stub end the program.
  TestAWaitingReaderSeesASimultaneousClose();
  return prvsly::test::Finish();
}
