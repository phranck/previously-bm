/**
 * @file mmu_fetch_test.h
 * @brief The 68040 MMU that `mmu_fetch_test` runs.
 *
 * The stand-ins of `mmu_fetch_test_stubs.c` start it. This holds the page
 * its tables translate, the words a fetch reads from it translated and
 * untranslated, the TTRs the test sets, and the calls that start it, fetch
 * through it and count its matches of the instruction TTRs. C, for the
 * stand-ins, which are compiled with Previous's flags, as much as for the
 * test.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_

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
/// The same TTR write protected (bit 2): `0x0400C004`. An instruction fetch
/// takes it as a match, and the debugger's translation does not.
#define PRVSLY_TEST_TTR_OVER_PAGE_WRITE_PROTECTED 0x0400C004u
/// An instruction TTR over the 16 MB from `0xFF000000`, which the test's page
/// is not in: `0xFF00C000`. With it a fetch matches the TTRs, and none matches.
#define PRVSLY_TEST_TTR_ELSEWHERE 0xFF00C000u
/// The first instruction TTR, ITT0, as `prvsly_test_set_itt()` names it: `0`.
#define PRVSLY_TEST_ITT0 0
/// The second instruction TTR, ITT1, as `prvsly_test_set_itt()` names it: `1`,
/// and any value but `PRVSLY_TEST_ITT0`.
#define PRVSLY_TEST_ITT1 1

/**
 * @brief Starts the 68040's MMU in supervisor mode with no TTR, pages of
 *        4 KB, tables that translate `PRVSLY_TEST_LOGICAL_PAGE` to
 *        `PRVSLY_TEST_PHYSICAL_PAGE`, and an empty page cache. The count of
 *        matches starts at `0`.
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
 * @brief Has the debugger translate an instruction address and end
 *        (`debug_mmu_translate()`, `debug_mmu_translate_end()`).
 * @param addr The logical address.
 * @return The physical address it gives.
 */
uint32_t prvsly_test_debugger_translate(uint32_t addr);

/**
 * @brief How often the fetches matched the instruction TTRs since the last
 *        start (`mmu_match_ttr_ins()`).
 * @return The count, from `0`.
 */
unsigned prvsly_test_ttr_matches(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_MMU_FETCH_TEST_H_ */
