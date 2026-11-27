/**
 * @file i860_rest.hpp
 * @brief When the NeXTdimension's i860 only waits: how that is recognized,
 *        and how long the i860 then rests.
 *
 * The i860's kernel waits for work in a loop that reads a word of its memory
 * until the word is nonzero. Running that loop takes a core of the machine,
 * and it holds the m68k, which keeps step with the i860
 * (`i860_runner.hpp`), to the pace the loop is emulated at. So whoever runs
 * the i860 asks after each batch of cycles whether it only waits
 * (`OnlyWaits()`), and lets it rest while it does: no cycle runs, and the
 * cycles of its clock that pass meanwhile count as run (`Pass()`).
 *
 * The i860 only waits when a batch ends where an earlier batch ended, with
 * the same fingerprint (`NdI860::Fingerprint()`), and the i860 has had no
 * effect in between (`NdI860::Effects()`). It then goes round a loop that
 * changes nothing, and only something from outside lets it leave: a message
 * of the board, for which whoever runs the i860 ends the rest, or a word the
 * m68k writes into the board's memory, which nobody is told of. For such a
 * word a rest ends by itself after a span of the i860's clock. The i860 then
 * runs until it is found waiting again, and its next rest's span is twice as
 * long, up to the longest. Once the i860 has had an effect, the spans start
 * short again.
 *
 * Every rest starts with nothing remembered, so the i860 is found waiting
 * again only once it has come round its loop with the memory as it is then.
 * A rest that began on a loop the m68k was just about to end costs the
 * i860 its span at most.
 *
 * The thread that runs the i860 calls `OnlyWaits()` and `Begin()`. The thread
 * that grants the i860 its cycles calls `Pass()`. Either calls `End()`,
 * `Resting()` and `Rested()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_REST_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_REST_HPP_

#include "emulator/dimension/i860_fingerprint.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <numeric>

namespace prvsly::dimension {

/// The batches whose ends `I860Rest` remembers: `8`. A loop of `L` cycles
/// comes round at a batch's end every `L / gcd(L, 64)` batches of the
/// runner's 64 cycles (`kRunnerBatchCycles`), so eight ends find every loop
/// of up to eight cycles, as the kernel's of two is, and every longer one
/// for which that quotient is eight or less, such as those of 10, 12, 16,
/// 24, 32, 64, 128 and 512 cycles. A longer history finds more loops, and
/// costs one comparison more after each batch without an effect.
inline constexpr std::size_t kRestHistory = 8;

/// The span of a rest that follows an effect, in cycles: `1024`, 31
/// microseconds of the i860's clock. A shorter one lets the i860 see sooner
/// what the m68k wrote into its memory just after it began to wait, and runs
/// the waiting loop more: after each span the i860 runs two batches or more
/// to be found waiting again, which is 128 cycles for each 1024 it rests.
inline constexpr int kRestFirstSpanCycles = 1024;

/** @brief Says when an i860 only waits, and keeps its rest: the span, the cycles left of it, and all the cycles rested. */
class I860Rest {
public:
  /**
   * @brief Nothing remembered, and no rest.
   * @param longest_span The longest a rest lasts by itself, in cycles, above
   *        `0`. It is the longest the i860 is late in seeing a word the m68k
   *        wrote into its memory without a message, and a waiting i860 runs
   *        once in each such span at least.
   */
  explicit I860Rest(int longest_span) : m_LongestSpan(longest_span) {}

  /**
   * @brief After a batch: whether the i860 only waits; the i860's thread.
   *
   * A batch that follows an effect is remembered by nothing, and empties what
   * was remembered. A batch without one is compared with the ends of the
   * last `kRestHistory` such batches, and remembered where none is alike.
   *
   * @tparam FingerprintFunction A callable taking nothing and returning `I860Fingerprint`.
   * @param effects The i860's effects so far (`NdI860::Effects()`).
   * @param fingerprint Gives the i860's fingerprint now
   *        (`NdI860::Fingerprint()`); called only where no effect came since
   *        the batch before.
   * @return `true` where an earlier batch ended with this fingerprint and no
   *         effect came since; `false` otherwise.
   */
  template <typename FingerprintFunction>
  [[nodiscard]] bool OnlyWaits(std::uint64_t effects, FingerprintFunction fingerprint) {
    if (effects != m_Effects) {
      Effected(effects);
      return false;
    }
    const I860Fingerprint now = fingerprint();
    const std::uint64_t sum = std::accumulate(now.words.begin(), now.words.end(), std::uint64_t{0});
    for (std::size_t index = 0; index < m_Remembered; ++index) {
      // The sums first: an i860 that computes ends each batch with another sum, and its words are not looked at.
      if (m_Sums.at(index) == sum && m_Ends.at(index) == now) {
        return true;
      }
    }
    m_Ends.at(m_Next) = now;
    m_Sums.at(m_Next) = sum;
    m_Next = (m_Next + 1) % kRestHistory;
    m_Remembered = std::min(m_Remembered + 1, kRestHistory);
    return false;
  }

