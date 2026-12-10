/**
 * @file release_sums_test.cpp
 * @brief Tests how the digest of a file is read from a release's `SHA256SUMS` (`release_sums.hpp`), with the file of release 0.2.0 and every way it can be malformed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/hex_text.hpp"
#include "interface/admin-update/release_sums.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::ListedDigest;
using prvsly::crypto::Sha256Digest;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release sums";

/// The digest of the Pi 4's kernel, as release 0.2.0's `SHA256SUMS` lists it.
constexpr std::string_view kPi4Digest = "666f785723d0c1e7c2d3a11b8e1301033996bbb265a62634a9235c221b522911";

/// The digest of the Pi 5's kernel, as release 0.2.0's `SHA256SUMS` lists it.
constexpr std::string_view kPi5Digest = "810175e38b457038b90a81070f7d93ad5d9693c6ce7aa26be2af2256c881f1f9";

/**
 * @brief Release 0.2.0's `SHA256SUMS`, byte for byte (`boards/raspberry-pi/https/testdata/SHA256SUMS`).
 * @return Its text.
 */
std::string Sums() { return std::string{kPi4Digest} + "  previously-pi4.img\n" + std::string{kPi5Digest} + "  previously-pi5.img\n"; }

/**
 * @brief A digest from its hex digits.
 * @param hex 64 lowercase hex digits.
 * @return The digest.
 */
Sha256Digest DigestOf(std::string_view hex) {
  Sha256Digest digest{};
  static_cast<void>(prvsly::ReadHex(hex, digest));
  return digest;
}

/** @brief Checks the digests a well-formed file lists, and a name it does not list. */
void TestTheListedDigests() {
  const std::string sums = Sums();
  Check(ListedDigest(sums, "previously-pi4.img") == DigestOf(kPi4Digest) && ListedDigest(sums, "previously-pi5.img") == DigestOf(kPi5Digest), kName,
        "each kernel's digest is the one its line lists");
  Check(!ListedDigest(sums, "previously-pi3.img").has_value() && !ListedDigest(sums, "").has_value(), kName, "a name the file does not list has no digest");
  Check(ListedDigest(sums.substr(0, sums.size() - 1), "previously-pi5.img") == DigestOf(kPi5Digest), kName, "a last line without its line feed still reads");
}

/** @brief Checks that any malformed line makes the whole file unreadable, as `read_sums()` refuses it. */
void TestMalformedFiles() {
  const std::string line5 = std::string{kPi5Digest} + "  previously-pi5.img\n";
  const std::array<std::string, 9> malformed{
      std::string{kPi4Digest} + " previously-pi4.img\n" + line5,             // one space
      "\n" + line5,                                                          // an empty line
      std::string{kPi4Digest.substr(1)} + "  previously-pi4.img\n" + line5,  // 63 digits
      "666F" + std::string{kPi4Digest.substr(4)} + "  previously-pi4.img\n" + line5,  // upper case
      std::string{kPi4Digest} + "  kernel/previously-pi4.img\n" + line5,     // a folder
      std::string{kPi4Digest} + "  previously pi4.img\n" + line5,            // a blank in the name
      std::string{kPi4Digest} + "  previously-pi4.img\r\n" + line5,          // a carriage return
      std::string{kPi4Digest} + "  \n" + line5,                              // no name
      line5 + line5,                                                         // a name twice
  };
  for (const std::string &sums : malformed) {
    Check(!ListedDigest(sums, "previously-pi5.img").has_value(), kName, "a malformed line or a name listed twice makes the file unreadable, also for the lines that are fine");
  }
}

}  // namespace

int main() {
  TestTheListedDigests();
  TestMalformedFiles();
  return prvsly::test::Finish();
}
