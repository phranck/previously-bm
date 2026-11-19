//
// mmu_fetch_test_stubs.c
//
// What mmu_fetch_test links the 68040's MMU with (src/cpu/cpummu.c,
// src/cpu/cpummu.h and src/cpu/newcpu_common.c, with the patches that change
// them): the CPU's registers and settings, a physical memory with the page
// tables of one translated page, and the log. Its functions start that MMU,
// set an instruction TTR as MOVEC and as the debugger do, fetch through the
// patched mmu_get_iword() and mmu_get_ilong(), and match an address against
// the instruction TTRs as a fetch does and as the registers themselves give it.
//
// This file is part of Previously. See LICENSE for licensing details.
//

// The headers cpummu.c includes, in its order, as the CPU core's macros
// (`unlikely()`) come from those before its own.
#include "sysconfig.h"
#include "sysdeps.h"

#include "main.h"
#include "hatari-glue.h"

#include "options_cpu.h"
#include "memory.h"
#include "newcpu.h"
#include "cpummu.h"

#include "emulator/previous/machine/mmu_fetch_test.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/// The physical memory's size in bytes: `1048576`. An address is taken
/// modulo this size, so the untranslated page of `PRVSLY_TEST_LOGICAL_PAGE` lies at
/// `PRVSLY_TEST_LOGICAL_PAGE % TEST_MEMORY_BYTES`, apart from the tables and from
/// `PRVSLY_TEST_PHYSICAL_PAGE`.
#define TEST_MEMORY_BYTES 0x100000u
/// Where the supervisor's root table lies: `0x1000`, aligned to its 512 bytes.
#define TEST_ROOT_TABLE 0x1000u
/// Where the one pointer table lies: `0x2000`, aligned to its 512 bytes.
#define TEST_POINTER_TABLE 0x2000u
/// Where the one page table lies: `0x3000`, aligned to its 256 bytes.
#define TEST_PAGE_TABLE 0x3000u
/// The bits of a root or pointer descriptor that make it resident: `2`, its
/// UDT, which `mmu_fill_atc()` asks for with `desc & 2`.
#define TEST_TABLE_RESIDENT 2u
/// The bit of a page descriptor that makes it resident: `1`, its PDT, which
/// `mmu_fill_atc()` asks for with `desc & 1`.
#define TEST_PAGE_RESIDENT 1u
/// Where in a root table the descriptor of an address lies: its bits 25 to
/// 31 times four, `(addr >> 23) & 0x1fc`, as `mmu_fill_atc()` takes it.
#define TEST_ROOT_INDEX(addr) (((addr) >> 23) & 0x1fcu)
/// Where in a pointer table the descriptor of an address lies: its bits 18
/// to 24 times four, `(addr >> 16) & 0x1fc`.
#define TEST_POINTER_INDEX(addr) (((addr) >> 16) & 0x1fcu)
/// Where in a page table of 4 KB pages the descriptor of an address lies:
/// its bits 12 to 17 times four, `(addr >> 10) & 0xfc`.
#define TEST_PAGE_INDEX(addr) (((addr) >> 10) & 0xfcu)
/// The bytes of a page with the test's translation control: `4096`.
#define TEST_PAGE_BYTES 0x1000u
/// The bytes of a long word: `4`, which `test_put_long()` writes one by one.
#define TEST_LONG_BYTES 4u
/// The bits of a byte: `8`.
#define TEST_BYTE_BITS 8u
/// The 68040, as `currprefs.cpu_model` and `currprefs.mmu_model` name it:
/// `68040`.
#define TEST_68040 68040
/// The bits MOVEC keeps of a value written to a TTR: `0xffffe364`
/// (`newcpu_common.c`).
#define TEST_MOVEC_TTR_MASK 0xffffe364u

/// The CPU's registers, which cpummu.c reads and writes as newcpu.c's; all
/// zero until `prvsly_test_mmu_start()`.
struct regstruct regs;
/// The CPU's settings, of which cpummu.c reads the CPU and the MMU; all zero
/// until `prvsly_test_mmu_start()`.
struct uae_prefs currprefs;
/// What the data cache's emulation reads for each 64 KB of the bus, which the
/// table walk's `desc_get_long()` reads; all `0`, nothing cachable.
uae_u8 ce_cachable[65536];

