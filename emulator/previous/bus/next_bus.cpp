/**
 * @file next_bus.cpp
 * @brief Previous's NeXTbus calls, with the CPU board alone.
 *
 * Previous's `NextBus.cpp` also puts NeXTdimension boards in a Cube's slots,
 * each an Intel i860 with 1120x832 32-bit colour that Previous runs on a
 * thread of its own (`src/dimension/`), which is not built. Here the CPU
 * board (slot `0`) answers as there, and every other slot and every board
 * is empty, so the NeXT gets a bus error there, as on a Cube with nothing
 * in it. Previous's memory map routes only the slot space and the board
 * space of a Cube with a NeXTbus interface chip here
 * (`emulator/previous/bus/bus_slot.hpp`); a NeXTstation never reaches them.
 *
 * The NeXTdimension's calls the rest of Previous makes are here too, doing
 * nothing. Only the calls something that is built makes are here.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/bus/bus_slot.hpp"

#include <cstdint>

#include <configuration.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <m68000.h>
#include <nbic.h>
}
#include <NextBus.hpp>

// The NeXTdimension's calls Previous makes, as its dimension.hpp declares
// them; that header brings the i860's core with it in C++, which is not
// built.
extern "C" {
/** What runs the i860 for a number of the CPU's cycles, which it is given as
 *  its one parameter. */
using i860_run_func = void (*)(int);
/// The i860's run: `NoI860`, which does nothing. Previous's CPU core adds up
/// the CPU's cycles and calls it with them once more than `100` have
/// gathered (`run_other_MPUs` in Previous's `cpu/newcpu.c`).
extern i860_run_func i860_Run;
void ND_VBL_Handler();
void ND_Video_VBL_Handler();
void nd_start_debugger();
uint32_t *nd_vram_for_slot(int slot);
}

namespace {

/**
 * @brief Gives the NeXT a bus error, as an empty slot does.
 *
 * Previous's `M68000_BusError` (`m68000.c`) raises the CPU's bus error for
 * a data access at @p address.
 *
 * @param address The address, any.
 * @param read `BUS_ERROR_READ` (`1`) for a read, `BUS_ERROR_WRITE` (`0`) for
 *        a write.
 * @param size The access's bytes: `BUS_ERROR_SIZE_BYTE` (`1`),
 *        `BUS_ERROR_SIZE_WORD` (`2`) or `BUS_ERROR_SIZE_LONG` (`4`).
 * @param value What a write wrote, in its low @p size bytes; `0` for a read.
 * @return `0`, what a read gives.
 */
uae_u32 BusError(uaecptr address, int read, int size, uae_u32 value) {
  M68000_BusError(address, read, size, BUS_ERROR_ACCESS_DATA, value);
  return 0;
}

/**
 * @brief Whether an address is the CPU board's.
 * @param address An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @return `true` if it is in slot `prvsly::kCpuSlot`, `false` for any other
 *         slot.
 */
bool CpuBoard(uaecptr address) {
  return prvsly::NextBusSlot(address) == prvsly::kCpuSlot;
}

/** @brief Does nothing for the i860's cycles, more than `100` each time
 *         (`i860_Run`): there is no NeXTdimension. */
void NoI860(int /*cycles*/) {}

}  // namespace

extern "C" {

i860_run_func i860_Run = NoI860;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's, see above

/**
 * @brief A long word read in the slot space.
 *
 * Previous's memory map calls it for every long word read there
 * (`NEXTBUS_slot_bank` in `cpu/memory.c`), and so do the word and byte
 * reads and the writes below for theirs.
 *
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @return In slot `0`, what the CPU board's NeXTbus interface chip gives
 *         (`nb_cpu_slot_lget` in Previous's `nbic.c`); in any other slot,
 *         `0` after a bus error.
 */
uae_u32 nextbus_slot_lget(uaecptr addr) {
  return CpuBoard(addr) ? nb_cpu_slot_lget(addr) : BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_LONG, 0);
}

/**
 * @brief A word read in the slot space.
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @return In slot `0`, what the CPU board's chip gives (`nb_cpu_slot_wget`);
 *         in any other slot, `0` after a bus error.
 */
uae_u32 nextbus_slot_wget(uaecptr addr) {
  return CpuBoard(addr) ? nb_cpu_slot_wget(addr) : BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_WORD, 0);
}

/**
 * @brief A byte read in the slot space.
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @return In slot `0`, what the CPU board's chip gives (`nb_cpu_slot_bget`);
 *         in any other slot, `0` after a bus error.
 */
uae_u32 nextbus_slot_bget(uaecptr addr) {
  return CpuBoard(addr) ? nb_cpu_slot_bget(addr) : BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_BYTE, 0);
}

/**
 * @brief A long word written in the slot space.
 *
 * In slot `0` the CPU board's chip takes it (`nb_cpu_slot_lput`); in any
 * other slot it is a bus error.
 *
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @param val The long word, any.
 */
void nextbus_slot_lput(uaecptr addr, uae_u32 val) {
  if (CpuBoard(addr)) {
    nb_cpu_slot_lput(addr, val);
  } else {
    (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_LONG, val);
  }
}

