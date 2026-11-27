//
// bcmpciehostbridge.h
//
// Stands in for Circle's `bcmpciehostbridge.h` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`. The driver (`lib/macb.cpp`) asks it
// only for the offset that makes a bus address of an address in memory
// (`PTR_TO_DMA()`). On the host there is no bus, so the offset is `0` and the
// stand-in of the controller reads a buffer through the address the driver
// gives it.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_BCMPCIEHOSTBRIDGE_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_BCMPCIEHOSTBRIDGE_H_

#include <circle/machineinfo.h>
#include <circle/types.h>

/// @brief Circle's PCIe host bridge, reduced to the bus addresses.
class CBcmPCIeHostBridge {
 public:
  /// @brief The offset of a bus's addresses from the addresses in memory.
  /// @param nBus The bus, such as `PCIE_BUS_MACB`; unused.
  /// @return `0`: on the host a bus address is the address in memory.
  static u64 GetDMAAddress([[maybe_unused]] unsigned nBus) { return 0; }
};

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_BCMPCIEHOSTBRIDGE_H_
