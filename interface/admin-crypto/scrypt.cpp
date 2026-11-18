/**
 * @file scrypt.cpp
 * @brief scrypt: see `scrypt.hpp`.
 *
 * RFC 7914's sections 3 to 6: the Salsa20/8 core, BlockMix, ROMix, and the
 * PBKDF2-HMAC-SHA-256 with one iteration around them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-crypto/scrypt.hpp"

#include "core/memory/span_at.hpp"
#include "interface/admin-crypto/sha256.hpp"

#include <algorithm>
#include <array>
#include <bit>

namespace prvsly::crypto {

namespace {

/// Bytes in a Salsa20 block: `64`, sixteen little-endian words.
constexpr std::size_t kSalsaBytes = 64;
/// Words in a Salsa20 block: `16`.
constexpr std::size_t kSalsaWords = 16;
/// Bytes in a word: `4`.
constexpr std::size_t kWordBytes = 4;
/// Bits in a byte: `8`.
constexpr unsigned kByteBits = 8;
/// The double rounds of Salsa20/8: `4`, a column round and a row round each.
constexpr unsigned kDoubleRounds = 4;
/// The bytes of one r-block's unit in scrypt: `128` (two Salsa blocks).
constexpr std::size_t kBlockUnitBytes = 128;
/// The workspace's extra block units: `2`, for `X` and `Y` beside `B` and `V`.
constexpr std::size_t kScratchUnits = 2;

/** @brief The four words of one Salsa20 quarter round. */
struct Quarter {
  std::size_t a = 0;  ///< The word that is added from and updated last.
  std::size_t b = 0;  ///< The first word updated.
  std::size_t c = 0;  ///< The second word updated.
  std::size_t d = 0;  ///< The third word updated.
};

/// The column round's four quarter rounds, RFC 7914 section 3.
constexpr std::array<Quarter, 4> kColumnRound{{{.a = 0, .b = 4, .c = 8, .d = 12},
                                               {.a = 5, .b = 9, .c = 13, .d = 1},
                                               {.a = 10, .b = 14, .c = 2, .d = 6},
                                               {.a = 15, .b = 3, .c = 7, .d = 11}}};

/// The row round's four quarter rounds, RFC 7914 section 3.
constexpr std::array<Quarter, 4> kRowRound{{{.a = 0, .b = 1, .c = 2, .d = 3},
                                            {.a = 5, .b = 6, .c = 7, .d = 4},
                                            {.a = 10, .b = 11, .c = 8, .d = 9},
                                            {.a = 15, .b = 12, .c = 13, .d = 14}}};

/// The rotations of a quarter round, in order: `7`, `9`, `13` and `18` bits.
constexpr std::array<int, 4> kRotations{7, 9, 13, 18};

/// The sixteen words of one Salsa20 block.
using Words = std::array<std::uint32_t, kSalsaWords>;

/**
 * @brief Applies the quarter rounds of one round.
 * @param words The sixteen words.
 * @param round The four quarter rounds, `kColumnRound` or `kRowRound`.
 */
void ApplyRound(Words &words, const std::array<Quarter, 4> &round) {
  for (const Quarter &quarter : round) {
    words.at(quarter.b) ^= std::rotl(words.at(quarter.a) + words.at(quarter.d), kRotations.at(0));
    words.at(quarter.c) ^= std::rotl(words.at(quarter.b) + words.at(quarter.a), kRotations.at(1));
    words.at(quarter.d) ^= std::rotl(words.at(quarter.c) + words.at(quarter.b), kRotations.at(2));
    words.at(quarter.a) ^= std::rotl(words.at(quarter.d) + words.at(quarter.c), kRotations.at(3));
  }
}

/**
 * @brief The word at a place of a block, little-endian.
 * @param block A Salsa block.
 * @param word From `0` to `15`.
 * @return The word.
 */
