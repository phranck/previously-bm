//
// tcp_segment_map_test.cpp
//
// Tests that Circle's retransmission timeout calculator
// (lib/net/retranstimeoutcalc.cpp in the pinned integration) keeps one segment
// map and frees it as the array it is. A TCP connection initializes its
// calculator at every SYN it takes, and a listening connection that goes back
// to LISTEN takes the next SYN with the same calculator, so a map made anew at
// each call without freeing the old one is lost memory for every client that
// resets its handshake. The calculator makes the map with new[], so only
// delete[] frees it.
//
// The test replaces the global operator new[] and operator delete[] to count
// the arrays that are made and not yet freed.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/net/retranstimeoutcalc.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <cstddef>
#include <cstdlib>
#include <new>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "TCP segment map";
constexpr u32 kFirstIsn = 1000;          ///< The initial sequence number of the first handshake.
constexpr u32 kNextIsn = 7000;           ///< The initial sequence number of the next handshake on the same connection.
constexpr unsigned kMaxWindow = 0xFFFF;  ///< The largest window, without window scaling, as a TCP connection passes it.
constexpr unsigned kMinMss = 536;        ///< The smallest MSS, as a TCP connection passes it (RFC 1122 4.2.2.6).

/// The arrays `operator new[]` made that `operator delete[]` has not freed; default `0`.
long g_live_arrays = 0;

}  // namespace

/// @brief Makes an array's memory and counts it, as every `new[]` of the test program does.
/// @param size The bytes; `0` gets one byte, so every array has its own address.
/// @return The memory.
/// @throws std::bad_alloc when the host has none left.
void *operator new[](std::size_t size) {
  void *memory = std::malloc(size == 0 ? 1 : size);  // NOLINT(cppcoreguidelines-no-malloc): the replaced operator itself
  if (memory == nullptr) {
    throw std::bad_alloc();
  }
  ++g_live_arrays;
  return memory;
}

/// @brief Frees an array's memory and counts it, as every `delete[]` of the test program does.
/// @param memory What `operator new[]` gave; `nullptr` changes nothing.
void operator delete[](void *memory) noexcept {
  if (memory != nullptr) {
    --g_live_arrays;
    std::free(memory);  // NOLINT(cppcoreguidelines-no-malloc): the replaced operator itself
  }
}

/// @brief Frees an array's memory with its size, which the compiler may call instead; the same as the one without.
/// @param memory What `operator new[]` gave; `nullptr` changes nothing.
/// @param size The bytes; unused.
void operator delete[](void *memory, [[maybe_unused]] std::size_t size) noexcept { operator delete[](memory); }

namespace {

/// @brief A second handshake on the same calculator keeps one map, and the calculator frees it with `delete[]`.
void TestTheCalculatorKeepsOneMapAndFreesIt() {
  const long before = g_live_arrays;
  {
    CRetransmissionTimeoutCalculator calculator;
    calculator.Initialize(kFirstIsn, kMaxWindow, kMinMss);
    Check(g_live_arrays == before + 1, kName, "the first handshake makes one segment map");
    calculator.Initialize(kNextIsn, kMaxWindow, kMinMss);
    Check(g_live_arrays == before + 1, kName, "the next handshake on the same connection keeps one segment map");
  }
  Check(g_live_arrays == before, kName, "the calculator frees its map with delete[]");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestTheCalculatorKeepsOneMapAndFreesIt();
  return prvsly::test::Finish();
}