/// The physical memory, all zero until `prvsly_test_mmu_start()` fills it.
static uae_u8 s_memory[TEST_MEMORY_BYTES];

/**
 * @brief The offset in `s_memory` of a physical address: the address modulo
 *        `TEST_MEMORY_BYTES`.
 * @param addr The physical address, any.
 * @return The offset, below `TEST_MEMORY_BYTES`.
 */
static uae_u32 offset_of(uaecptr addr) { return addr % TEST_MEMORY_BYTES; }

/**
 * @brief Reads a big-endian word of the physical memory, as the bus does.
 * @param addr The word's physical address, even.
 * @return The word, from `0` to `0xFFFF`.
 */
static uae_u32 test_get_word(uaecptr addr) {
  return ((uae_u32)s_memory[offset_of(addr)] << TEST_BYTE_BITS) | s_memory[offset_of(addr + 1)];
}

/**
 * @brief Reads a big-endian long word of the physical memory, as the bus does.
 * @param addr The long word's physical address, even.
 * @return The long word.
 */
static uae_u32 test_get_long(uaecptr addr) { return (test_get_word(addr) << (2 * TEST_BYTE_BITS)) | test_get_word(addr + 2); }

/**
 * @brief Writes a big-endian long word into the physical memory, as the bus
 *        does; the table walk writes its descriptors' used bits this way.
 * @param addr The long word's physical address, even.
 * @param value The long word.
 */
static void test_put_long(uaecptr addr, uae_u32 value) {
  for (uae_u32 index = 0; index < TEST_LONG_BYTES; ++index) {
    s_memory[offset_of(addr + index)] = (uae_u8)(value >> (TEST_BYTE_BITS * (TEST_LONG_BYTES - 1 - index)));
  }
}

/// The MMU's physical accesses (`src/cpu/mmu_common.h`), which newcpu.c sets
/// with `mmu_set_funcs()`, here the memory above. Only the fetches and the
/// table walk use them; the others are `NULL`.
uae_u32 (*x_phys_get_iword)(uaecptr) = test_get_word;
uae_u32 (*x_phys_get_ilong)(uaecptr) = test_get_long;
uae_u32 (*x_phys_get_byte)(uaecptr) = NULL;
uae_u32 (*x_phys_get_word)(uaecptr) = test_get_word;
uae_u32 (*x_phys_get_long)(uaecptr) = test_get_long;
void (*x_phys_put_byte)(uaecptr, uae_u32) = NULL;
void (*x_phys_put_word)(uaecptr, uae_u32) = NULL;
void (*x_phys_put_long)(uaecptr, uae_u32) = test_put_long;

/**
 * @brief Fills every even offset of a page of the physical memory with a word.
 * @param page The page's physical address, aligned to `TEST_PAGE_BYTES`.
 * @param word The word, from `0` to `0xFFFF`.
 */
static void fill_page(uaecptr page, uae_u32 word) {
  for (uae_u32 offset = 0; offset < TEST_PAGE_BYTES; offset += 2) {
    s_memory[offset_of(page + offset)] = (uae_u8)(word >> TEST_BYTE_BITS);
    s_memory[offset_of(page + offset + 1)] = (uae_u8)word;
  }
}

/**
 * @brief Starts the 68040's MMU in supervisor mode with no TTR, tables that
 *        translate `PRVSLY_TEST_LOGICAL_PAGE` to `PRVSLY_TEST_PHYSICAL_PAGE` as
 *        `mmu_fill_atc()` walks them, pages of 4 KB, and an empty page cache.
 *
 * The translated page holds `PRVSLY_TEST_TRANSLATED_WORD`, and the logical page's
 * own physical address `PRVSLY_TEST_TRANSPARENT_WORD`.
 */
