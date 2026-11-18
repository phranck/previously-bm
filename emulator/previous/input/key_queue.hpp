/**
 * @file key_queue.hpp
 * @brief Keys waiting to go to the NeXT, given to it one at a time.
 *
 * The NeXT's own keyboard (Previous's `kms.c`) holds one event until the
 * NeXT reads it, and the next one replaces it: two given in the same tick
 * of the emulator's 200 a second (a key let go just as the next is
 * pressed, when typing fast) would lose the first, and a key would stay
 * down. So the NeXT gets one a tick, and the rest wait here. Apple's ADB
 * keyboard on the Turbos (`adb.c`) holds `16` (`ADB_KBD_EVENTS`) and drops
 * what comes after, which a burst at that rate overruns, so it gets one
 * every third tick, still far faster than anyone types.
 *
 * The emulator keeps one queue (`NextInput::queue` in `input_calls.cpp`).
 * Pure, so `input_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_QUEUE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_QUEUE_HPP_

#include "core/input/held_keys.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly {

/** @brief Keys waiting for the NeXT. */
class KeyQueue {
public:
  /// The keys that wait at most: `64`. At one key a tick that is 0.32 s of
  /// the NeXT's time on its own keyboard, and 0.96 s on Apple's. `Fill()`
  /// takes no more from the machine's keyboards than fit, so the rest wait
  /// there; `Push()` drops a key that finds no place, and `PushAll()` drops
  /// all of its keys then.
  static constexpr std::size_t kCapacity = 64;
  /// The ticks from one key to the next for Apple's ADB keyboard: `3`, so it
  /// gets a key every 15 ms of the NeXT's time. The NeXT's own keyboard gets
  /// one every tick.
  static constexpr unsigned kAdbTicks = 3;

  /**
   * @brief Queues a key.
   * @param change The key, any usage, and whether it was pressed; dropped
   *        if `kCapacity` keys wait already.
   */
  void Push(input::KeyChange change);

  /**
   * @brief Queues several keys, all of them or none.
   *
   * A key tapped goes in so, its press and its release, and never stays
   * down for want of a place for its release.
   *
   * @param changes The keys, in order; none to `kCapacity` of them.
   * @return `true` once all of them wait; `false` if they don't all fit, and
   *         then none is queued.
   */
  bool PushAll(std::span<const input::KeyChange> changes);

  /**
   * @brief Takes keys from a source while there is a place for them.
   *
   * A key the queue would drop is left in the source, where it waits for
   * the next call. The Pi's USB keyboards' queue keeps a place there for the
   * release of every key it passed on pressed (`input::KeyChangeQueue` in
   * `core/input/key_change_queue.hpp`), so such a release is lost neither
   * there nor here.
   *
   * @tparam Read Callable as `read()`, giving a `std::optional` of
   *         `input::KeyChange`.
   * @param read The source: it gives the next key, or `std::nullopt` once
   *        none waits, and is not called again then. It is called only while
   *        a place is free.
   */
  template <typename Read>
  void Fill(Read read) {
    while (m_nCount < kCapacity) {
      const std::optional<input::KeyChange> change = read();
      if (!change) {
        return;
      }
      Push(*change);
    }
  }

  /** @brief Forgets the keys waiting; the ADB keyboard's wait stays. */
  void Clear();

  /**
   * @brief The key the NeXT gets this tick, called once a tick.
   * @param adb `true` if the NeXT's keyboard is Apple's ADB keyboard, which
   *        then waits `kAdbTicks` less one ticks after each key; `false`
   *        for the NeXT's own, which waits none.
   * @return The oldest key waiting, or `std::nullopt` when none waits or an
   *         ADB keyboard's turn hasn't come.
   */
  std::optional<input::KeyChange> Next(bool adb);

private:
  /// The keys, a ring of `kCapacity` places from `m_nFirst`; each place holds
  /// `input::KeyChange`'s default at the start.
  std::array<input::KeyChange, kCapacity> m_Keys{};
  /// The first key waiting, from `0` to `kCapacity` less one; `0` at the
  /// start and after `Clear()`.
  std::size_t m_nFirst = 0;
  /// How many wait, from `0` to `kCapacity`; `0` at the start and after
  /// `Clear()`.
  std::size_t m_nCount = 0;
  /// The ticks an ADB keyboard waits yet, from `0` to `kAdbTicks` less one;
  /// `0` at the start. Each key given sets it to `kAdbTicks` less one, on
  /// either keyboard.
  unsigned m_nAdbWait = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_QUEUE_HPP_
