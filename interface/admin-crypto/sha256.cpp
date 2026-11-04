/**
 * @file sha256.cpp
 * @brief SHA-256 and HMAC-SHA-256: see `sha256.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/sha256.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>

namespace prvsly::crypto {

namespace {

/// The rounds of the compression function: `64`, one constant each.
constexpr std::size_t kRounds = 64;
/// The words of a block as FIPS 180-4 reads it: `16`, four bytes each, most significant first.
constexpr std::size_t kBlockWords = 16;
/// Bytes in a word of the message: `4`.
constexpr std::size_t kWordBytes = 4;
/// The bytes of the message's length in bits: `8`, most significant first.
constexpr std::size_t kLengthBytes = 8;
/// Where the message's length in bits goes in the last block: byte `56`.
constexpr std::size_t kLengthOffset = kSha256BlockBytes - kLengthBytes;
/// Bits in a byte: `8`.
constexpr unsigned kByteBits = 8;
/// The byte that follows the message in the padding: a one bit and zeros.
constexpr std::uint8_t kPaddingStart = 0x80;
/// What HMAC's inner pad is xored with: `0x36` (RFC 2104).
constexpr std::uint8_t kInnerPad = 0x36;
/// What HMAC's outer pad is xored with: `0x5c` (RFC 2104).
constexpr std::uint8_t kOuterPad = 0x5c;

/// The round constants: the first 32 bits of the fractional parts of the cube roots of the first 64 primes.
constexpr std::array<std::uint32_t, kRounds> kRoundConstants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

/** @brief The amounts of one of FIPS 180-4's sigma functions. */
struct Sigma {
  unsigned first = 0;   ///< The first rotation right, in bits.
  unsigned second = 0;  ///< The second rotation right, in bits.
  unsigned third = 0;   ///< The third rotation right for a big sigma, the shift right for a small one, in bits.
};

constexpr Sigma kBigSigma0{.first = 2, .second = 13, .third = 22};     ///< FIPS 180-4's big sigma 0, on `a`.
constexpr Sigma kBigSigma1{.first = 6, .second = 11, .third = 25};     ///< Big sigma 1, on `e`.
constexpr Sigma kSmallSigma0{.first = 7, .second = 18, .third = 3};    ///< Small sigma 0, on the schedule's older word.
constexpr Sigma kSmallSigma1{.first = 17, .second = 19, .third = 10};  ///< Small sigma 1, on its newer word.

/// How far back in the schedule a word's four terms lie: `16`, `15`, `7` and `2` words.
constexpr std::size_t kScheduleBackFar = 16;
constexpr std::size_t kScheduleBackOlder = 15;  ///< The word small sigma 0 reads: `15` back.
constexpr std::size_t kScheduleBackMiddle = 7;  ///< The word added unchanged: `7` back.
constexpr std::size_t kScheduleBackNewer = 2;   ///< The word small sigma 1 reads: `2` back.

/// The place of `a` among the eight working words, which are `a` to `h`.
constexpr std::size_t kA = 0;
constexpr std::size_t kB = 1;  ///< The place of `b`.
constexpr std::size_t kC = 2;  ///< The place of `c`.
constexpr std::size_t kE = 4;  ///< The place of `e`.
constexpr std::size_t kF = 5;  ///< The place of `f`.
constexpr std::size_t kG = 6;  ///< The place of `g`.
constexpr std::size_t kH = 7;  ///< The place of `h`.

/// Bits in a word: `32`.
constexpr unsigned kWordBits = 32;

/**
 * @brief A word rotated right.
 * @param word Any word.
 * @param bits From `1` to `31`.
 * @return @p word rotated right by @p bits.
 */
constexpr std::uint32_t RotateRight(std::uint32_t word, unsigned bits) { return (word >> bits) | (word << (kWordBits - bits)); }

/**
 * @brief A big sigma function.
 * @param word Any word.
 * @param sigma `kBigSigma0` or `kBigSigma1`.
 * @return The xor of @p word rotated by the three amounts.
 */