void prvsly_test_mmu_start(void) {
  memset(s_memory, 0, sizeof s_memory);
  memset(&regs, 0, sizeof regs);
  memset(&currprefs, 0, sizeof currprefs);
  currprefs.cpu_model = TEST_68040;
  currprefs.mmu_model = TEST_68040;
  regs.s = 1;
  regs.srp = TEST_ROOT_TABLE;
  regs.urp = TEST_ROOT_TABLE;
  test_put_long(TEST_ROOT_TABLE + TEST_ROOT_INDEX(PRVSLY_TEST_LOGICAL_PAGE), TEST_POINTER_TABLE | TEST_TABLE_RESIDENT);
  test_put_long(TEST_POINTER_TABLE + TEST_POINTER_INDEX(PRVSLY_TEST_LOGICAL_PAGE), TEST_PAGE_TABLE | TEST_TABLE_RESIDENT);
  test_put_long(TEST_PAGE_TABLE + TEST_PAGE_INDEX(PRVSLY_TEST_LOGICAL_PAGE), PRVSLY_TEST_PHYSICAL_PAGE | TEST_PAGE_RESIDENT);
  fill_page(PRVSLY_TEST_PHYSICAL_PAGE, PRVSLY_TEST_TRANSLATED_WORD);
  fill_page(PRVSLY_TEST_LOGICAL_PAGE, PRVSLY_TEST_TRANSPARENT_WORD);
  mmu_tt_modified();
  mmu_set_tc(MMU_TCR_E);
}

/**
 * @brief Sets an instruction TTR as MOVEC does (`newcpu_common.c`): keeps the
 *        bits of `TEST_MOVEC_TTR_MASK` and announces it (`mmu_tt_modified()`).
 * @param which `PRVSLY_TEST_ITT0` for ITT0, any other for ITT1.
 * @param value The value written.
 */
void prvsly_test_set_itt(int which, uint32_t value) {
  if (which == PRVSLY_TEST_ITT0) {
    regs.itt0 = value & TEST_MOVEC_TTR_MASK;
  } else {
    regs.itt1 = value & TEST_MOVEC_TTR_MASK;
  }
  mmu_tt_modified();
}

/**
 * @brief Sets an instruction TTR through the debugger's `val_move2c2()`, with
 *        the register number MOVEC gives it (`TTR_I0` or `TTR_I1`).
 * @param which `PRVSLY_TEST_ITT0` for ITT0, any other for ITT1.
 * @param value The value written, whole.
 */
void prvsly_test_debugger_set_itt(int which, uint32_t value) { val_move2c2(which == PRVSLY_TEST_ITT0 ? TTR_I0 : TTR_I1, value); }

/**
 * @brief Fetches a word of an instruction through the patched `mmu_get_iword()`.
 * @param addr The logical address, even.
 * @return The word.
 */
uint16_t prvsly_test_fetch_word(uint32_t addr) { return mmu_get_iword(addr, sz_word); }

/**
 * @brief Fetches a long word of an instruction through the patched
 *        `mmu_get_ilong()`.
 * @param addr The logical address, even, within one page.
 * @return The long word.
 */
uint32_t prvsly_test_fetch_long(uint32_t addr) { return mmu_get_ilong(addr, sz_long); }

/**
 * @brief Matches an address against the instruction TTRs through the patched
 *        `mmu_match_ttr_ins()`, as a fetch does.
 * @param addr The logical address.
 * @param super Whether the access is the supervisor's.
 * @return The match and `mmu_cache_state` after it, which was
 *         `PRVSLY_TEST_CACHE_UNTOUCHED` before.
 */
PrvslyTestTtrMatch prvsly_test_fetch_match(uint32_t addr, bool super) {
  mmu_cache_state = PRVSLY_TEST_CACHE_UNTOUCHED;
  const int match = mmu_match_ttr_ins(addr, super);
  return (PrvslyTestTtrMatch){.match = match, .cache_state = mmu_cache_state};
}

/**
 * @brief Matches an address against ITT0 and ITT1 through `mmu_match_ttr()`
 *        with `data` false, which compares the registers as they are now.
 * @param addr The logical address.
 * @param super Whether the access is the supervisor's.
 * @return The match and `mmu_cache_state` after it, which was
 *         `PRVSLY_TEST_CACHE_UNTOUCHED` before.
 */
PrvslyTestTtrMatch prvsly_test_register_match(uint32_t addr, bool super) {
  mmu_cache_state = PRVSLY_TEST_CACHE_UNTOUCHED;
  const int match = mmu_match_ttr(addr, super, false);
  return (PrvslyTestTtrMatch){.match = match, .cache_state = mmu_cache_state};
}
