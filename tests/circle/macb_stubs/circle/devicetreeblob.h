//
// devicetreeblob.h
//
// Stands in for Circle's `devicetreeblob.h` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`. The driver (`lib/macb.cpp`) reads one
// property from the device tree: `local-mac-address` of the Ethernet node.
// The stand-in holds that node and that property alone, with the address
// `kTestMACAddress`.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_DEVICETREEBLOB_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_DEVICETREEBLOB_H_

#include <circle/types.h>

#include <array>
#include <cstddef>
#include <string_view>

/// @brief A node of the device tree; the stand-in has one.
struct TDeviceTreeNode {};

/// @brief A property of a node; the stand-in has one.
struct TDeviceTreeProperty {};

/// @brief The bytes of a MAC address: `6`, as the device tree's
/// `local-mac-address` holds it.
constexpr std::size_t kTestMACAddressBytes = 6;

/// @brief The MAC address the stand-in's Ethernet node gives:
/// `02:00:00:00:00:01`, a locally administered address.
constexpr std::array<u8, kTestMACAddressBytes> kTestMACAddress{0x02, 0x00, 0x00, 0x00, 0x00, 0x01};

/// @brief The path of the Pi 5's Ethernet node, as the driver looks it up.
constexpr std::string_view kTestEthernetNodePath = "/axi/pcie@1000120000/rp1/ethernet@100000";

/// @brief The name of the property that holds the node's MAC address.
constexpr std::string_view kTestMACAddressProperty = "local-mac-address";

/// @brief Circle's device tree, reduced to the Ethernet node's MAC address.
class CDeviceTreeBlob {
 public:
  /// @brief Finds a node by its path.
  /// @param pPath The path.
  /// @param pParentNode Where the search starts; unused.
  /// @return The Ethernet node for `kTestEthernetNodePath`; `nullptr` for any
  /// other path.
  const TDeviceTreeNode *FindNode(const char *pPath, [[maybe_unused]] const TDeviceTreeNode *pParentNode = nullptr) const {
    return std::string_view(pPath) == kTestEthernetNodePath ? &m_Node : nullptr;
  }

  /// @brief Finds a property of a node by its name.
  /// @param pNode The node.
  /// @param pName The name.
  /// @return The MAC address property for the Ethernet node and
  /// `kTestMACAddressProperty`; `nullptr` otherwise.
  const TDeviceTreeProperty *FindProperty(const TDeviceTreeNode *pNode, const char *pName) const {
    return pNode == &m_Node && std::string_view(pName) == kTestMACAddressProperty ? &m_Property : nullptr;
  }

  /// @brief The length of a property's value.
  /// @param pProperty The property, the one `FindProperty()` gives.
  /// @return `kTestMACAddressBytes`.
  std::size_t GetPropertyValueLength([[maybe_unused]] const TDeviceTreeProperty *pProperty) const { return kTestMACAddressBytes; }

  /// @brief A property's value.
  /// @param pProperty The property, the one `FindProperty()` gives.
  /// @return The bytes of `kTestMACAddress`.
  const u8 *GetPropertyValue([[maybe_unused]] const TDeviceTreeProperty *pProperty) const { return kTestMACAddress.data(); }

 private:
  TDeviceTreeNode m_Node{};          ///< The Ethernet node.
  TDeviceTreeProperty m_Property{};  ///< Its MAC address property.
};

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_DEVICETREEBLOB_H_
