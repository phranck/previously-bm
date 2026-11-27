/**
 * @file server.cpp
 * @brief The admin's server loop step: see `server.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/server.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace prvsly::admin {

static_assert(kConnectionSlots - 1 <= std::numeric_limits<std::uint8_t>::max(), "a slot is its connection's lane in a recording, which is a byte");

void Server::Accept(double now) {
  while (std::optional<Arrival> arrival = m_pListener->Accept()) {
    if (arrival->peer == nullptr) {
      continue;
    }
    const Admission admission = m_Table.Admit(arrival->source);
    if (admission.kind == AdmissionKind::kRefused) {
      continue;
    }
    m_Clients.at(admission.slot) = Client{};
    // The heap gives null when it is out of memory, and then the client is turned away: its socket closes when the loop turn ends.
    std::unique_ptr<Connection> connection(new (std::nothrow) Connection(*m_pFrame, *m_pLog, arrival->source, now, static_cast<std::uint8_t>(admission.slot), m_Deadlines));  // NOLINT(cppcoreguidelines-owning-memory): the unique_ptr takes it at once
    if (connection == nullptr) {
      m_Table.Release(admission.slot);
      continue;
    }
    Client &client = m_Clients.at(admission.slot);
    client.peer = std::move(arrival->peer);
    client.connection = std::move(connection);
  }
}

void Server::Serve(double now) {
  m_bSending = false;
  m_bReceiving = false;
  m_pFrame->Tick(now);
  for (std::size_t slot = 0; slot < m_Clients.size(); ++slot) {
    if (m_Clients.at(slot).connection != nullptr) {
      ServeSlot(slot, now);
    }
  }
}

void Server::CloseAll() {
  for (std::size_t slot = 0; slot < m_Clients.size(); ++slot) {
    Close(slot);
  }
}

Waiting Server::WaitingFor(std::size_t slot) const {
  const Client &client = m_Clients.at(slot);
  if (client.connection == nullptr) {
    return {};
  }
  return {.handle = client.peer->Handle(), .for_receive = client.lingering || !client.connection->Space().empty(), .for_send = !client.connection->Pending().empty()};
}

void Server::Linger(std::size_t slot, double now) {
  std::array<char, kLingerReadBytes> dropped{};
  const Transfer received = m_Clients.at(slot).peer->Receive(dropped);
  if (received.broken) {
    Abandon(slot, kPowerAfterCloseLine);
  } else if (now >= m_Clients.at(slot).linger_until) {
    Abandon(slot, kPowerAfterWaitLine);
  }
}

void Server::ServeSlot(std::size_t slot, double now) {
  Client &client = m_Clients.at(slot);
  if (client.lingering) {
    Linger(slot, now);
    return;
  }
  Connection &connection = *client.connection;
  m_bReceiving = ReceiveArrived(client, now) || m_bReceiving;
  if (!client.peer_gone) {
    connection.Pump(now);
  }
  const SendResult sent = SendPending(client, now);
  if (sent == SendResult::kBroken) {
    connection.ReportCut(kCutBySend);
    Abandon(slot, kPowerWithoutAnswerLine);
    return;
  }
  m_bSending = m_bSending || sent == SendResult::kNextPiece;
  // A connection is busy in the table from Accept() until this first call, so it cannot give way before its request was read.
  m_Table.SetIdle(slot, connection.State() == ConnectionState::kIdle, now);
  if (connection.Done() && connection.PowerRequested()) {
    client.peer->Finish();
    client.lingering = true;
    client.linger_until = now + kPowerPeerSeconds;
  } else if (connection.Done()) {
    Finish(slot);
  } else if (connection.Expired(now)) {
    connection.ReportCut(kCutByDeadline);
    Abandon(slot, kPowerWithoutAnswerLine);
  } else if (client.peer_gone && connection.Pending().empty()) {
    Abandon(slot, kPowerWithoutAnswerLine);
  }
}

bool Server::ReceiveArrived(Client &client, double now) {
  bool arrived = false;
  std::size_t taken = 0;
  while (taken < kReceiveBytesMax) {
    const std::span<char> space = client.connection->Space();
    const std::span<char> room = space.first(std::min(space.size(), kReceiveBytesMax - taken));
    if (room.empty()) {
      break;
    }
    const Transfer received = client.peer->Receive(room);
    if (received.broken) {
      client.peer_gone = true;
      break;
    }
    if (received.bytes == 0) {
      break;
    }
    const std::size_t count = std::min(received.bytes, room.size());
    taken += count;
    arrived = true;
    client.connection->Received(count, now);
  }
  return arrived;
}

void Server::Abandon(std::size_t slot, std::string_view cause) {
  const std::optional<PowerAction> power = m_Clients.at(slot).connection->PowerRequested();
  Close(slot);
  if (power) {
    m_pLog->Write(cause);
    m_pFrame->Power(*power);
  }
}

Server::SendResult Server::SendPending(Client &client, double now) {
  // One wire a step, because the connection reads the next piece of a body
  // into the wire as soon as one is out, and Circle's socket on the Pi takes
  // every piece while its queue drains as fast as the LAN acknowledges. A loop
  // to the end of the body sends a screenshot of 2.8 MB in one step of 7.7 s,
  // and every other client waits that long for its answer and gives up. The
  // wire goes to the socket in calls the client's `SendPace` sizes, so the
  // write deadline restarts as often as the client takes enough for one.
  if (client.connection->Pending().empty()) {
    client.pace.Rest();
    return SendResult::kHeld;
  }
  client.pace.Step(now);
  std::size_t left = client.connection->Pending().size();
  while (left > 0) {
    const Transfer sent = client.peer->Send(client.connection->Pending().first(client.pace.Piece(left)));
    if (sent.broken) {
      return SendResult::kBroken;
    }
    if (sent.bytes == 0) {
      return SendResult::kHeld;
    }
    const std::size_t taken = std::min(sent.bytes, left);
    left -= taken;
    client.pace.Taken(taken);
    client.connection->Sent(taken, now);
  }
  return client.connection->Pending().empty() ? SendResult::kHeld : SendResult::kNextPiece;
}

void Server::Finish(std::size_t slot) {
  m_Clients.at(slot).peer->Finish();
  Close(slot);
}

void Server::Close(std::size_t slot) {
  m_Clients.at(slot) = Client{};
  m_Table.Release(slot);
}

}  // namespace prvsly::admin
