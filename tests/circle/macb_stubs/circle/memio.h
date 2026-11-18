//
// memio.h
//
// Stands in for Circle's `memio.h` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`. `read32()` and `write32()` go to the
// register space the test puts behind every address, a stand-in for the
// controller, and not to memory. The driver (`lib/macb.cpp`) reaches its
// controller through these two alone.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMIO_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMIO_H_

#include <circle/types.h>

/// @brief What answers the register accesses of the code under test.
class CRegisterSpace {
 public:
  CRegisterSpace() = default;
  CRegisterSpace(const CRegisterSpace &) = delete;
  CRegisterSpace &operator=(const CRegisterSpace &) = delete;
  CRegisterSpace(CRegisterSpace &&) = delete;
  CRegisterSpace &operator=(CRegisterSpace &&) = delete;
  virtual ~CRegisterSpace() = default;

  /// @brief Reads a register.
  /// @param ulAddress The register's address, as the code under test computes
  /// it from its controller's base.
  /// @return The register's value.
  virtual u32 Read32(uintptr ulAddress) = 0;

  /// @brief Writes a register.
  /// @param ulAddress The register's address, as the code under test computes
  /// it from its controller's base.
  /// @param nValue The value written.
  virtual void Write32(uintptr ulAddress, u32 nValue) = 0;

  /// @brief The space behind every address.
  /// @return A reference to it, `nullptr` until the test sets it, which the
  /// test does before the code under test touches a register.
  static CRegisterSpace *&Current() {
    static CRegisterSpace *space = nullptr;
    return space;
  }
};

/// @brief Reads a register, as Circle's `read32()` does, from the test's
/// register space.
/// @param ulAddress The register's address.
/// @return The value `CRegisterSpace::Current()` answers.
static inline u32 read32(uintptr ulAddress) { return CRegisterSpace::Current()->Read32(ulAddress); }

/// @brief Writes a register, as Circle's `write32()` does, to the test's
/// register space.
/// @param ulAddress The register's address.
/// @param nValue The value written.
static inline void write32(uintptr ulAddress, u32 nValue) { CRegisterSpace::Current()->Write32(ulAddress, nValue); }

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMIO_H_