  /**
   * @brief Notes batches that each had an effect, as `OnlyWaits()` notes one; the i860's thread.
   *
   * After batches that each had an effect of its own, `OnlyWaits()` has
   * remembered nothing and holds the effects at the last one's end. Whoever
   * ran such batches in one call (`NdI860::RunBatches()`) calls this with the
   * effects at the start of the batch after them, and `OnlyWaits()` for that
   * batch alone, which leaves everything as batch by batch.
   *
   * @param effects The i860's effects at the start of the batch that follows.
   */
  void Effected(std::uint64_t effects) {
    m_Effects = effects;
    m_Remembered = 0;
    m_bEffectSinceRest = true;
  }

  /**
   * @brief Begins a rest; the i860's thread, after `OnlyWaits()` gave `true`.
   *
   * The rest's span is `kRestFirstSpanCycles` where the i860 has had an effect
   * since the last rest began, and twice the last span otherwise, neither
   * above the longest. Nothing stays remembered.
   *
   * @param owed The cycles the i860 was granted and has not run, `0` or
   *        more. The rest takes them: they count as rested, and not against
   *        the span.
   */
  void Begin(int owed) {
    int span = kRestFirstSpanCycles;
    if (!m_bEffectSinceRest) {
      // Compared before it is doubled, so that no span passes what an `int` holds.
      span = m_Span <= m_LongestSpan / 2 ? m_Span * 2 : m_LongestSpan;
    }
    m_Span = std::min(span, m_LongestSpan);
    m_bEffectSinceRest = false;
    m_Remembered = 0;
    m_Next = 0;
    m_Left.store(m_Span);
    m_Rested.fetch_add(static_cast<std::uint64_t>(owed), std::memory_order_relaxed);
    m_bResting.store(true);
  }

  /**
   * @brief Lets cycles of the i860's clock pass over the rest; the granting
   *        thread, while `Resting()`.
   * @param cycles The cycles, `0` or more, which count as rested.
   * @return `true` once the rest's span has passed, and the rest is to end;
   *         `false` while cycles of it are left.
   */
  [[nodiscard]] bool Pass(int cycles) {
    m_Rested.fetch_add(static_cast<std::uint64_t>(cycles), std::memory_order_relaxed);
    return m_Left.fetch_sub(cycles) <= cycles;
  }

  /** @brief Ends the rest, if there is one; either thread. */
  void End() { m_bResting.store(false); }

  /** @brief Whether the i860 rests; either thread. @return `true` from `Begin()` until `End()`. */
  [[nodiscard]] bool Resting() const { return m_bResting.load(); }

  /**
   * @brief The cycles of its clock the i860 has rested; any thread.
   * @return Them since construction, from `0` up: what every rest took over
   *         and what passed over it.
   */
  [[nodiscard]] std::uint64_t Rested() const { return m_Rested.load(std::memory_order_relaxed); }

  /** @brief Ends the rest and forgets every batch and the last span, as before the first batch; while the i860 runs nowhere. The cycles rested stay counted. */
  void Forget() {
    m_bResting.store(false);
    m_Remembered = 0;
    m_Next = 0;
    m_bEffectSinceRest = true;
  }

private:
  int m_LongestSpan;                                 ///< The longest span of a rest, in cycles, from the constructor.
  std::uint64_t m_Effects = 0;                       ///< The effects at the last batch's end; `0` before the first.
  std::array<I860Fingerprint, kRestHistory> m_Ends{};  ///< The fingerprints remembered, the first `m_Remembered` of them, in no order that matters.
  std::array<std::uint64_t, kRestHistory> m_Sums{};  ///< The sum of each remembered fingerprint's words, which tells two fingerprints apart without their words in nearly every case; two with one sum are compared word for word.
  std::size_t m_Remembered = 0;                      ///< How many fingerprints are remembered, from `0` to `kRestHistory`; `0` at the start.
  std::size_t m_Next = 0;                            ///< Where the next fingerprint goes in `m_Ends`, replacing the oldest once all are taken; `0` at the start.
  bool m_bEffectSinceRest = true;                    ///< Whether the i860 has had an effect since the last rest began; `true` before the first rest, whose span is then the first.
  int m_Span = 0;                                    ///< The last rest's span, in cycles; `0` before the first rest.
  std::atomic<int> m_Left{0};                        ///< The cycles left of the rest's span; `Begin()` sets it and `Pass()` counts it down, to `0` or below at the end.
  std::atomic<bool> m_bResting{false};               ///< Whether the i860 rests; `false` at the start.
  std::atomic<std::uint64_t> m_Rested{0};            ///< The cycles rested since construction; `0` at the start.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_REST_HPP_