constexpr std::uint32_t BigSigma(std::uint32_t word, const Sigma &sigma) {
  return RotateRight(word, sigma.first) ^ RotateRight(word, sigma.second) ^ RotateRight(word, sigma.third);
}

/**
 * @brief A small sigma function.
 * @param word Any word.
 * @param sigma `kSmallSigma0` or `kSmallSigma1`.
 * @return The xor of @p word rotated by the first two amounts and shifted by the third.
 */
constexpr std::uint32_t SmallSigma(std::uint32_t word, const Sigma &sigma) {
  return RotateRight(word, sigma.first) ^ RotateRight(word, sigma.second) ^ (word >> sigma.third);
}

}  // namespace

void Sha256::Compress(std::span<const std::uint8_t, kSha256BlockBytes> block) {
  std::array<std::uint32_t, kRounds> schedule{};
  for (std::size_t word = 0; word < kBlockWords; ++word) {
    std::uint32_t value = 0;
    for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
      value = (value << kByteBits) | At(block, word * kWordBytes + byte);
    }
    schedule.at(word) = value;
  }
  for (std::size_t round = kBlockWords; round < kRounds; ++round) {
    schedule.at(round) = schedule.at(round - kScheduleBackFar) + SmallSigma(schedule.at(round - kScheduleBackOlder), kSmallSigma0) +
                         schedule.at(round - kScheduleBackMiddle) + SmallSigma(schedule.at(round - kScheduleBackNewer), kSmallSigma1);
  }
  std::array<std::uint32_t, kSha256StateWords> working = m_State;
  for (std::size_t round = 0; round < kRounds; ++round) {
    const std::uint32_t a = working.at(kA);
    const std::uint32_t e = working.at(kE);
    const std::uint32_t choose = (e & working.at(kF)) ^ (~e & working.at(kG));
    const std::uint32_t first =
        working.at(kH) + BigSigma(e, kBigSigma1) + choose + kRoundConstants.at(round) + schedule.at(round);
    const std::uint32_t majority = (a & working.at(kB)) ^ (a & working.at(kC)) ^ (working.at(kB) & working.at(kC));
    const std::uint32_t second = BigSigma(a, kBigSigma0) + majority;
    // Every word moves one place on: h gets g, g gets f, and so on, and a and e are made anew.
    std::rotate(working.rbegin(), working.rbegin() + 1, working.rend());
    working.at(kE) += first;
    working.at(kA) = first + second;
  }
  for (std::size_t word = 0; word < m_State.size(); ++word) {
    m_State.at(word) += working.at(word);
  }
}

void Sha256::Update(std::span<const std::uint8_t> data) {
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

Sha256Digest Sha256::Finish() {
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
  Sha256Digest digest{};
  for (std::size_t word = 0; word < m_State.size(); ++word) {
    for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
      digest.at(word * kWordBytes + byte) = static_cast<std::uint8_t>(m_State.at(word) >> (kByteBits * (kWordBytes - 1 - byte)));
    }
  }
  *this = Sha256{};
  return digest;
}

HmacSha256::HmacSha256(std::span<const std::uint8_t> key) {
  std::array<std::uint8_t, kSha256BlockBytes> block{};
  if (key.size() > block.size()) {
    Sha256 hash;
    hash.Update(key);
    const Sha256Digest digest = hash.Finish();
    std::copy(digest.begin(), digest.end(), block.begin());
  } else {
    std::copy(key.begin(), key.end(), block.begin());
  }
  std::array<std::uint8_t, kSha256BlockBytes> inner_pad{};
  for (std::size_t byte = 0; byte < block.size(); ++byte) {
    inner_pad.at(byte) = block.at(byte) ^ kInnerPad;
    m_OuterPad.at(byte) = block.at(byte) ^ kOuterPad;
  }
  m_Inner.Update(inner_pad);
}

Sha256Digest HmacSha256::Finish() {
  const Sha256Digest inner = m_Inner.Finish();
  Sha256 outer;
  outer.Update(m_OuterPad);
  outer.Update(inner);
  return outer.Finish();
}

}  // namespace prvsly::crypto
