/**
 * @file mouse_sums_threads_test.cpp
 * @brief Tests a mouse's sums (`core/input/mouse_sums.hpp`) with one thread
 *        adding, as the USB interrupt or the test route, and one taking, as
 *        the emulator.
 *
 * The adding thread adds a hundred thousand moves, each one count right and
 * two up, while the taking thread takes over and over. Every move has to be
 * taken once: the takes add up to all of them. Built with ThreadSanitizer,
 * which reports any data race between the two.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/mouse_sums.hpp"
#include "core/testing/check.hpp"

#include <atomic>
#include <thread>

namespace {

/// The moves the adding thread adds: `100000`.
constexpr int kMoves = 100000;
/// How far each move goes right: `1`.
constexpr int kRightPerMove = 1;
/// How far each move goes down: `-2`, two up.
constexpr int kDownPerMove = -2;

}  // namespace

/**
 * @brief Adds on one thread and takes on another, and checks that the takes
 *        add up to every move.
 * @return The check framework's result.
 */
int main() {
  input::MouseSums sums;
  std::atomic<bool> added{false};
  long taken_dx = 0;
  long taken_dy = 0;
  bool every_buttons_known = true;
  std::thread emulator([&sums, &added, &taken_dx, &taken_dy, &every_buttons_known] {
    // Once more after the last add, so the take after it finds the rest.
    bool done = false;
    do {
      done = added.load(std::memory_order_acquire);
      const input::MouseMotion motion = sums.Take();
      taken_dx += motion.dx;
      taken_dy += motion.dy;
      every_buttons_known = every_buttons_known && (motion.buttons & ~input::kMouseButtons) == 0;
    } while (!done);
  });
  for (int move = 0; move < kMoves; ++move) {
    sums.Add({.dx = kRightPerMove, .dy = kDownPerMove, .buttons = static_cast<unsigned>(move) & input::kMouseButtons});
  }
  added.store(true, std::memory_order_release);
  emulator.join();
  prvsly::test::Check(taken_dx == static_cast<long>(kMoves) * kRightPerMove && taken_dy == static_cast<long>(kMoves) * kDownPerMove &&
                          every_buttons_known,
                      "mouse sums threads", "100000 moves added on one thread are taken on another, each once");
  return prvsly::test::Finish();
}
