//
// tcp_handle_rule_test.cpp
//
// Tests that Circle's transport layer and TCP connections (lib/net/
// transportlayer.cpp and lib/net/tcpconnection.cpp in the pinned integration)
// refuse a call that breaks their rules and report it, in a build with NDEBUG
// as well, where assert() checks nothing. A handle names its connection from
// Listen(), Connect() or Bind() until the call that gives it up, Disconnect(),
// and the transport layer deletes the connection once it has ended and its
// handle was given up. A call with a handle that was given up, or that never
// named a connection, would reach a connection of somebody else's or none, so
// the transport layer refuses it and logs it with its caller. A TCP connection
// that finds itself in a state a call or a timer does not expect logs that too.
//
// The test builds Circle's TCP objects with NDEBUG (tests/circle/module.mk)
// and counts the messages of the logger stub (stubs/circle/logger.h).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>
#include <circle/net/error.h>
#include <circle/net/in.h>
#include <circle/net/netbuffer.h>
#include <circle/net/tcpconnection.h>
#include <circle/types.h>

#include <string>

#include "core/testing/check.hpp"
#include "tests/circle/tcp_network.hpp"
#include "tests/circle/tcp_wire.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::tcp_network::Network;
using prvsly::test::tcp_wire::Wire;

constexpr const char *kName = "TCP handle rule";
constexpr u16 kPort = 8810;               ///< The port the listening connections wait on.
constexpr int kNegativeHandle = -1;       ///< A handle no call returns: they count from `0`.
constexpr unsigned kPayloadBytes = 16;    ///< The bytes of the data a call tries to send.
constexpr const char *kCaller = "caller";  ///< The word a report of a broken handle rule names its caller with.

/// @brief Counts the messages the logger stub wrote.
/// @return The count.
unsigned Reports() { return CLogger::Get()->Written(); }

/// @brief Whether the last message names the caller, so the code that broke the rule can be found.
/// @return `true` when it holds `kCaller`.
bool LastNamesTheCaller() { return CLogger::Get()->Last().find(kCaller) != std::string::npos; }

/// @brief A second `Disconnect()` of a handle, before the transport layer deleted its connection, is refused and reported.
void TestAGivenUpHandleIsRefusedAndReported() {
  Network network(kPort);
  const int handle = network.Listen();
  network.Transport().Disconnect(handle);

  const unsigned before = Reports();
  Check(network.Transport().Disconnect(handle) == -NET_ERROR_INVALID_VALUE, kName, "a second Disconnect() of a handle is refused");
  Check(Reports() == before + 1 && LastNamesTheCaller(), kName, "and reported with its caller");

  const unsigned later = Reports();
  CNetBuffer *data = new CNetBuffer(CNetBuffer::TCPSend, kPayloadBytes);
  const int sent = network.Transport().Send(data, MSG_DONTWAIT, handle);
  Check(sent < 0, kName, "a Send() with a handle that was given up is refused");
  Check(Reports() == later + 1 && LastNamesTheCaller(), kName, "and reported with its caller");
  if (sent < 0) {
    delete data;  // a refused buffer stays the caller's, as CSocket::Send() deletes it
  }
  network.Process();
}

/// @brief A handle that names no connection counts as terminated, and the call is reported.
void TestAnUnknownHandleIsTerminatedAndReported() {
  Network network(kPort);
  const unsigned before = Reports();
  Check(network.Transport().IsTerminated(0) != FALSE, kName, "a handle that names no connection counts as terminated");
  Check(Reports() == before + 1 && LastNamesTheCaller(), kName, "and its use is reported with its caller");
  Check(network.Listen() == 0 && network.Transport().IsTerminated(0) == FALSE, kName, "a waiting connection is not terminated");
  network.Disconnect(0);
}

/// @brief A negative handle is refused and reported, never read as an index.
void TestANegativeHandleIsRefusedAndReported() {
  Network network(kPort);
  const unsigned before = Reports();
  Check(network.Transport().Disconnect(kNegativeHandle) == -NET_ERROR_INVALID_VALUE, kName, "Disconnect() of a negative handle is refused");
  Check(Reports() == before + 1 && LastNamesTheCaller(), kName, "and reported with its caller");
}

/// @brief A call a TCP connection does not expect in its state is reported in a build with NDEBUG.
void TestAnUnexpectedStateIsReported() {
  Wire wire;
  CTCPConnection connection(wire.Config(), wire.Layer(), kPort);
  const unsigned before = Reports();
  Check(connection.Connect() == -NET_ERROR_INVALID_VALUE, kName, "Connect() of a listening connection is refused");
  Check(Reports() > before, kName, "and reported, though NDEBUG is defined");
  connection.Close();
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAGivenUpHandleIsRefusedAndReported();
  TestAnUnknownHandleIsTerminatedAndReported();
  TestANegativeHandleIsRefusedAndReported();
  TestAnUnexpectedStateIsReported();
  return prvsly::test::Finish();
}
