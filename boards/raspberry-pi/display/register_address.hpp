/**
 * @file register_address.hpp
 * @brief The type of a memory-mapped register's address.
 *
 * An address has a type of its own, so it can't be passed where the value
 * written to it is meant, or the other way round. Pure, so the register
 * tables (each board's `regs.hpp`) stay usable in the host tests;
 * `mmio.hpp` reads and writes the registers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REGISTER_ADDRESS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REGISTER_ADDRESS_HPP_

#include <cstdint>

namespace kms {

/**
 * @brief The ARM address of a register: any address, with no named values;
 *        `Mmio{}`, `0`, is a table entry's default.
 */
enum class Mmio : std::uintptr_t {};

/**
 * @brief A register at an offset from another.
 * @param base The first register of a block.
 * @param offset The bytes from @p base on, any; registers are `4` bytes
 *        apart (`kWordBytes`).
 * @return The address @p offset bytes after @p base.
 */
constexpr Mmio operator+(Mmio base, std::uint32_t offset) {
  return static_cast<Mmio>(static_cast<std::uintptr_t>(base) + offset);
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_REGISTER_ADDRESS_HPP_
