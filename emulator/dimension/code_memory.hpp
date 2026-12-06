/**
 * @file code_memory.hpp
 * @brief Memory that holds code written at run time and runs it: for the i860's translator (`i860_translator.hpp`).
 *
 * There is such memory only on AArch64, where the translator's code runs, and only where the system offers it:
 * - Circle. Every page below `_etext` is writable and executable at EL1 (`lib/translationtable64.cpp`), `SCTLR_EL1.WXN`
 *   is clear (`lib/memory64.cpp`), and `circle.ld` places every `.text*` section below `_etext`. The memory is a static
 *   buffer in the section `.text.i860_translations`, so the kernel image holds it, and one `CodeMemory` at a time owns it.
 * - macOS. The memory comes from `mmap()` with `MAP_JIT`, and `pthread_jit_write_protect_np()` lets the calling thread
 *   write it or run it, never both.
 *
 * Everywhere else, and where the system refuses, a `CodeMemory` has no memory (`Available()`), and the i860 runs on
 * the interpreter alone.
 *
 * After a write, `Written()` makes the new code visible to the instruction fetch as GCC's
 * `__aarch64_sync_cache_range()` (`libgcc/config/aarch64/sync-cache.c`) does: `dc cvau` for each data cache line unless
 * `CTR_EL0.IDC` is set, `dsb ish`, `ic ivau` for each instruction cache line unless `CTR_EL0.DIC` is set, `dsb ish`,
 * `isb`. macOS does the same in `sys_icache_invalidate()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_CODE_MEMORY_HPP_
#define PRVSLY_EMULATOR_DIMENSION_CODE_MEMORY_HPP_

#include <cstddef>
#include <cstdint>

namespace prvsly::dimension {

/// The bytes of code memory a `CodeMemory` holds: `4 MiB`, which the blocks of a NeXTSTEP start, a window dragged and
/// Boink fill in about three minutes on next500, so a full memory drops every block only that often. The kernel image
/// holds it, which leaves it far below the 48 MB `configure` allows (`prvsly_kernel_max_mb`).
inline constexpr std::size_t kCodeMemoryBytes = std::size_t{4096} * 1024U;

/** @brief Memory for code written at run time, which the calling thread either writes or runs. */
class CodeMemory {
public:
  /** @brief Takes the memory where the system offers it; `Available()` says whether it did. */
  CodeMemory();
  /** @brief Gives the memory back. */
  ~CodeMemory();
  CodeMemory(const CodeMemory &) = delete;
  CodeMemory &operator=(const CodeMemory &) = delete;
  CodeMemory(CodeMemory &&) = delete;
  CodeMemory &operator=(CodeMemory &&) = delete;

  /** @brief Whether there is memory. @return `true` where the words may be written and run; `false` everywhere else, and then `Words()` is `nullptr`. */
  [[nodiscard]] bool Available() const { return m_pWords != nullptr; }
  /** @brief The memory, as words. @return Its start, aligned to `16` bytes, or `nullptr` where there is none. */
  [[nodiscard]] std::uint32_t *Words() const { return m_pWords; }
  /** @brief How many words it holds. @return `kCodeMemoryBytes / 4` where there is memory, `0` otherwise. */
  [[nodiscard]] std::size_t Capacity() const { return m_pWords != nullptr ? kCodeMemoryBytes / sizeof(std::uint32_t) : 0; }

  /** @brief Lets the calling thread write the memory, which it may then not run until `Written()`. */
  void BeginWriting();
  /**
   * @brief Lets the calling thread run the memory again, with the words from `first` on visible to its instruction fetch.
   * @param first The first word written since `BeginWriting()`.
   * @param count How many words from there.
   */
  void Written(const std::uint32_t *first, std::size_t count);

private:
  std::uint32_t *m_pWords = nullptr;  ///< The memory, or `nullptr` where there is none; `nullptr` until the constructor takes it.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_CODE_MEMORY_HPP_
