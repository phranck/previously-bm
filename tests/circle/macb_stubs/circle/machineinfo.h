//
// machineinfo.h
//
// Stands in for Circle's `machineinfo.h` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`. The driver (`lib/macb.cpp`) asks it
// for the device tree and names the bus its controller sits on
// (`PCIE_BUS_MACB`).
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_MACHINEINFO_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_MACHINEINFO_H_

#include <circle/devicetreeblob.h>

/// @brief The bus of the Pi 5's Ethernet controller, as Circle's
/// `machineinfo.h` names it for the Pi 5: `0`, its on-board bus.
#define PCIE_BUS_MACB 0

/// @brief Circle's machine information, reduced to the device tree.
class CMachineInfo {
 public:
  /// @brief The one machine.
  /// @return The machine every caller shares.
  static CMachineInfo *Get() {
    static CMachineInfo machine;
    return &machine;
  }

  /// @brief The device tree.
  /// @return The stand-in device tree, which holds the Ethernet node.
  const CDeviceTreeBlob *GetDTB() const { return &m_DTB; }

 private:
  CDeviceTreeBlob m_DTB{};  ///< The device tree.
};

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_MACHINEINFO_H_
