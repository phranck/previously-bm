/**
 * @file handoff.hpp
 * @brief Something one core puts in and swaps, and one other core uses,
 *        given up only once the user has left it.
 *
 * Core 0 starts and stops the Pi's sound outputs as USB sound devices come
 * and go, while core 1 writes to the one playing (`Pi4Sound` in
 * `boards/raspberry-pi/sound/sound_output.hpp`). A `Handoff` holds the
 * pointer core 1 uses. Core 1 reaches it through a `Handoff::Use`, which
 * counts twice, once as it starts and once as it ends, so the count is odd
 * while core 1 is inside one. Core 0 puts a new pointer in with `Publish()`,
 * and gives the old one up once `Left()` says core 1 has left every use that
 * could have found it.
 *
 * The start of a use and core 0's swap are sequentially consistent atomics,
 * so they fall in one order that both cores see (SEI CERT CON02-C). A use
 * that starts after the swap in that order finds the new pointer. A use that
 * starts before it has made the count odd, which `Publish()` reads, and
 * `Left()` waits for the count to move on. The end of a use releases what it
 * did with the old one to core 0's acquire in `Left()`, so whatever core 0
 * does to the old one afterwards comes after it.
 *
 * One core uses it and one other core swaps it: a second user would share
 * the count, and a second swapper the pointer. Core 1's uses never wait, and
 * core 0 waits only while one of them lasts.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_HANDOFF_HPP_
#define PRVSLY_CORE_CONCURRENCY_HANDOFF_HPP_

#include <atomic>

namespace prvsly {

/**
 * @brief A pointer that one core swaps and one other core uses.
 * @tparam Thing What it points at. The swapping core owns it; the handoff
 *         only points at it.
 */
template <typename Thing>
class Handoff {
public:
  /**
   * @brief One use of what is in: the user core only.
   *
   * What `Get()` gives stays alive until the use ends, whatever core 0 puts
   * in meanwhile.
   */
  class Use {
  public:
    /**
     * @brief Starts a use and finds what is in.
     * @param handoff The handoff, which outlives the use.
     */
    explicit Use(Handoff &handoff) : m_pHandoff(&handoff), m_pThing(handoff.Enter()) {}

    /** @brief Ends the use, after which core 0 may give up what it found. */
    ~Use() { m_pHandoff->Leave(); }

    Use(const Use &) = delete;
    Use &operator=(const Use &) = delete;
    Use(Use &&) = delete;
    Use &operator=(Use &&) = delete;

    /**
     * @brief What the use found.
     * @return What was in as the use started; `nullptr` if nothing was.
     */
    [[nodiscard]] Thing *Get() const { return m_pThing; }

  private:
    /// The handoff it counts in, from the constructor; `nullptr` only
    /// before the constructor sets it.
    Handoff *m_pHandoff = nullptr;
    /// What it found as it started; `nullptr` if nothing was in.
    Thing *m_pThing = nullptr;
  };

  /** @brief What `Publish()` took out, and when the user had last started. */
  struct Swap {
    /// What was in before, which the swapping core gives up once `Left()`
    /// says so; `nullptr` if nothing was, the default.
    Thing *given_up = nullptr;
    /// The count of uses' starts and ends as the swap was made, any value;
    /// `0` by default. Odd while a use lasted then.
    unsigned uses = 0;
  };

  /**
   * @brief Puts something in for the next use: the swapping core only.
   * @param thing What the next use finds; `nullptr` for nothing.
   * @return What was in before, and the count `Left()` needs.
   */
  [[nodiscard]] Swap Publish(Thing *thing) {
    Thing *given_up = m_pThing.exchange(thing, std::memory_order_seq_cst);
    return {.given_up = given_up, .uses = m_nUses.load(std::memory_order_seq_cst)};
  }

  /**
   * @brief Whether the user core has left what a swap took out.
   * @param swap What `Publish()` returned.
   * @return `true` once no use that started before the swap lasts, after
   *         which the swapping core may give up `swap.given_up`; `false`
   *         while one does.
   */
  [[nodiscard]] bool Left(const Swap &swap) const {
    return swap.uses % kCountsPerUse == 0 || m_nUses.load(std::memory_order_acquire) != swap.uses;
  }

  /**
   * @brief Waits until the user core has left what a swap took out: the
   *        swapping core only.
   *
   * It spins, and asks `expired` after each look whether to give up. A use
   * lasts one call of the user's, which never waits, so a wait that runs out
   * means the user core is stuck inside a use. Then the swapping core must not
   * give up what the use may still hold.
   *
   * @tparam Expired A callable returning `bool`: `true` once the wait has run
   *         out.
   * @param swap What `Publish()` returned.
   * @param expired Asked after each look that finds a use lasting.
   * @return `true` once the user core has left what the swap took out;
   *         `false` if `expired` said the wait had run out first.
   */
  template <typename Expired>
  [[nodiscard]] bool AwaitLeft(const Swap &swap, Expired expired) const {
    while (!Left(swap)) {
      if (expired()) {
        return false;
      }
    }
    return true;
  }

private:
  /// How often a use moves the count: `2`, once as it starts and once as it
  /// ends, so a count that divides by it means no use lasts.
  static constexpr unsigned kCountsPerUse = 2;

  /**
   * @brief Counts a use's start, then finds what is in: in this order, so a
   *        swap that the use's find misses has seen the count odd.
   * @return What is in; `nullptr` if nothing is.
   */
  Thing *Enter() {
    m_nUses.fetch_add(1, std::memory_order_seq_cst);
    return m_pThing.load(std::memory_order_seq_cst);
  }

  /** @brief Counts a use's end, releasing what it did to core 0's `Left()`. */
  void Leave() { m_nUses.fetch_add(1, std::memory_order_release); }

  /// What a use finds; `nullptr`, nothing, at the start.
  std::atomic<Thing *> m_pThing{nullptr};
  /// The uses' starts and ends, counted; odd while a use lasts. `0` at the
  /// start; it wraps, which leaves its evenness as it is.
  std::atomic<unsigned> m_nUses{0};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_HANDOFF_HPP_