/**
 * @brief A word written in the slot space.
 *
 * In slot `0` the CPU board's chip takes it (`nb_cpu_slot_wput`); in any
 * other slot it is a bus error.
 *
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @param val The word, in the low 16 bits; the bits above are dropped.
 */
void nextbus_slot_wput(uaecptr addr, uae_u32 val) {
  if (CpuBoard(addr)) {
    nb_cpu_slot_wput(addr, static_cast<uint16_t>(val));
  } else {
    (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_WORD, val);
  }
}

/**
 * @brief A byte written in the slot space.
 *
 * In slot `0` the CPU board's chip takes it (`nb_cpu_slot_bput`); in any
 * other slot it is a bus error.
 *
 * @param addr An address in the slot space, `0xF0000000` to `0xFFFFFFFF`.
 * @param val The byte, in the low 8 bits; the bits above are dropped.
 */
void nextbus_slot_bput(uaecptr addr, uae_u32 val) {
  if (CpuBoard(addr)) {
    nb_cpu_slot_bput(addr, static_cast<uint8_t>(val));
  } else {
    (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_BYTE, val);
  }
}

/**
 * @brief A long word read in the board space, where there is no board.
 *
 * Previous's memory map calls it for every long word read there
 * (`NEXTBUS_board_bank` in `cpu/memory.c`), and so do the word and byte
 * reads and the writes below for theirs.
 *
 * @param addr An address in the board space of slots `2` to `7`,
 *        `0x20000000` to `0x7FFFFFFF`.
 * @return `0`, after a bus error.
 */
uae_u32 nextbus_board_lget(uaecptr addr) {
  return BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_LONG, 0);
}

/**
 * @brief A word read in the board space.
 * @param addr An address in the board space, `0x20000000` to `0x7FFFFFFF`.
 * @return `0`, after a bus error.
 */
uae_u32 nextbus_board_wget(uaecptr addr) {
  return BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_WORD, 0);
}

/**
 * @brief A byte read in the board space.
 * @param addr An address in the board space, `0x20000000` to `0x7FFFFFFF`.
 * @return `0`, after a bus error.
 */
uae_u32 nextbus_board_bget(uaecptr addr) {
  return BusError(addr, BUS_ERROR_READ, BUS_ERROR_SIZE_BYTE, 0);
}

/**
 * @brief A long word written in the board space: a bus error.
 * @param addr An address in the board space, `0x20000000` to `0x7FFFFFFF`.
 * @param val The long word, any; nothing keeps it.
 */
void nextbus_board_lput(uaecptr addr, uae_u32 val) {
  (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_LONG, val);
}

/**
 * @brief A word written in the board space: a bus error.
 * @param addr An address in the board space, `0x20000000` to `0x7FFFFFFF`.
 * @param val The word, in the low 16 bits; nothing keeps it.
 */
void nextbus_board_wput(uaecptr addr, uae_u32 val) {
  (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_WORD, val);
}

/**
 * @brief A byte written in the board space: a bus error.
 * @param addr An address in the board space, `0x20000000` to `0x7FFFFFFF`.
 * @param val The byte, in the low 8 bits; nothing keeps it.
 */
void nextbus_board_bput(uaecptr addr, uae_u32 val) {
  (void)BusError(addr, BUS_ERROR_WRITE, BUS_ERROR_SIZE_BYTE, val);
}

/** @brief Nothing: there is no board to set up. Previous calls it at each
 *         cold reset, as it sets up the NeXT's memory (`memory_init` in
 *         `cpu/memory.c`), and no NeXTdimension is asked for then:
 *         `StartupSettings()` in
 *         `emulator/previous/machine/machine_settings.cpp` switches every
 *         one off before the first reset. */
void nextbus_init() {}

/** @brief Nothing: there is no board to free. Previous calls it as it frees
 *         the NeXT's memory (`memory_uninit` in `cpu/memory.c`). */
void nextbus_uninit() {}

/** @brief Nothing: there is no board to reset. Previous calls it at each
 *         reset (`reset.c`). */
void NextBus_Reset() {}

/** @brief Nothing: there is no board to pause. The emulator calls it with
 *         `true` as it pauses the NeXT and `false` as it lets it run again
 *         (`Main_PauseEmulation` and `Main_UnPauseEmulation` in
 *         `emulator/previous/machine/previous_run.cpp`). */
void NextBus_Pause(bool /*pause*/) {}

/** @brief Nothing: there is no NeXTdimension's display. Previous's table of
 *         timed events holds it (`cycInt.c`), but only the NeXTdimension's
 *         code, which is not built, schedules its event. */
void ND_VBL_Handler() {}

/** @brief Nothing: there is no NeXTdimension's video. As for
 *         `ND_VBL_Handler()`, nothing built schedules its event. */
void ND_Video_VBL_Handler() {}

/** @brief Nothing: there is no i860 to debug. Previous's shortcut for the
 *         i860's debugger calls it (`shortcut.c`). */
void nd_start_debugger() {}

/**
 * @brief A NeXTdimension's video memory, for screenshots.
 *
 * Previous's screen grab asks for it for a monitor in a slot above `0`
 * (`grab.c`), and writes no picture when it gets none.
 *
 * @return `nullptr`: there is none.
 */
uint32_t *nd_vram_for_slot(int /*slot*/) {
  return nullptr;
}

}  // extern "C"
