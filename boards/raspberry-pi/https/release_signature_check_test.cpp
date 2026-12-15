/**
 * @file release_signature_check_test.cpp
 * @brief Tests the Pi's check of a release's signature (`release_signature_check.hpp`) through mbed TLS, with release 0.2.0's own `SHA256SUMS` and `SHA256SUMS.sig` in `testdata/`, and with each of them changed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/https/release_signature_check.hpp"
#include "core/testing/check.hpp"
#include "core/testing/file_text.hpp"

#include <mbedtls/threading.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {

using prvsly::ReleaseSignatureCheck;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release signature check";

/**
 * @brief A file of `testdata/` as bytes.
 * @param path Its path from the tree's root.
 * @return Its bytes.
 */
std::vector<std::uint8_t> Bytes(const char *path) {
  const std::string text = prvsly::test::FileText(path);
  return {text.begin(), text.end()};
}

/**
 * @brief Whether the check verifies a signature over a list.
 * @param sums The list.
 * @param signature The signature.
 * @return What `ReleaseSignatureCheck::Verifies()` answers.
 */
bool Verifies(const std::vector<std::uint8_t> &sums, const std::vector<std::uint8_t> &signature) {
  ReleaseSignatureCheck check;
  return check.Verifies(sums, signature);
}

/** @brief Checks release 0.2.0's files, and every way they can be changed. */
void TestReleaseFiles() {
  const std::vector<std::uint8_t> sums = Bytes("boards/raspberry-pi/https/testdata/SHA256SUMS");
  const std::vector<std::uint8_t> signature = Bytes("boards/raspberry-pi/https/testdata/SHA256SUMS.sig");
  Check(sums.size() == 170 && signature.size() == 71, kName, "release 0.2.0's files are there, of the sizes GitHub states");
  const auto uninitialized = mbedtls_mutex_lock;
  Check(Verifies(sums, signature), kName, "release 0.2.0's signature verifies with the release key");

  const auto installed = mbedtls_mutex_lock;
  prvsly::EnsureTlsThreading();
  Check(installed != uninitialized && installed == mbedtls_mutex_lock && Verifies(sums, signature), kName,
        "offline verification installs the mutex callbacks shared with subsequent TLS users");

  std::vector<std::uint8_t> other_sums = sums;
  other_sums.at(0) = static_cast<std::uint8_t>(other_sums.at(0) ^ 1U);
  Check(!Verifies(other_sums, signature), kName, "a list with one bit changed does not verify");
  std::vector<std::uint8_t> longer_sums = sums;
  longer_sums.push_back('\n');
  Check(!Verifies(longer_sums, signature), kName, "a list with a byte added does not verify");

  std::vector<std::uint8_t> other_signature = signature;
  other_signature.at(signature.size() - 1) = static_cast<std::uint8_t>(other_signature.at(signature.size() - 1) ^ 1U);
  Check(!Verifies(sums, other_signature), kName, "a signature with one bit changed does not verify");
  std::vector<std::uint8_t> trailing = signature;
  trailing.push_back(0);
  Check(!Verifies(sums, trailing), kName, "a signature followed by a further byte does not verify");
  Check(!Verifies(sums, {signature.begin(), signature.end() - 1}) && !Verifies(sums, {}), kName, "a cut signature and none do not verify");
  Check(!Verifies(sums, sums), kName, "bytes that are no signature do not verify");
}

}  // namespace

int main() {
  TestReleaseFiles();
  return prvsly::test::Finish();
}
