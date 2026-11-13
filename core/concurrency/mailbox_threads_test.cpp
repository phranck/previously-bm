/**
 * @file mailbox_threads_test.cpp
 * @brief Tests the box of one request at a time (`core/concurrency/mailbox.hpp`)
 *        with two posting threads and one taking thread.
 *
 * Each poster posts ten thousand numbered letters, one after another, and
 * posts a letter again until the box takes it. The taker takes whatever
 * comes. Every word of a letter is worked out from its poster and number, so
 * a letter written by two posters, or read while it was written, shows. Built
 * with ThreadSanitizer, which reports any data race between the three.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/mailbox.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>

namespace {

/// The letters each poster posts, numbered from `0`: `10000`.
constexpr std::uint32_t kLetters = 10000;
/// The posting threads: `2`.
constexpr std::size_t kPosters = 2;
/// The words a letter carries besides its poster and number: `64`, so a
/// letter takes long enough to copy for a torn one to be likely.
constexpr std::size_t kWords = 64;
/// What a word mixes its poster with: `0x9E3779B9`, any odd value, so two
/// posters' letters of one number differ in every word.
constexpr std::uint32_t kPosterMix = 0x9E3779B9U;

/** @brief A numbered letter from one poster. */
struct Letter {
  /// Its poster, from `0` to `kPosters` less one; `0` by default.
  std::uint32_t poster = 0;
  /// Its number, from `0` to `kLetters` less one; `0` by default.
  std::uint32_t number = 0;
  /// Each word worked out from the poster, the number and the word's index
  /// (`LetterOf()`); all `0` by default.
  std::array<std::uint32_t, kWords> words{};
};

/**
 * @brief The letter a poster posts as its number.
 * @param poster The poster, from `0` to `kPosters` less one.
 * @param number The letter's number, from `0` to `kLetters` less one.
 * @return The letter, each word its number plus its index, mixed with the
 *         poster times `kPosterMix`.
 */
Letter LetterOf(std::uint32_t poster, std::uint32_t number) {
  Letter letter{.poster = poster, .number = number};
  for (std::size_t index = 0; index < kWords; ++index) {
    letter.words.at(index) = (number + static_cast<std::uint32_t>(index)) ^ (poster * kPosterMix);
  }
  return letter;
}

/**
 * @brief Whether a letter is whole: the one its poster posts as its number.
 * @param letter The letter taken.
 * @return `true` where its poster is known and every word is `LetterOf()`'s.
 */
bool Whole(const Letter &letter) {
  return letter.poster < kPosters && letter.number < kLetters && letter.words == LetterOf(letter.poster, letter.number).words;
}

}  // namespace

/**
 * @brief Posts on two threads and takes on a third, and checks every letter
 *        taken.
 * @return The check framework's result.
 */
int main() {
  prvsly::Mailbox<Letter> box;
  bool every_letter_whole = true;
  bool every_poster_in_order = true;
  std::thread taker([&box, &every_letter_whole, &every_poster_in_order] {
    std::array<std::uint32_t, kPosters> next{};
    std::uint32_t taken = 0;
    while (taken < kPosters * kLetters) {
      const std::optional<Letter> letter = box.Take();
      if (!letter) {
        continue;
      }
      ++taken;
      every_letter_whole = every_letter_whole && Whole(*letter);
      if (letter->poster < kPosters) {
        every_poster_in_order = every_poster_in_order && letter->number == next.at(letter->poster);
        ++next.at(letter->poster);
      }
    }
  });
  std::array<std::thread, kPosters> posters;
  for (std::uint32_t poster = 0; poster < kPosters; ++poster) {
    posters.at(poster) = std::thread([&box, poster] {
      for (std::uint32_t number = 0; number < kLetters; ++number) {
        const Letter letter = LetterOf(poster, number);
        while (!box.Post(letter)) {
        }
      }
    });
  }
  for (std::thread &poster : posters) {
    poster.join();
  }
  taker.join();
  prvsly::test::Check(every_letter_whole && every_poster_in_order && !box.Holds(), "mailbox threads",
                      "20000 letters from two posters taken across threads, each whole and in its poster's order");
  return prvsly::test::Finish();
}
