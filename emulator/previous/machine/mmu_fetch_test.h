/**
 * @file mmu_fetch_test.h
 * @brief The 68040 MMU that `mmu_fetch_test` runs.
 *
 * The stand-ins of `mmu_fetch_test_stubs.c` start it. This holds the page
 * its tables translate, the words a fetch reads from it translated and
 * untranslated, the TTRs the test sets, and the calls that start it, set an
 * instruction TTR as MOVEC and as the debugger do, fetch through it, and
 * match an address against the instruction TTRs. C, for the stand-ins, which
 * are compiled with Previous's flags, as much as for the test.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/// The logical page the tables translate, in the 16 MB a TTR with the logical
/// base `0x04` covers: `0x04080000`.
#define PRVSLY_TEST_LOGICAL_PAGE 0x04080000u
/// The physical page the tables translate it to: `0x00010000`.
#define PRVSLY_TEST_PHYSICAL_PAGE 0x00010000u
/// The word the translated page holds at each even offset: `0x1111`.
#define PRVSLY_TEST_TRANSLATED_WORD 0x1111u
/// The word the logical page's own physical address holds at each even
/// offset, which a fetch reads where a TTR matches: `0x2222`.
#define PRVSLY_TEST_TRANSPARENT_WORD 0x2222u
/// An instruction TTR over the 16 MB of `PRVSLY_TEST_LOGICAL_PAGE`, for the
/// supervisor and the user alike: `0x0400C000`, the logical base `0x04` with
/// no mask, enabled (bit 15), the S field ignored (bit 14).
#define PRVSLY_TEST_TTR_OVER_PAGE 0x0400C000u
/// An instruction TTR over the 16 MB from `0xFF000000`, which the test's page
/// is not in: `0xFF00C000`.
#define PRVSLY_TEST_TTR_ELSEWHERE 0xFF00C000u
/// The first instruction TTR, ITT0, as `prvsly_test_set_itt()` and
/// `prvsly_test_debugger_set_itt()` name it: `0`.
#define PRVSLY_TEST_ITT0 0
/// The second instruction TTR, ITT1, as `prvsly_test_set_itt()` and
/// `prvsly_test_debugger_set_itt()` name it: `1`, and any value but
/// `PRVSLY_TEST_ITT0`.
#define PRVSLY_TEST_ITT1 1

/**
 * @brief What an address's match against the instruction TTRs gives.
 */
typedef struct {
  /// `0` for no match (`TTR_NO_MATCH`), `1` for a write-protected match
  /// (`TTR_NO_WRITE`), `2` for a match (`TTR_OK_MATCH`); `0` by default.
  int match;
  /// `mmu_cache_state` after the match: the matching TTR's cache mode, or
  /// `PRVSLY_TEST_CACHE_UNTOUCHED`, the value it had before, without a match;
  /// `0` by default.
  uint8_t cache_state;
} PrvslyTestTtrMatch;

/// What `mmu_cache_state` holds before an address is matched, so a match that
/// leaves it alone shows: `0xA5`, which is no cache mode a TTR gives.
#define PRVSLY_TEST_CACHE_UNTOUCHED 0xA5u

/**
 * @brief Starts the 68040's MMU in supervisor mode with no TTR, pages of
 *        4 KB, tables that translate `PRVSLY_TEST_LOGICAL_PAGE` to
 *        `PRVSLY_TEST_PHYSICAL_PAGE`, and an empty page cache.
 */
void prvsly_test_mmu_start(void);

/**
 * @brief Sets an instruction TTR as MOVEC does, and announces it
 *        (`mmu_tt_modified()`).
 * @param which `PRVSLY_TEST_ITT0` or `PRVSLY_TEST_ITT1`.
 * @param value The value written.
 */
void prvsly_test_set_itt(int which, uint32_t value);

/**
 * @brief Sets an instruction TTR as the debugger's register command does
 *        (`val_move2c2()`).
 * @param which `PRVSLY_TEST_ITT0` or `PRVSLY_TEST_ITT1`.
 * @param value The value written.
 */
void prvsly_test_debugger_set_itt(int which, uint32_t value);

/**
 * @brief Fetches a word of an instruction (`mmu_get_iword()`).
 * @param addr The logical address, even.
 * @return The word.
 */
uint16_t prvsly_test_fetch_word(uint32_t addr);

/**
 * @brief Fetches a long word of an instruction (`mmu_get_ilong()`).
 * @param addr The logical address, even, within one page.
 * @return The long word.
 */
uint32_t prvsly_test_fetch_long(uint32_t addr);

/**
 * @brief Matches an address against the instruction TTRs as a fetch does
 *        (`mmu_match_ttr_ins()`).
 * @param addr The logical address.
 * @param super Whether the access is the supervisor's.
 * @return The match, with `mmu_cache_state` set to
 *         `PRVSLY_TEST_CACHE_UNTOUCHED` before it.
 */
PrvslyTestTtrMatch prvsly_test_fetch_match(uint32_t addr, bool super);

/**
 * @brief Matches an address against ITT0 and ITT1 as they are now, through
 *        `mmu_match_ttr()` with `data` false, which compares the registers
 *        themselves.
 * @param addr The logical address.
 * @param super Whether the access is the supervisor's.
 * @return The match, with `mmu_cache_state` set to
 *         `PRVSLY_TEST_CACHE_UNTOUCHED` before it.
 */
PrvslyTestTtrMatch prvsly_test_register_match(uint32_t addr, bool super);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_ */
