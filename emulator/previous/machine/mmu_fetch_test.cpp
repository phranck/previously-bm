/**
 * @file mmu_fetch_test.cpp
 * @brief The 68040's instruction fetch matches the transparent translation
 *        registers as the registers themselves give it, after every write of
 *        a TTR by MOVEC or by the debugger
 *        (`patches/previous/mmu_ttr_table.diff`).
 *
 * The MMU is Previous's own, patched as the build patches it, with the
 * stand-ins of `mmu_fetch_test_stubs.c` (`mmu_fetch_test.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "emulator/previous/machine/mmu_fetch_test.h"

#include <array>
#include <cstdint>

namespace {

using prvsly::test::Check;

/// The bytes from one word of an instruction to the next: `2`.
constexpr std::uint32_t kWordBytes = 2;
/// The bits of a word: `16`.
constexpr unsigned kWordBits = 16;
/// The 16 MB regions of the address space, one for each value of an address's top byte: `256`.
constexpr std::uint32_t kRegions = 256;
/// How far a region's number is shifted left to give its first address: `24`.
constexpr unsigned kRegionShift = 24;
/// An offset inside a region, added to its first address, so a match that read more than the top byte would show:
/// `0x00ABCDE0`.
constexpr std::uint32_t kInsideRegion = 0x00ABCDE0u;

/// The long word a fetch reads where both of its words are `word`.
constexpr std::uint32_t LongOf(std::uint32_t word) { return (word << kWordBits) | word; }

/** @brief The two instruction TTRs of one case. */
struct TtrPair {
  std::uint32_t itt0 = 0;  ///< ITT0's value; `0`, disabled, by default.
  std::uint32_t itt1 = 0;  ///< ITT1's value; `0`, disabled, by default.
};

/// A TTR over `0x00000000` to `0x0FFFFFFF` (logical base `0x00`, mask `0x0F`) for the supervisor alone (bit 15 enabled,
/// bit 13 the supervisor): `0x000FA000`.
constexpr std::uint32_t kTtrSupervisorLow = 0x000FA000u;
/// A TTR over the 16 MB from `0x80000000` for the user alone (bit 15 enabled, bits 14 and 13 clear), write protected
/// (bit 2), with caching disabled (bit 6): `0x80008044`.
constexpr std::uint32_t kTtrUserProtectedUncached = 0x80008044u;
/// A TTR over `0x40000000` to `0x7FFFFFFF` (mask `0x3F`) for both kinds of access (bits 15 and 14), in copyback mode
/// (bit 5): `0x403FC020`.
constexpr std::uint32_t kTtrCopybackMiddle = 0x403FC020u;
/// A TTR over the whole address space (mask `0xFF`) for both kinds of access, with caching disabled: `0x00FFC040`.
constexpr std::uint32_t kTtrUncachedEverywhere = 0x00FFC040u;
/// `PRVSLY_TEST_TTR_OVER_PAGE` without its enable bit 15: `0x04004000`, which matches nothing.
constexpr std::uint32_t kTtrNotEnabled = 0x04004000u;

/// The TTRs a fetch's match is compared under: both disabled; ITT0 alone over the test's page, over the supervisor's
/// low 256 MB, and ITT1 alone for the user, write protected and uncached; ITT0 in copyback mode inside ITT1 over
/// everything uncached, so ITT0 answers where both match; and an ITT0 that is not enabled beside ITT1 elsewhere.
constexpr std::array<TtrPair, 6> kTtrCases{{
    {.itt0 = 0, .itt1 = 0},
    {.itt0 = PRVSLY_TEST_TTR_OVER_PAGE, .itt1 = 0},
    {.itt0 = kTtrSupervisorLow, .itt1 = 0},
    {.itt0 = 0, .itt1 = kTtrUserProtectedUncached},
    {.itt0 = kTtrCopybackMiddle, .itt1 = kTtrUncachedEverywhere},
    {.itt0 = kTtrNotEnabled, .itt1 = PRVSLY_TEST_TTR_ELSEWHERE},
}};