std::uint32_t LoadWord(std::span<const std::uint8_t> block, std::size_t word) {
  std::uint32_t value = 0;
  for (std::size_t byte = kWordBytes; byte > 0; --byte) {
    value = (value << kByteBits) | At(block, word * kWordBytes + byte - 1);
  }
  return value;
}

/**
 * @brief Writes a word at a place of a block, little-endian.
 * @param block A Salsa block.
 * @param word From `0` to `15`.
 * @param value The word.
 */
void StoreWord(std::span<std::uint8_t> block, std::size_t word, std::uint32_t value) {
  for (std::size_t byte = 0; byte < kWordBytes; ++byte) {
    At(block, word * kWordBytes + byte) = static_cast<std::uint8_t>(value >> (kByteBits * byte));
  }
}

/**
 * @brief The Salsa20/8 core on a block, in place.
 * @param block `kSalsaBytes` bytes.
 */
void Salsa8(std::span<std::uint8_t> block) {
  Words input{};
  for (std::size_t word = 0; word < kSalsaWords; ++word) {
    input.at(word) = LoadWord(block, word);
  }
  Words words = input;
  for (unsigned round = 0; round < kDoubleRounds; ++round) {
    ApplyRound(words, kColumnRound);
    ApplyRound(words, kRowRound);
  }
  for (std::size_t word = 0; word < kSalsaWords; ++word) {
    StoreWord(block, word, input.at(word) + words.at(word));
  }
}

/**
 * @brief scrypt's BlockMix, in place.
 * @param block `2r` Salsa blocks.
 * @param scratch As many bytes as @p block.
 * @param r The block size.
 */
void BlockMix(std::span<std::uint8_t> block, std::span<std::uint8_t> scratch, std::size_t r) {
  std::array<std::uint8_t, kSalsaBytes> mixed{};
  std::copy_n(block.subspan((2 * r - 1) * kSalsaBytes).begin(), kSalsaBytes, mixed.begin());
  for (std::size_t index = 0; index < 2 * r; ++index) {
    const std::span<const std::uint8_t> input = block.subspan(index * kSalsaBytes, kSalsaBytes);
    for (std::size_t byte = 0; byte < kSalsaBytes; ++byte) {
      mixed.at(byte) ^= At(input, byte);
    }
    Salsa8(mixed);
    const std::size_t place = index % 2 == 0 ? index / 2 : r + index / 2;
    std::copy(mixed.begin(), mixed.end(), scratch.subspan(place * kSalsaBytes).begin());
  }
  std::copy_n(scratch.begin(), 2 * r * kSalsaBytes, block.begin());
}

/** @brief The working memory of one scrypt run, cut into its four parts. */
struct Workspace {
  std::span<std::uint8_t> b;        ///< The `p` blocks PBKDF2 makes and ROMix mixes.
  std::span<std::uint8_t> v;        ///< The `N` blocks ROMix remembers.
  std::span<std::uint8_t> x;        ///< The block ROMix is working on.
  std::span<std::uint8_t> y;        ///< BlockMix's scratch.
};

/**
 * @brief Calls the yield when a step count reaches a multiple of `kScryptYieldEvery`.
 * @param step The steps taken so far.
 * @param yield The yield; may be null.
 */
void YieldAt(std::uint32_t step, ScryptYield yield) {
  if (yield != nullptr && step % kScryptYieldEvery == kScryptYieldEvery - 1) {
    yield();
  }
}

/**
 * @brief scrypt's ROMix on one block of B, in place.
 * @param block The block, `128 * r` bytes of B.
 * @param memory The workspace.
 * @param cost The cost.
 * @param yield The yield; may be null.
 */
