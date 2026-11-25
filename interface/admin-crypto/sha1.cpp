/**
 * @file sha1.cpp
 * @brief SHA-1: see `sha1.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/sha1.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>

namespace prvsly::crypto {

namespace {

/// The rounds of the compression function: `80`, in four stages of `20`.
constexpr std::size_t kRounds = 80;
/// The rounds of one stage, each with its own function and constant: `20`.
constexpr std::size_t kStageRounds = 20;
/// The words of a block as FIPS 180-4 reads it: `16`, four bytes each, most significant first.
constexpr std::size_t kBlockWords = 16;
/// Bytes in a word of the message: `4`.
constexpr std::size_t kWordBytes = 4;
/// The bytes of the message's length in bits: `8`, most significant first.
constexpr std::size_t kLengthBytes = 8;
/// Where the message's length in bits goes in the last block: byte `56`.
constexpr std::size_t kLengthOffset = kSha1BlockBytes - kLengthBytes;
/// Bits in a byte: `8`.
constexpr unsigned kByteBits = 8;
/// Bits in a word: `32`.
constexpr unsigned kWordBits = 32;
/// The byte that follows the message in the padding: a one bit and zeros.
constexpr std::uint8_t kPaddingStart = 0x80;

/// The constant of each stage, FIPS 180-4 section 4.2.1: rounds `0` to `19`, `20` to `39`, `40` to `59` and `60` to `79`.
constexpr std::array<std::uint32_t, kRounds / kStageRounds> kStageConstants{0x5a827999U, 0x6ed9eba1U, 0x8f1bbcdcU, 0xca62c1d6U};

/// The stage whose function chooses between `c` and `d` by `b`: `0`.
constexpr std::size_t kStageChoose = 0;
/// The stage whose function takes the majority of `b`, `c` and `d`: `2`; stages `1` and `3` take their parity.
constexpr std::size_t kStageMajority = 2;

/// How far back in the schedule a word's four terms lie: `3`, `8`, `14` and `16` words.
constexpr std::size_t kScheduleBackNear = 3;
constexpr std::size_t kScheduleBackMiddle = 8;   ///< The second term: `8` back.
constexpr std::size_t kScheduleBackOlder = 14;   ///< The third term: `14` back.
constexpr std::size_t kScheduleBackFar = 16;     ///< The fourth term: `16` back.
/// How far a schedule word is rotated left: `1` bit.
constexpr unsigned kScheduleRotation = 1;
/// How far `a` is rotated left into the new word: `5` bits.
constexpr unsigned kRotationA = 5;
/// How far `b` is rotated left as it becomes `c`: `30` bits.
constexpr unsigned kRotationB = 30;

/// The place of `a` among the five working words, which are `a` to `e`.
constexpr std::size_t kA = 0;
constexpr std::size_t kB = 1;  ///< The place of `b`.
constexpr std::size_t kC = 2;  ///< The place of `c`.
constexpr std::size_t kD = 3;  ///< The place of `d`.
constexpr std::size_t kE = 4;  ///< The place of `e`.

/**
 * @brief A word rotated left.
 * @param word Any word.
 * @param bits From `1` to `31`.
 * @return @p word rotated left by @p bits.
 */
constexpr std::uint32_t RotateLeft(std::uint32_t word, unsigned bits) { return (word << bits) | (word >> (kWordBits - bits)); }

/**
 * @brief The function of one stage, FIPS 180-4 section 4.1.1.
 * @param stage From `0` to `3`.
 * @param working The five working words `a` to `e`; the function reads `b`, `c` and `d`.
 * @return Ch for `kStageChoose`, Maj for `kStageMajority`, and Parity for the other two.
 */
constexpr std::uint32_t StageFunction(std::size_t stage, const std::array<std::uint32_t, kSha1StateWords> &working) {
  const std::uint32_t word_b = working.at(kB);
  const std::uint32_t word_c = working.at(kC);
  const std::uint32_t word_d = working.at(kD);
  if (stage == kStageChoose) {
    return (word_b & word_c) ^ (~word_b & word_d);
  }
  if (stage == kStageMajority) {
    return (word_b & word_c) ^ (word_b & word_d) ^ (word_c & word_d);
  }
  return word_b ^ word_c ^ word_d;
}

}  // namespace

void Sha1::Compress(std::span<const std::uint8_t, kSha1BlockBytes> block) {
  std::array<std::uint32_t, kRounds> schedule{};
  for (std::size_t word = 0; word < kBlockWords; ++word) {
    std::uint32_t value = 0;
    for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
      value = (value << kByteBits) | At(block, word * kWordBytes + byte);
    }
    schedule.at(word) = value;
  }
  for (std::size_t round = kBlockWords; round < kRounds; ++round) {
    schedule.at(round) = RotateLeft(schedule.at(round - kScheduleBackNear) ^ schedule.at(round - kScheduleBackMiddle) ^
                                        schedule.at(round - kScheduleBackOlder) ^ schedule.at(round - kScheduleBackFar),
                                    kScheduleRotation);
  }
  std::array<std::uint32_t, kSha1StateWords> working = m_State;
  for (std::size_t round = 0; round < kRounds; ++round) {
    const std::size_t stage = round / kStageRounds;
    const std::uint32_t made = RotateLeft(working.at(kA), kRotationA) +
                               StageFunction(stage, working) + working.at(kE) +
                               kStageConstants.at(stage) + schedule.at(round);
    working.at(kE) = working.at(kD);
    working.at(kD) = working.at(kC);
    working.at(kC) = RotateLeft(working.at(kB), kRotationB);
    working.at(kB) = working.at(kA);
    working.at(kA) = made;
  }
  for (std::size_t word = 0; word < m_State.size(); ++word) {
    m_State.at(word) += working.at(word);
  }
}

void Sha1::Update(std::span<const std::uint8_t> data) {
  m_nBytes += data.size();
  while (!data.empty()) {
    const std::span<std::uint8_t> room = std::span(m_Block).subspan(m_nBuffered);
    const std::size_t take = std::min(data.size(), room.size());
    std::ranges::copy(data.first(take), room.begin());
    m_nBuffered += take;
    data = data.subspan(take);
    if (m_nBuffered == m_Block.size()) {
      Compress(m_Block);
      m_nBuffered = 0;
    }
  }
}

Sha1Digest Sha1::Finish() {
  const std::uint64_t bits = m_nBytes * kByteBits;
  const std::array<std::uint8_t, 1> start{kPaddingStart};
  Update(start);
  const std::array<std::uint8_t, 1> zero{0};
  while (m_nBuffered != kLengthOffset) {
    Update(zero);
  }
  std::array<std::uint8_t, kLengthBytes> length{};
  for (std::size_t byte = 0; byte < length.size(); ++byte) {
    length.at(byte) = static_cast<std::uint8_t>(bits >> (kByteBits * (length.size() - 1 - byte)));
  }
  Update(length);
  Sha1Digest digest{};
  for (std::size_t word = 0; word < m_State.size(); ++word) {
    for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
      digest.at(word * kWordBytes + byte) = static_cast<std::uint8_t>(m_State.at(word) >> (kByteBits * (kWordBytes - 1 - byte)));
    }
  }
  *this = Sha1{};
  return digest;
}

}  // namespace prvsly::crypto
