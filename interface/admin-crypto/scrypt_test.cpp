//
// scrypt_test.cpp
//
// Tests scrypt (interface/admin-crypto/scrypt.hpp) against RFC 7914's first
// three test vectors and against the keys Python's hashlib.scrypt (OpenSSL)
// gives for the same input, with the costs it refuses and the workspace it
// needs.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/testing/hex_string.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/scrypt.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::crypto::Scrypt;
using prvsly::crypto::ScryptCost;
using prvsly::crypto::ScryptWorkspaceBytes;
using prvsly::BytesOfText;
using prvsly::TextOfBytes;
using prvsly::test::Check;
using prvsly::test::HexString;

constexpr const char *kName = "scrypt";

/// How often the test's yield was called.
int g_yields = 0;

/// The yield the tests pass: counts calls.
void CountYield() { ++g_yields; }

/// The key scrypt makes, in hex; `"<failed>"` if it refuses.
std::string Key(std::string_view password, std::string_view salt, ScryptCost cost, std::size_t length,
                void (*yield)() = nullptr) {
  std::vector<std::uint8_t> workspace(ScryptWorkspaceBytes(cost));
  std::vector<std::uint8_t> out(length);
  if (!Scrypt(BytesOfText(password), BytesOfText(salt), cost, workspace, out, yield)) {
    return "<failed>";
  }
  return HexString(out);
}

void TestVectors() {
  Check(Key("", "", {.n = 16, .r = 1, .p = 1}, 64) ==
            "77d6576238657b203b19ca42c18a0497f16b4844e3074ae8dfdffa3fede21442fcd0069ded0948f8326a753a0fc81f17e8d3e0fb2e0d3628cf35e20c38d18906",
        kName, "RFC 7914 vector 1: N 16, r 1, p 1");
  Check(Key("password", "NaCl", {.n = 1024, .r = 8, .p = 16}, 64) ==
            "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640",
        kName, "RFC 7914 vector 2: N 1024, r 8, p 16");
  Check(Key("pleaseletmein", "SodiumChloride", {.n = 16384, .r = 8, .p = 1}, 64) ==
            "7023bdcb3afd7348461c06cd81fd38ebfda8fbba904f8e3ea9b543f6545da1f2d5432955613f0fcf62d49705242a9af9e61e85dc0d651e40dfcf017b45575887",
        kName, "RFC 7914 vector 3: N 16384, r 8, p 1");
}

void TestOtherShapes() {
  std::array<std::uint8_t, 16> salt{};
  for (std::size_t index = 0; index < salt.size(); ++index) {
    salt.at(index) = static_cast<std::uint8_t>(index);
  }
  const std::string_view salt_text = TextOfBytes(salt);
  Check(Key("hunter22!", salt_text, {}, 32) == "9a8f270816a0c3d362ad4e03954a0b681c1d83f33e46301fbda918ef484deef4", kName,
        "the cost the admin stores (N 16384, r 8, p 1) with a 16 byte salt and a 32 byte key");
  Check(Key("pw", "s", {.n = 2, .r = 2, .p = 3}, 40) == "b1979baaae033cb60694f473b0d4d59f9555e2fc654e711e09035d3f85cace80ecedee1c3c2d4a95", kName,
        "the smallest N, with r 2 and p 3 and a key that is not a whole number of blocks");
}

void TestYield() {
  g_yields = 0;
  Key("pw", "s", {}, 32, CountYield);
  Check(g_yields > 0, kName, "a sign in yields while it works");
  g_yields = 0;
  Key("pw", "s", {.n = 16, .r = 1, .p = 1}, 32, CountYield);
  Check(g_yields == 0, kName, "a cost too small to hold the core yields never");
}

void TestRefusals() {
  constexpr ScryptCost kDefault{};
  Check(kDefault.n == 16384 && kDefault.r == 8 && kDefault.p == 1, kName, "the default cost is N 16384, r 8, p 1");
  Check(ScryptWorkspaceBytes(kDefault) == 128U * 8U * (16384U + 1U + 2U), kName, "the default cost needs 128 * r * (N + p + 2) bytes");
  Check(ScryptWorkspaceBytes({.n = 3, .r = 8, .p = 1}) == 0 && ScryptWorkspaceBytes({.n = 1, .r = 8, .p = 1}) == 0 &&
            ScryptWorkspaceBytes({.n = 0, .r = 8, .p = 1}) == 0,
        kName, "an N that is not a power of two from 2 is refused");
  Check(ScryptWorkspaceBytes({.n = 16, .r = 0, .p = 1}) == 0 && ScryptWorkspaceBytes({.n = 16, .r = 33, .p = 1}) == 0 &&
            ScryptWorkspaceBytes({.n = 16, .r = 1, .p = 0}) == 0 && ScryptWorkspaceBytes({.n = 16, .r = 1, .p = 17}) == 0 &&
            ScryptWorkspaceBytes({.n = 2097152, .r = 1, .p = 1}) == 0,
        kName, "an r, p or N past its bound is refused");
  const std::string refused = "<failed>";
  Check(Key("pw", "s", {.n = 3, .r = 8, .p = 1}, 32) == refused, kName, "scrypt refuses a cost it does not take");
  std::array<std::uint8_t, 32> out{};
  std::vector<std::uint8_t> small(ScryptWorkspaceBytes({.n = 16, .r = 1, .p = 1}) - 1);
  Check(!Scrypt(BytesOfText("pw"), BytesOfText("s"), {.n = 16, .r = 1, .p = 1}, small, out, nullptr), kName, "a workspace one byte short is refused");
  std::vector<std::uint8_t> enough(ScryptWorkspaceBytes({.n = 16, .r = 1, .p = 1}));
  Check(!Scrypt(BytesOfText("pw"), BytesOfText("s"), {.n = 16, .r = 1, .p = 1}, enough, std::span<std::uint8_t>{}, nullptr), kName, "an empty key is refused");
  std::vector<std::uint8_t> too_long(prvsly::crypto::kScryptOutputMax + 1);
  Check(!Scrypt(BytesOfText("pw"), BytesOfText("s"), {.n = 16, .r = 1, .p = 1}, enough, too_long, nullptr), kName, "a key past the bound is refused");
  Check(Key("pw", "s", {.n = 16, .r = 1, .p = 1}, prvsly::crypto::kScryptOutputMax) != refused, kName, "a key of the bound is made");
}

}  // namespace

int main() {
  TestVectors();
  TestOtherShapes();
  TestYield();
  TestRefusals();
  return prvsly::test::Finish();
}