void RoMix(std::span<std::uint8_t> block, const Workspace &memory, ScryptCost cost, ScryptYield yield) {
  const std::size_t unit = kBlockUnitBytes * cost.r;
  std::copy_n(block.begin(), unit, memory.x.begin());
  for (std::uint32_t step = 0; step < cost.n; ++step) {
    std::copy_n(memory.x.begin(), unit, memory.v.subspan(step * unit).begin());
    BlockMix(memory.x.first(unit), memory.y, cost.r);
    YieldAt(step, yield);
  }
  for (std::uint32_t step = 0; step < cost.n; ++step) {
    // Integerify reads the last Salsa block's first word, and N is a power of two.
    const std::uint32_t chosen = LoadWord(memory.x.subspan(unit - kSalsaBytes), 0) & (cost.n - 1);
    const std::span<const std::uint8_t> remembered = memory.v.subspan(chosen * unit, unit);
    for (std::size_t byte = 0; byte < unit; ++byte) {
      At(memory.x, byte) ^= At(remembered, byte);
    }
    BlockMix(memory.x.first(unit), memory.y, cost.r);
    YieldAt(step, yield);
  }
  std::copy_n(memory.x.begin(), unit, block.begin());
}

/**
 * @brief PBKDF2-HMAC-SHA-256 with one iteration.
 * @param password The password, any bytes.
 * @param salt The salt, any bytes.
 * @param out Where the key goes; any non-empty size.
 */
void Pbkdf2Once(std::span<const std::uint8_t> password, std::span<const std::uint8_t> salt,  // NOLINT(bugprone-easily-swappable-parameters): both are bytes, in RFC 7914's order
                std::span<std::uint8_t> out) {
  constexpr std::size_t kCounterBytes = 4;
  std::uint32_t counter = 1;
  std::size_t written = 0;
  while (written < out.size()) {
    HmacSha256 mac(password);
    mac.Update(salt);
    std::array<std::uint8_t, kCounterBytes> big_endian{};
    for (std::size_t byte = 0; byte < kCounterBytes; ++byte) {
      big_endian.at(byte) = static_cast<std::uint8_t>(counter >> (kByteBits * (kCounterBytes - 1 - byte)));
    }
    mac.Update(big_endian);
    const Sha256Digest block = mac.Finish();
    const std::size_t take = std::min(block.size(), out.size() - written);
    std::copy_n(block.begin(), take, out.subspan(written).begin());
    written += take;
    ++counter;
  }
}

/**
 * @brief Whether a cost is inside the bounds.
 * @param cost Any cost.
 * @return `true` for a power of two N from `kScryptNMin` to `kScryptNMax`, an
 *         r from `1` to `kScryptRMax` and a p from `1` to `kScryptPMax`.
 */
bool CostAllowed(ScryptCost cost) {
  return cost.n >= kScryptNMin && cost.n <= kScryptNMax && std::has_single_bit(cost.n) && cost.r >= 1 && cost.r <= kScryptRMax &&
         cost.p >= 1 && cost.p <= kScryptPMax;
}

}  // namespace

std::size_t ScryptWorkspaceBytes(ScryptCost cost) {
  if (!CostAllowed(cost)) {
    return 0;
  }
  return kBlockUnitBytes * cost.r * (std::size_t{cost.n} + cost.p + kScratchUnits);
}

bool Scrypt(std::span<const std::uint8_t> password, std::span<const std::uint8_t> salt, ScryptCost cost,
            std::span<std::uint8_t> workspace, std::span<std::uint8_t> out, ScryptYield yield) {
  const std::size_t needed = ScryptWorkspaceBytes(cost);
  if (needed == 0 || workspace.size() < needed || out.empty() || out.size() > kScryptOutputMax) {
    return false;
  }
  const std::size_t unit = kBlockUnitBytes * cost.r;
  const Workspace memory{.b = workspace.first(unit * cost.p),
                         .v = workspace.subspan(unit * cost.p, unit * cost.n),
                         .x = workspace.subspan(unit * (cost.p + cost.n), unit),
                         .y = workspace.subspan(unit * (cost.p + cost.n + 1), unit)};
  Pbkdf2Once(password, salt, memory.b);
  for (std::uint32_t block = 0; block < cost.p; ++block) {
    RoMix(memory.b.subspan(block * unit, unit), memory, cost, yield);
  }
  Pbkdf2Once(password, memory.b, out);
  return true;
}

}  // namespace prvsly::crypto
