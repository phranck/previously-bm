/**
 * @file row_marks.hpp
 * @brief Which rows of a picture were stored into since they were last read,
 *        where one core stores into the picture's memory and another reads
 *        it.
 *
 * A picture that is read once a frame to be shown costs its reader nothing
 * while nobody stores into it, if every store leaves a mark on the row it
 * went to: the reader then reads only the marked rows, and a picture without
 * a mark is as it was. The NeXTdimension's video memory is read this way
 * (`emulator/previous/screen/dimension_rows.hpp`).
 *
 * No store is lost. Whoever stores into a row calls `Set()` after the store,
 * which is a release store of the row's mark, and the reader calls `Take()`
 * before it reads the row, which is an acquire exchange of the mark. So for
 * every store one of two things holds. Either the reader's `Take()` reads
 * the mark that store's `Set()` wrote: then the release and the acquire order
 * the store before the reader's read of the row, which follows its `Take()`,
 * and the read has the store. Or the `Take()` comes before that `Set()`: then
 * the mark is set after the `Take()`, the next `Take()` finds it, and the row
 * is read again. What a reader can get is a row with some of a moment's
 * stores and not the others, a tear, and only until it reads the row again.
 * For the same reason `Set()` stores its mark even when the mark is already
 * set: a `Take()` between a look and a skipped store would clear the mark
 * the store relies on.
 *
 * Nothing here waits or allocates, and a mark is one byte. Pure, the host
 * tests (`scripts/build/host_tests.mk`) cover it: `row_marks_test.cpp` on one
 * thread and `row_marks_threads_test.cpp` with a storing and a reading
 * thread under ThreadSanitizer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_ROW_MARKS_HPP_
#define PRVSLY_CORE_PICTURE_ROW_MARKS_HPP_

#include <array>
#include <atomic>
#include <cstddef>

namespace prvsly {

/**
 * @brief A mark for each row of a picture: stored into since it was last
 *        read, or not.
 * @tparam Rows The picture's rows, from `1` up. A row from `Rows` up is no
 *         row: it is never marked.
 */
template <std::size_t Rows>
class RowMarks {
public:
  /**
   * @brief Marks a row as stored into; the storing core, after its store.
   * @param row The row the store went to, from `0`; one from `Rows` up marks
   *        nothing.
   */
  void Set(std::size_t row) {
    if (row < Rows) {
      m_Marks.at(row).store(true, std::memory_order_release);
    }
  }

  /**
   * @brief Whether a row was stored into since it was last taken, which it
   *        no longer is afterwards; the reading core, before it reads the
   *        row.
   *
   * A mark that is being set while this looks is either taken now or left
   * for the next call.
   *
   * @param row The row, from `0`.
   * @return `true` if it was marked, and the caller then reads the row;
   *         `false` if not, and for a row from `Rows` up.
   */
  [[nodiscard]] bool Take(std::size_t row) {
    if (row >= Rows) {
      return false;
    }
    std::atomic<bool> &mark = m_Marks.at(row);
    // The plain look first keeps an unmarked row, which is nearly every row
    // of nearly every frame, from being written to. A mark it misses is
    // still set for the next call.
    return mark.load(std::memory_order_relaxed) && mark.exchange(false, std::memory_order_acquire);
  }

private:
  /// Each row's mark: `true` once stored into, `false` once taken; all
  /// `false` at the start.
  std::array<std::atomic<bool>, Rows> m_Marks{};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_ROW_MARKS_HPP_
