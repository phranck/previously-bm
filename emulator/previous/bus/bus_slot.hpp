/**
 * @file bus_slot.hpp
 * @brief The NeXTbus slot an address is in.
 *
 * The NeXT puts each slot's memory at its own address: bits 24 to 27 of a
 * slot space address name the slot, and bits 28 to 31 of a board space
 * address the board. Previous maps the slot space at `0xF0000000` to
 * `0xFFFFFFFF` and the board space of slots `2` to `7` only on a Cube whose
 * settings give it a NeXTbus interface chip (`bNBIC`, in `memory_init` of
 * Previous's `cpu/memory.c`). Slot `0` is the CPU board's. Pure, so
 * `bus_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_BUS_BUS_SLOT_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_BUS_BUS_SLOT_HPP_

#include <cstdint>

namespace prvsly {

/// The slot of the CPU board: `0`, the only slot with a board in it, since
/// no NeXTdimension is built. A slot space access that `NextBusSlot()` puts
/// here goes to the CPU board's NeXTbus interface chip (`nb_cpu_slot_lget`
/// and the others in Previous's `nbic.c`); one in any other slot is a bus
/// error (`next_bus.cpp`).
inline constexpr unsigned kCpuSlot = 0;

/**
 * @brief The slot an address in the slot space is in.
 *
 * `next_bus.cpp` compares it with `kCpuSlot` for every read and write in
 * the slot space.
 *
 * @param address Any address. Only bits 24 to 27 count; the bits above them,
 *        `0xF` in the slot space, and the bits below are left aside.
 * @return The slot, from `0` to `15`.
 */
constexpr unsigned NextBusSlot(std::uint32_t address) {
  /// Where the slot's bits start: bit `24`.
  constexpr unsigned kSlotShift = 24;
  /// The slot's bits, 24 to 27: `0x0F000000`.
  constexpr std::uint32_t kSlotMask = 0x0F000000U;
  return (address & kSlotMask) >> kSlotShift;
}

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_BUS_BUS_SLOT_HPP_
