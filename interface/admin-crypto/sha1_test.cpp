//
// sha1_test.cpp
//
// Tests SHA-1 (interface/admin-crypto/sha1.hpp) against the FIPS 180 examples
// ("abc", the 448-bit message and a million 'a') and against the digests
// Python's hashlib gives at the padding's boundaries.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/testing/hex_string.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/sha1.hpp"

#include <string>

namespace {

using prvsly::BytesOfText;
using prvsly::crypto::Sha1;
using prvsly::test::Check;
using prvsly::test::HexString;

/// The test's name in its report: `"sha1"`.
constexpr const char *kName = "sha1";

/// How many pieces of `kPieceBytes` make FIPS 180's long example: `1000`.
constexpr int kPieces = 1000;
/// The bytes of each piece: `1000`, so the message is a million 'a'.
constexpr std::size_t kPieceBytes = 1000;

/**
 * @brief The SHA-1 of a text.
 * @param text Any text.
 * @return Its digest as lower case hex.
 */
std::string Hash(const std::string &text) {
  Sha1 hash;
  hash.Update(BytesOfText(text));
  return HexString(hash.Finish());
}

/** @brief FIPS 180's examples. */
void TestKnownDigests() {
  Check(Hash("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709", kName, "the empty text");
  Check(Hash("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d", kName, "\"abc\"");
  Check(Hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "84983e441c3bd26ebaae4aa1f95129e5e54670f1", kName,
        "the 448-bit example, whose padding needs a second block");
}

/** @brief Messages around the block's end, where the padding changes shape. */
void TestPaddingBoundaries() {
  Check(Hash(std::string(55, 'a')) == "c1c8bbdc22796e28c0e15163d20899b65621d65a", kName, "55 bytes: the length fits the block");
  Check(Hash(std::string(56, 'a')) == "c2db330f6083854c99d4b5bfb6e8f29f201be699", kName, "56 bytes: the length goes in a block of its own");
  Check(Hash(std::string(63, 'a')) == "03f09f5b158a7a8cdad920bddc29b81c18a551f5", kName, "63 bytes");
  Check(Hash(std::string(64, 'a')) == "0098ba824b5c16427bd7a1122a5a442a25ec644d", kName, "64 bytes: exactly one block");
  Check(Hash(std::string(65, 'a')) == "11655326c708d70319be2610e8a57d9a5b959d3b", kName, "65 bytes");
  Check(Hash(std::string(119, 'a')) == "ee971065aaa017e0632a8ca6c77bb3bf8b1dfc56" &&
            Hash(std::string(120, 'a')) == "f34c1488385346a55709ba056ddd08280dd4c6d6",
        kName, "119 and 120 bytes");
}

/** @brief A message given in pieces hashes as the whole. */
void TestStreaming() {
  Sha1 hash;
  const std::string chunk(kPieceBytes, 'a');
  for (int index = 0; index < kPieces; ++index) {
    hash.Update(BytesOfText(chunk));
  }
  Check(HexString(hash.Finish()) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", kName, "a million 'a' in pieces");
  const std::string text(200, 'q');
  Sha1 pieces;
  pieces.Update(BytesOfText(text.substr(0, 1)));
  pieces.Update(BytesOfText(text.substr(1, 62)));
  pieces.Update(BytesOfText(text.substr(63, 100)));
  pieces.Update(BytesOfText(text.substr(163)));
  Check(HexString(pieces.Finish()) == Hash(text), kName, "the same text in uneven pieces gives the same digest");
  Check(HexString(hash.Finish()) == Hash(""), kName, "a hash that finished starts again");
}

}  // namespace

int main() {
  TestKnownDigests();
  TestPaddingBoundaries();
  TestStreaming();
  return prvsly::test::Finish();
}
