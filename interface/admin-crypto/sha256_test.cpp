//
// sha256_test.cpp
//
// Tests SHA-256 and HMAC-SHA-256 (interface/admin-crypto/sha256.hpp) against
// the digests Python's hashlib and hmac give for the same bytes, among them
// the FIPS 180-4 examples and RFC 4231's cases 1, 2 and 6.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/testing/hex_string.hpp"
#include "core/text/text_bytes.hpp"
#include "interface/admin-crypto/sha256.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::crypto::HmacSha256;
using prvsly::crypto::Sha256;
using prvsly::crypto::Sha256Digest;
using prvsly::test::Check;

constexpr const char *kName = "sha256";

using prvsly::BytesOfText;
using prvsly::test::HexString;

/// A digest as lower case hex.
std::string Hex(const Sha256Digest &digest) { return HexString(digest); }

/// The SHA-256 of a text in hex.
std::string Hash(const std::string &text) {
  Sha256 hash;
  hash.Update(BytesOfText(text));
  return Hex(hash.Finish());
}

/// The HMAC-SHA-256 of a message under a key, in hex.
std::string Mac(const std::string &key, const std::string &message) {
  HmacSha256 mac(BytesOfText(key));
  mac.Update(BytesOfText(message));
  return Hex(mac.Finish());
}

void TestKnownDigests() {
  Check(Hash("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", kName, "the empty text");
  Check(Hash("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", kName, "\"abc\"");
  Check(Hash("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
        kName, "the 448-bit example, whose padding needs a second block");
}

void TestPaddingBoundaries() {
  Check(Hash(std::string(55, 'a')) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318", kName, "55 bytes: the length fits the block");
  Check(Hash(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a", kName, "56 bytes: the length goes in a block of its own");
  Check(Hash(std::string(63, 'a')) == "7d3e74a05d7db15bce4ad9ec0658ea98e3f06eeecf16b4c6fff2da457ddc2f34", kName, "63 bytes");
  Check(Hash(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb", kName, "64 bytes: exactly one block");
  Check(Hash(std::string(65, 'a')) == "635361c48bb9eab14198e76ea8ab7f1a41685d6ad62aa9146d301d4f17eb0ae0", kName, "65 bytes");
  Check(Hash(std::string(119, 'a')) == "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb" &&
            Hash(std::string(120, 'a')) == "2f3d335432c70b580af0e8e1b3674a7c020d683aa5f73aaaedfdc55af904c21c",
        kName, "119 and 120 bytes");
}

void TestStreaming() {
  Sha256 hash;
  const std::string chunk(1000, 'a');
  for (int index = 0; index < 1000; ++index) {
    hash.Update(BytesOfText(chunk));
  }
  Check(Hex(hash.Finish()) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", kName, "a million 'a' in pieces");
  const std::string text(200, 'q');
  Sha256 pieces;
  pieces.Update(BytesOfText(text.substr(0, 1)));
  pieces.Update(BytesOfText(text.substr(1, 62)));
  pieces.Update(BytesOfText(text.substr(63, 100)));
  pieces.Update(BytesOfText(text.substr(163)));
  Check(Hex(pieces.Finish()) == Hash(text), kName, "the same text in uneven pieces gives the same digest");
  Check(Hex(hash.Finish()) == Hash(""), kName, "a hash that finished starts again");
}

void TestHmac() {
  Check(Mac(std::string(20, '\x0b'), "Hi There") == "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", kName,
        "RFC 4231 case 1");
  Check(Mac("Jefe", "what do ya want for nothing?") == "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", kName,
        "RFC 4231 case 2");
  Check(Mac(std::string(131, '\xaa'), "Test Using Larger Than Block-Size Key - Hash Key First") ==
            "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54",
        kName, "RFC 4231 case 6: a key longer than a block is hashed first");
  Check(Mac(std::string(64, 'k'), "m") == "3b7a8d453e76edb519238a515105a57508d0f169f480ebeee120a9e7803289fa", kName,
        "a key of exactly one block");
}

}  // namespace

int main() {
  TestKnownDigests();
  TestPaddingBoundaries();
  TestStreaming();
  TestHmac();
  return prvsly::test::Finish();
}
