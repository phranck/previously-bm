/**
 * @file seqlock_threads_test.cpp
 * @brief Tests a seqlock (`core/concurrency/seqlock.hpp`) with one publishing
 *        thread and two reading threads.
 *
 * The publisher publishes a thousand numbered records in a row,
 * without a pause between them, while both readers read the latest over and
 * over. Every word of a record is worked out from its number, so a record put
 * together from two publications shows. Built with ThreadSanitizer, which
 * reports any data race between the three.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/seqlock.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <thread>

namespace {

/// The records the publisher publishes, numbered from `1`: `1000`. A reader
/// that copies the bytes without comparing the counts reads at least 931 torn
/// records among them in each of ten runs under ThreadSanitizer, so more
/// records only cost time.
constexpr std::uint64_t kRecords = 1000;
/// The reading threads: `2`.
constexpr std::size_t kReaders = 2;
/// The words a record carries besides its number: `32`, so a record takes
/// long enough to copy for a torn one to be likely.
constexpr std::size_t kWords = 32;
/// What a word mixes its index with: `0x9E3779B97F4A7C15`, any odd value, so
/// two numbers' records differ in every word.
constexpr std::uint64_t kIndexMix = 0x9E3779B97F4A7C15U;

/** @brief A numbered record. */
struct Record {
  /// Its number, from `1` to `kRecords`; `0` by default.
  std::uint64_t number = 0;
  /// Each word worked out from the number and the word's index (`RecordOf()`);
  /// all `0` by default.
  std::array<std::uint64_t, kWords> words{};
};

/**
 * @brief The record of a number.
 * @param number The number, from `1` to `kRecords`.
 * @return The record, each word the number plus its index times `kIndexMix`.
 */
Record RecordOf(std::uint64_t number) {
  Record record{.number = number};
  for (std::size_t index = 0; index < kWords; ++index) {
    record.words.at(index) = number + (static_cast<std::uint64_t>(index) * kIndexMix);
  }
  return record;
}

/** @brief What one reader found. */
struct Findings {
  /// Whether every record it read was whole; `true` until one was not.
  bool every_record_whole = true;
  /// Whether no record it read came before the one it read last; `true`
  /// until one did.
  bool never_back = true;
  /// The records it read; `0` at the start.
  std::uint64_t reads = 0;
};

}  // namespace

/**
 * @brief Publishes on one thread and reads on two others, and checks every
 *        record read.
 * @return The check framework's result.
 */
int main() {
  prvsly::Seqlock<Record> seqlock;
  std::atomic<std::size_t> reading{0};
  std::atomic<bool> done{false};
  std::array<Findings, kReaders> findings{};
  std::array<std::thread, kReaders> readers;
  for (std::size_t reader = 0; reader < kReaders; ++reader) {
    readers.at(reader) = std::thread([&seqlock, &reading, &done, &found = findings.at(reader)] {
      std::uint64_t last = 0;
      reading.fetch_add(1, std::memory_order_release);
      // Once more after the last publication, so even a thread that started late reads one.
      bool published = false;
      do {
        published = done.load(std::memory_order_acquire);
        const std::optional<Record> latest = seqlock.Read();
        if (!latest) {
          continue;
        }
        found.every_record_whole = found.every_record_whole && latest->words == RecordOf(latest->number).words;
        found.never_back = found.never_back && latest->number >= last;
        last = latest->number;
        ++found.reads;
      } while (!published);
    });
  }
  // The publications begin once both readers read, so the three overlap.
  while (reading.load(std::memory_order_acquire) < kReaders) {
  }
  for (std::uint64_t number = 1; number <= kRecords; ++number) {
    seqlock.Publish(RecordOf(number));
  }
  done.store(true, std::memory_order_release);
  for (std::thread &reader : readers) {
    reader.join();
  }
  bool every_record_whole = true;
  bool never_back = true;
  bool every_reader_read = true;
  for (const Findings &found : findings) {
    every_record_whole = every_record_whole && found.every_record_whole;
    never_back = never_back && found.never_back;
    every_reader_read = every_reader_read && found.reads > 0;
  }
  const std::optional<Record> last = seqlock.Read();
  prvsly::test::Check(every_record_whole && never_back && every_reader_read, "seqlock threads",
                      "every record two threads read while a third published is one publication's, and none goes back");
  prvsly::test::Check(last && last->number == kRecords && last->words == RecordOf(kRecords).words, "seqlock threads",
                      "the last publication is the latest record");
  return prvsly::test::Finish();
}
