/**
 * @file mmu_fetch_test.cpp
 * @brief The 68040's instruction fetch takes the page of the last fetch from
 *        its page cache before it matches the transparent translation
 *        registers, and a TTR that comes to cover that page is matched by the
 *        next fetch (`patches/previous/mmu_page_caches_first.diff`).
 *
 * The MMU is Previous's own, patched as the build patches it, with the
 * stand-ins of `mmu_fetch_test_stubs.c` (`mmu_fetch_test.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "emulator/previous/machine/mmu_fetch_test.h"

#include <cstdint>

namespace {

using prvsly::test::Check;

/// The bytes from one word of an instruction to the next: `2`.
constexpr std::uint32_t kWordBytes = 2;
/// The bits of a word: `16`.
constexpr unsigned kWordBits = 16;
/// The long word a fetch reads where both of its words are `word`.
constexpr std::uint32_t LongOf(std::uint32_t word) { return (word << kWordBits) | word; }

/** @brief A second fetch from the page of the first takes the page cache, and matches no TTR. */
void TestCacheBeforeTtrs() {
  constexpr const char *kName = "page cache before the TTRs";
  prvsly_test_mmu_start();
  prvsly_test_set_itt(PRVSLY_TEST_ITT1, PRVSLY_TEST_TTR_ELSEWHERE);
  const std::uint16_t first = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE);
  Check(first == PRVSLY_TEST_TRANSLATED_WORD && prvsly_test_ttr_matches() == 1, kName,
        "the first fetch from a page matches the TTRs once and reads the translated page");
  const std::uint16_t second = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE + kWordBytes);
  const std::uint32_t long_word = prvsly_test_fetch_long(PRVSLY_TEST_LOGICAL_PAGE + 2 * kWordBytes);
  Check(second == PRVSLY_TEST_TRANSLATED_WORD && long_word == LongOf(PRVSLY_TEST_TRANSLATED_WORD), kName,
        "the fetches after it from the same page read the translated page");
  Check(prvsly_test_ttr_matches() == 1, kName, "and match no TTR, as the page cache answers them");
}

/** @brief A TTR set over the page in the cache is matched by the next fetch, which reads the page untranslated. */
void TestTtrOverCachedPage() {
  constexpr const char *kName = "a TTR over the cached page";
  prvsly_test_mmu_start();
  const std::uint16_t translated = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE);
  prvsly_test_set_itt(PRVSLY_TEST_ITT0, PRVSLY_TEST_TTR_OVER_PAGE);
  const std::uint16_t word = prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE);
  Check(translated == PRVSLY_TEST_TRANSLATED_WORD && word == PRVSLY_TEST_TRANSPARENT_WORD, kName,
        "a word fetched after the TTR was set comes from the page untranslated");
  prvsly_test_mmu_start();
  static_cast<void>(prvsly_test_fetch_long(PRVSLY_TEST_LOGICAL_PAGE));
  prvsly_test_set_itt(PRVSLY_TEST_ITT1, PRVSLY_TEST_TTR_OVER_PAGE);
  Check(prvsly_test_fetch_long(PRVSLY_TEST_LOGICAL_PAGE) == LongOf(PRVSLY_TEST_TRANSPARENT_WORD), kName,
        "and so does a long word, with the TTR in ITT1");
}

/** @brief The debugger's translation of a page under a write-protected TTR leaves the page cache without it. */
void TestDebuggerLeavesNoTtrPage() {
  constexpr const char *kName = "the debugger's translation";
  prvsly_test_mmu_start();
  prvsly_test_set_itt(PRVSLY_TEST_ITT0, PRVSLY_TEST_TTR_OVER_PAGE_WRITE_PROTECTED);
  const std::uint32_t physical = prvsly_test_debugger_translate(PRVSLY_TEST_LOGICAL_PAGE);
  Check(physical == PRVSLY_TEST_PHYSICAL_PAGE, kName, "translates a page under a write-protected TTR through the tables");
  Check(prvsly_test_fetch_word(PRVSLY_TEST_LOGICAL_PAGE) == PRVSLY_TEST_TRANSPARENT_WORD, kName,
        "and a fetch afterwards takes the page from the TTR");
}

}  // namespace

int main() {
  TestCacheBeforeTtrs();
  TestTtrOverCachedPage();
  TestDebuggerLeavesNoTtrPage();
  return prvsly::test::Finish();
}
