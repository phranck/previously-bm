/**
 * @file mmio.hpp
 * @brief Reading and writing the display hardware's registers.
 *
 * Every access goes through an address of its own type
 * (`register_address.hpp`) and every field through its declaration
 * (`bits.hpp`). Each access is a 32-bit one.
 *
 * Source: Circle, `include/circle/memio.h` (`read32()`, `write32()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MMIO_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MMIO_HPP_

#include "core/bits/bits.hpp"
#include "boards/raspberry-pi/display/clock.hpp"
#include "boards/raspberry-pi/display/register_address.hpp"

#include <chrono>
#include <circle/memio.h>
#include <cstdint>

namespace kms {

/**
 * @brief Reads a register.
 * @param reg The register.
 * @return Its value, any 32 bits.
 */
inline std::uint32_t Read(Mmio reg) { return read32(static_cast<std::uintptr_t>(reg)); }

/**
 * @brief Writes a register.
 * @param reg The register.
 * @param value The value written, all 32 bits of it.
 */
inline void Write(Mmio reg, std::uint32_t value) { write32(static_cast<std::uintptr_t>(reg), value); }

/**
 * @brief Sets bits of a register, leaving the others: a read and a write,
 *        not one step.
 * @param reg The register.
 * @param bits The bits set; `0` writes the register back as it was.
 */
inline void SetBits(Mmio reg, std::uint32_t bits) { Write(reg, Read(reg) | bits); }

/**
 * @brief Clears bits of a register, leaving the others: a read and a write,
 *        not one step.
 * @param reg The register.
 * @param bits The bits cleared.
 */
inline void ClearBits(Mmio reg, std::uint32_t bits) { Write(reg, Read(reg) & ~bits); }

/**
 * @brief Replaces one field of a register, leaving its other bits.
 * @param reg The register.
 * @param field The field replaced.
 * @param value Its new value; bits beyond the field's width are dropped.
 */
inline void PutField(Mmio reg, BitField field, std::uint32_t value) {
  Write(reg, (Read(reg) & ~Mask(field)) | Put(field, value));
}

/**
 * @brief Waits, holding the core, until one of a register's bits is set.
 * @param reg The register.
 * @param mask The bits watched; any one set ends the wait.
 * @param timeout The longest wait.
 * @return `true` once one is set, `false` on a time out.
 */
inline bool WaitForSet(Mmio reg, std::uint32_t mask, std::chrono::milliseconds timeout) {
  return WaitUntil([&] { return (Read(reg) & mask) != 0; }, timeout);
}

/**
 * @brief Waits, holding the core, until all of a register's bits are clear.
 * @param reg The register.
 * @param mask The bits watched.
 * @param timeout The longest wait.
 * @return `true` once all are clear, `false` on a time out.
 */
inline bool WaitForClear(Mmio reg, std::uint32_t mask, std::chrono::milliseconds timeout) {
  return WaitUntil([&] { return (Read(reg) & mask) == 0; }, timeout);
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_MMIO_HPP_
