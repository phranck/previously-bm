/**
 * @file socket_host.cpp
 * @brief Circle's `CSocket` on the host: see `socket_host.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "tests/circle/stubs/socket_host.hpp"

#include <circle/net/ipaddress.h>
#include <circle/net/netconfig.h>
#include <circle/net/netsocket.h>
#include <circle/net/netsubsystem.h>
#include <circle/net/transportlayer.h>
#include <circle/sched/scheduler.h>

#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::tcp_network::Network;

/**
 * @brief Raw storage for an object of a Circle class whose constructor needs the whole network stack; only the member
 *        functions this file defines are called.
 * @tparam Type The class.
 */
template <typename Type>
struct Storage {
  alignas(Type) unsigned char bytes[sizeof(Type)];  ///< The unconstructed object.

  /**
   * @brief The object.
   * @return A pointer to the storage as the class.
   */
  Type *Get() { return reinterpret_cast<Type *>(bytes); }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined below
};

/// The network subsystem every socket of the tests is made with.
Storage<CNetSubSystem> g_subsystem;
/// The scheduler `CScheduler::Get()` returns.
Storage<CScheduler> g_scheduler;
/// The network the sockets of the running test use; set by `ListeningSocket()`, `nullptr` before.
Network *g_network = nullptr;
/// How often `CScheduler::Yield()` ran; `0` at the start, one more for each call.
unsigned g_yields = 0;

}  // namespace

CTransportLayer *CNetSubSystem::GetTransportLayer(void) { return &g_network->Transport(); }

CNetConfig *CNetSubSystem::GetConfig(void) { return g_network->Config(); }

CScheduler *CScheduler::Get(void) { return g_scheduler.Get(); }

void CScheduler::Yield(void) { ++g_yields; }

CNetSocket::CNetSocket(CNetSubSystem *pNetSubSystem) : m_pNetSubSystem(pNetSubSystem) {}

CNetSocket::~CNetSocket(void) {}

CNetSubSystem *CNetSocket::GetNetSubSystem(void) { return m_pNetSubSystem; }

int CNetSocket::Connect(const char *pHost, const char *pPort) {
  static_cast<void>(pHost);
  static_cast<void>(pPort);
  return -1;
}

namespace prvsly::test::socket_host {

std::unique_ptr<CSocket> ListeningSocket(Network &network, u16 port, unsigned backlog, const char *name) {
  g_network = &network;
  auto socket = std::make_unique<CSocket>(g_subsystem.Get(), IPPROTO_TCP);
  Check(socket->Bind(port) == 0 && socket->Listen(backlog) == 0, name, "the socket listens");
  return socket;
}

std::unique_ptr<CSocket> AcceptClient(CSocket &socket, u16 *client_port) {
  CIPAddress address;
  u16 port = 0;
  std::unique_ptr<CSocket> client(socket.Accept(&address, &port));
  if (client_port != nullptr) {
    *client_port = port;
  }
  return client;
}

u32 ClientConnects(Network &network, u16 client_port) {
  const std::vector<tcp_wire::Segment> synack = network.ClientSends(client_port, tcp_wire::kFlagSyn, kClientSequence, 0);
  const u32 acknowledgment = synack.size() == 1 ? synack.at(0).sequence + 1 : 0;
  network.ClientSends(client_port, tcp_wire::kFlagAck, kClientSequence + 1, acknowledgment);
  return acknowledgment;
}

unsigned Yields() { return g_yields; }

}  // namespace prvsly::test::socket_host