/// The two kinds of access, the user's and the supervisor's.
constexpr std::array<bool, 2> kKinds{false, true};

/**
 * @brief How many addresses, one in each region for each kind of access, a fetch matches otherwise than the registers
 *        give it.
 * @return The count, `0` where every match and every cache mode agree.
 */
unsigned Disagreements() {
  unsigned count = 0;
  for (std::uint32_t region = 0; region < kRegions; ++region) {
    const std::uint32_t addr = (region << kRegionShift) | kInsideRegion;
    for (const bool super : kKinds) {
      const PrvslyTestTtrMatch fetch = prvsly_test_fetch_match(addr, super);
      const PrvslyTestTtrMatch registers = prvsly_test_register_match(addr, super);
      if (fetch.match != registers.match || fetch.cache_state != registers.cache_state) {
        ++count;
      }
    }
  }
  return count;
}

/** @brief After a MOVEC to ITT0 and ITT1, a fetch matches every region as the registers give it. */
void TestMovecWrites() {
  constexpr const char *kName = "TTRs written by MOVEC";
  prvsly_test_mmu_start();
  unsigned disagreements = 0;
  for (const TtrPair &pair : kTtrCases) {
    prvsly_test_set_itt(PRVSLY_TEST_ITT0, pair.itt0);
    prvsly_test_set_itt(PRVSLY_TEST_ITT1, pair.itt1);
    disagreements += Disagreements();
  }
  Check(disagreements == 0, kName, "a fetch matches every region, match and cache mode, as the registers give it");
}

/** @brief After the debugger writes ITT0 and ITT1, a fetch matches every region as the registers give it. */
void TestDebuggerWrites() {
  constexpr const char *kName = "TTRs written by the debugger";
  prvsly_test_mmu_start();
  unsigned disagreements = 0;
  for (const TtrPair &pair : kTtrCases) {
    prvsly_test_debugger_set_itt(PRVSLY_TEST_ITT0, pair.itt0);
    prvsly_test_debugger_set_itt(PRVSLY_TEST_ITT1, pair.itt1);
    disagreements += Disagreements();
  }
  Check(disagreements == 0, kName, "a fetch matches every region, match and cache mode, as the registers give it");
}

/** @brief A fetch follows a TTR set over its page and moved away again, word and long word alike. */
void TestFetchFollowsTtr() {
  constexpr const char *kName = "a fetch under a changing TTR";
  prvsly_test_mmu_start();
  const std::uint16_t translated = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE);
  prvsly_test_set_itt(PRVSLY_TEST_ITT0, PRVSLY_TEST_TTR_OVER_PAGE);
  const std::uint16_t transparent = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE + kWordBytes);
  const std::uint32_t transparent_long = prvsly_test_fetch_long(PRVSLY_TEST_LOGICAL_PAGE + 2 * kWordBytes);
  Check(translated == PRVSLY_TEST_TRANSLATED_WORD && transparent == PRVSLY_TEST_TRANSPARENT_WORD &&
            transparent_long == LongOf(PRVSLY_TEST_TRANSPARENT_WORD),
        kName, "a fetch after the TTR was set over the page reads it untranslated");
  prvsly_test_set_itt(PRVSLY_TEST_ITT0, PRVSLY_TEST_TTR_ELSEWHERE);
  Check(prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE) == PRVSLY_TEST_TRANSLATED_WORD &&
            prvsly_test_fetch_long(PRVSLY_TEST_LOGICAL_PAGE) == LongOf(PRVSLY_TEST_TRANSLATED_WORD),
        kName, "and translated again once the TTR covers another region");
  prvsly_test_debugger_set_itt(PRVSLY_TEST_ITT1, PRVSLY_TEST_TTR_OVER_PAGE);
  Check(prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE) == PRVSLY_TEST_TRANSPARENT_WORD, kName,
        "and untranslated once the debugger sets ITT1 over the page");
}

}  // namespace

int main() {
  TestMovecWrites();
  TestDebuggerWrites();
  TestFetchFollowsTtr();
  return prvsly::test::Finish();
}
