/**
 * @file fixture_transport_test.cpp
 * @brief Exercise the test transport with a disposable P-256 public test vector.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#include "boards/raspberry-pi/admin/fixture_transport.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"

#include <vector>

namespace {
constexpr auto kName = "offline boot transport";
using prvsly::test::Check;

std::vector<std::uint8_t> Decode(std::string_view hex) {
  std::vector<std::uint8_t> bytes(hex.size() / 2);
  Check(prvsly::ReadHex(hex, bytes), kName, "valid test vector");
  return bytes;
}

bool Request(prvsly::FixtureTransport &wire, std::string_view path) {
  constexpr auto host = "github.com";
  const auto address = wire.Resolve(host);
  const std::string request = "GET /phranck/previously-bm/releases/download/fixture/" + std::string{path} + " HTTP/1.1\r\n\r\n";
  const std::vector<std::uint8_t> bytes(request.begin(), request.end());
  return address && wire.Open(*address, host, 443, 1) && wire.Send(bytes);
}
std::string Response(prvsly::FixtureTransport &wire) {
  std::array<std::uint8_t, 3> buffer{};
  std::string answer;
  while (const auto count = wire.Receive(buffer)) {
    if (*count == 0 || answer.size() > 256) {
      break;
    }
    answer.append(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(*count));
  }
  return answer;
}
}  // namespace

int main() {
  const auto key = Decode("3059301306072a8648ce3d020106082a8648ce3d03010703420004471ffc90db1e831c5b4f248ab9bc9aebff745cf21ac81594c1eedbc85f262ab51186fc2555dfcdb6b5aecdcc5a5a895822cf0b957c60324c82275d2adb4d58e6");
  auto signature = Decode("3046022100c601214d09cfc32ac5099cf05f11dfbc41fe11f8b3b1ca3df2ec8adb3cab9507022100ba175fd21e5dcbacfa2e6235c7593de4e725b0d41eca7cf71b004d183b88adfe");
  const std::vector<std::uint8_t> sums{'S', 'U', 'M', 'S'};
  prvsly::admin::MemoryDiskStore card;
  card.files["/pvtest/public.der"] = std::string(key.begin(), key.end());
  card.files["/config.txt"] = "config";
  card.files["/cmdline.txt"] = "command";
  card.files["/pvtest/SHA256SUMS"] = "SUMS";
  prvsly::FixtureTransport wire(card, "24b6a5b34acb454012282d9f8b2350362ff823939aaf0036547441c909c4bd4b");
  Check(wire.Verifies(sums, signature), kName, "valid ECDSA only for the fixture");
  prvsly::ReleaseSignatureCheck production;
  Check(!production.Verifies(sums, signature), kName, "production rejects the test signer");
  signature.back() ^= 1U;
  Check(!wire.Verifies(sums, signature), kName, "changed signature refused");
  std::array<std::uint8_t, 3> buffer{};
  Check(Request(wire, "SHA256SUMS"), kName, "fixed URL");
  const auto answer = Response(wire);
  Check(answer == "HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nSUMS", kName, "bounded fragments");
  wire.Close();
  Check(Request(wire, "../config.txt") && !wire.Receive(buffer), kName, "no other paths");
  for (const auto *path : {"/config.txt", "/cmdline.txt", "/pvtest/public.der"}) {
    card.files.at(path).front() ^= 1;
    Check(!wire.Ready() && !Request(wire, "SHA256SUMS"), kName, "changed identity refused before transport");
    card.files.at(path).front() ^= 1;
  }
  const auto addr = wire.Resolve("api.github.com");
  const std::string list = "GET /repos/phranck/previously-bm/releases?per_page=16 HTTP/1.1\r\n\r\n";
  const std::vector<std::uint8_t> request(list.begin(), list.end());
  Check(addr && wire.Open(*addr, "api.github.com", 443, 1) && wire.Send(request) && !wire.Receive(buffer), kName, "missing release list fails closed");
  Check(wire.Open(*addr, "api.github.com", 443, 1) && !wire.Receive(buffer), kName, "empty request refused");
  const std::vector<std::uint8_t> oversized(4097);
  Check(!wire.Send(oversized), kName, "bounded request");
  card.files["/pvtest/releases.json"] = "reject";
  card.files["/pvtest/after.json"] = "promote";
  const auto read_list = [&]() {
    Check(wire.Open(*addr, "api.github.com", 443, 1) && wire.Send(request), kName, "list request");
    return Response(wire);
  };
  Check(read_list().ends_with("reject") && read_list().ends_with("reject"), kName, "repeated lookups keep the first list");
  wire.AfterRollback();
  Check(read_list().ends_with("promote") && read_list().ends_with("promote"), kName, "only reported rollback selects the second list");
  card.files.erase("/pvtest/after.json");
  Check(read_list().empty(), kName, "missing second list never retries the rejected version");
  card.declared_bytes["/config.txt"] = 8193;
  Check(!wire.Ready(), kName, "oversized settings");
  card.declared_bytes["/config.txt"] = 100;
  Check(!wire.Ready(), kName, "short settings read");
  card.files.erase("/pvtest/public.der");
  Check(!wire.Ready(), kName, "missing key");
  return prvsly::test::Finish();
}
