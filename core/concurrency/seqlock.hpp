/**
 * @file seqlock.hpp
 * @brief A record one core publishes whole and other cores read whole,
 *        without a lock and without the publisher ever waiting.
 *
 * The emulator publishes its speed reading each tick (`PublishSpeed()` in
 * `emulator/previous/machine/state.hpp`), and the admin reads the latest on
 * its own core. A `Seqlock` keeps the record's bytes as atomics of their own,
 * so no read of one races its write, and counts its publications around them.
 * A reader reads the count before and after the bytes, and only the same even
 * count both times means that every byte it read comes from one publication.
 *
 * Each byte is stored with release after the count turned odd, and loaded
 * with acquire before the count is read the second time (SEI CERT CON02-C).
 * So a reader that finds any byte of a publication under way also finds that
 * publication's odd count, or a later one, in its second read, and a reader
 * whose first read finds a publication's even end finds that publication's
 * bytes, or later ones.
 *
 * One core publishes: a second publisher would share the count. Any number of
 * cores read, and none of them writes, so a reader never holds the publisher
 * up.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_SEQLOCK_HPP_
#define PRVSLY_CORE_CONCURRENCY_SEQLOCK_HPP_

#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>

namespace prvsly {

/**
 * @brief The latest of a record one core publishes, read whole on any core.
 * @tparam Record What is published, copied byte for byte: trivially copyable,
 *         such as a struct of numbers, enumerators, `std::array`s and
 *         `std::optional`s of them.
 */
template <typename Record>
class Seqlock {
  static_assert(std::is_trivially_copyable_v<Record>, "a seqlock copies its record byte for byte");

public:
  /// How often `Read()` reads before it gives up: `64` times. A publication
  /// is one store per byte of the record, so a read that overlaps one finds
  /// the next whole; only a publisher that stopped in the middle of a
  /// publication makes every one of them overlap it.
  static constexpr int kReadAttempts = 64;

  /**
   * @brief Publishes a record as the latest: the publishing core only.
   * @param record The record, which every `Read()` from now on gives until
   *        the next publication.
   */
  void Publish(const Record &record) {
    const auto bytes = std::bit_cast<Bytes>(record);
    const std::uint64_t writing = m_nSequence.load(std::memory_order_relaxed) + 1;
    m_nSequence.store(writing, std::memory_order_relaxed);
    for (std::size_t index = 0; index < sizeof(Record); ++index) {
      m_Bytes.at(index).store(bytes.at(index), std::memory_order_release);
    }
    m_nSequence.store(writing + 1, std::memory_order_release);
  }

  /**
   * @brief The latest record `Publish()` published: any core.
   * @return The record, every byte of it from one publication; none before
   *         the first publication, and none where `kReadAttempts` reads in a
   *         row each overlapped a publication, which happens only where the
   *         publisher stopped in the middle of one.
   */
  [[nodiscard]] std::optional<Record> Read() const {
    for (int attempt = 0; attempt < kReadAttempts; ++attempt) {
      const std::uint64_t before = m_nSequence.load(std::memory_order_acquire);
      Bytes bytes{};
      for (std::size_t index = 0; index < sizeof(Record); ++index) {
        bytes.at(index) = m_Bytes.at(index).load(std::memory_order_acquire);
      }
      const std::uint64_t after = m_nSequence.load(std::memory_order_relaxed);
      if (before != after || before % kStepsPerPublication != 0) {
        continue;
      }
      if (before == kNeverPublished) {
        return std::nullopt;
      }
      return std::bit_cast<Record>(bytes);
    }
    return std::nullopt;
  }

private:
  /// The record's bytes, as `std::bit_cast` gives them and takes them back.
  using Bytes = std::array<unsigned char, sizeof(Record)>;

  /// How often the count moves in one publication: `2`, once as it begins
  /// and once as it ends, so the count is odd while one is under way and
  /// divides by this otherwise.
  static constexpr std::uint64_t kStepsPerPublication = 2;
  /// The count before the first publication: `0`, which `Read()` reads as no
  /// record.
  static constexpr std::uint64_t kNeverPublished = 0;

  /// The publications' count: `kNeverPublished` at the start, one more as a
  /// publication begins and one more as it ends, so odd while one is under
  /// way. It does not wrap in a machine's life, even at a million
  /// publications a second.
  std::atomic<std::uint64_t> m_nSequence{kNeverPublished};
  /// The latest record's bytes, each an atomic of its own; all `0` at the
  /// start, which `Read()` never gives, since no publication has been made.
  std::array<std::atomic<unsigned char>, sizeof(Record)> m_Bytes{};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_SEQLOCK_HPP_
