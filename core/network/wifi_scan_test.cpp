//
// wifi_scan_test.cpp
//
// Tests reading the Wi-Fi chip's scan results (core/network/wifi_scan.hpp)
// on messages built here with the fields where Linux's brcmfmac has them: a
// network's name, signal and need for a password, the strongest signal of
// a network heard twice, a full list, and messages or records too short or
// running past their end, which end the reading instead of being read.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/wifi_scan.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace {

using prvsly::AccessPoint;
using prvsly::test::Check;

/// Where the fields are, as wifi_scan.cpp reads them.
constexpr std::size_t kRecordsOffset = 12;
constexpr std::size_t kRecordCountOffset = 10;
constexpr std::size_t kRecordBytes = 128;
constexpr std::size_t kRecordLengthOffset = 4;
constexpr std::size_t kCapabilityOffset = 16;
constexpr std::size_t kSsidLengthOffset = 18;
constexpr std::size_t kSsidOffset = 19;
constexpr std::size_t kSignalOffset = 78;
/// The capability bit of a network that needs a password.
constexpr unsigned kPrivacy = 0x0010U;

/** @brief A network as a record describes it. */
struct Heard {
  std::string_view ssid;  ///< Its name.
  int signal;             ///< Its signal, in dBm.
  bool secure;            ///< Whether it needs a password.
};

/**
 * @brief Writes a little-endian field.
 * @param bytes Where.
 * @param offset Its place.
 * @param value Its value.
 * @param size Its bytes.
 */
void Put(std::vector<std::uint8_t> &bytes, std::size_t offset, unsigned value, std::size_t size) {
  for (std::size_t index = 0; index < size; ++index) {
    bytes.at(offset + index) = static_cast<std::uint8_t>(value >> (8 * index));
  }
}

/**
 * @brief A scan result message with one record for each network.
 * @param networks The networks.
 * @return The message.
 */
std::vector<std::uint8_t> Message(const std::vector<Heard> &networks) {
  std::vector<std::uint8_t> bytes(kRecordsOffset + kRecordBytes * networks.size());
  Put(bytes, kRecordCountOffset, static_cast<unsigned>(networks.size()), 2);
  for (std::size_t index = 0; index < networks.size(); ++index) {
    const std::size_t record = kRecordsOffset + kRecordBytes * index;
    const Heard &heard = networks.at(index);
    Put(bytes, record + kRecordLengthOffset, kRecordBytes, 4);
    Put(bytes, record + kCapabilityOffset, heard.secure ? kPrivacy : 0, 2);
    Put(bytes, record + kSsidLengthOffset, static_cast<unsigned>(heard.ssid.size()), 1);
    for (std::size_t letter = 0; letter < heard.ssid.size(); ++letter) {
      bytes.at(record + kSsidOffset + letter) = static_cast<std::uint8_t>(heard.ssid.at(letter));
    }
    Put(bytes, record + kSignalOffset, static_cast<unsigned>(heard.signal) & 0xFFFFU, 2);
  }
  return bytes;
}

void TestNetworks() {
  const char *name = "networks";
  std::array<AccessPoint, 4> found{};
  const std::vector<std::uint8_t> message = Message({{"CoffeeShop", -71, false}, {"Home", -48, true}});
  const std::size_t count = prvsly::AddScanResult(message, found, 0);
  Check(count == 2 && std::string_view{found.at(0).ssid.data()} == "CoffeeShop" && found.at(0).signal == -71 &&
            !found.at(0).secure,
        name, "an open network with its name and signal");
  Check(std::string_view{found.at(1).ssid.data()} == "Home" && found.at(1).signal == -48 && found.at(1).secure, name,
        "one that needs a password");
  const std::size_t again = prvsly::AddScanResult(Message({{"Home", -40, true}, {"Home", -90, true}}), found, count);
  Check(again == 2 && found.at(1).signal == -40, name, "a network heard again keeps its place and its strongest signal");
  const std::string_view longest = "A very long network name, 32 ch.";
  Check(prvsly::AddScanResult(Message({{longest, -60, false}, {"", -30, false}}), found, again) == 3 &&
            std::string_view{found.at(2).ssid.data()} == longest,
        name, "a name of 32 bytes fits; a record without a name is left out");
}

/** @brief Embedded NUL bytes neither truncate nor merge distinct network names. */
void TestEmbeddedNul() {
  constexpr char first_bytes[]{'A', '\0', 'B'};
  constexpr char second_bytes[]{'A', '\0', 'C'};
  const std::string_view first{first_bytes, sizeof first_bytes};
  const std::string_view second{second_bytes, sizeof second_bytes};
  std::array<AccessPoint, 4> found{};
  const std::size_t count = prvsly::AddScanResult(Message({{first, -60, false}, {second, -50, true}}), found, 0);
  Check(count == 2 && std::string_view{found.at(0).ssid.data(), first.size()} == first &&
            std::string_view{found.at(1).ssid.data(), second.size()} == second,
        "networks", "names with an embedded NUL keep every byte and remain distinct");
  Check(prvsly::AddScanResult(Message({{second, -40, true}}), found, count) == 2 && found.at(1).signal == -40,
        "networks", "the same full name strengthens its own signal alone");
}

void TestFull() {
  const char *name = "full";
  std::array<AccessPoint, 1> found{};
  Check(prvsly::AddScanResult(Message({{"One", -50, false}, {"Two", -40, false}}), found, 0) == 1 &&
            std::string_view{found.at(0).ssid.data()} == "One",
        name, "a full list takes no more");
}

void TestBroken() {
  const char *name = "broken";
  std::array<AccessPoint, 4> found{};
  std::vector<std::uint8_t> message = Message({{"One", -50, false}});
  message.pop_back();
  Check(prvsly::AddScanResult(message, found, 0) == 0, name, "a message shorter than a header and one record");
  std::vector<std::uint8_t> long_record = Message({{"One", -50, false}});
  Put(long_record, kRecordsOffset + kRecordLengthOffset, kRecordBytes + 1, 4);
  Check(prvsly::AddScanResult(long_record, found, 0) == 0, name, "a record running past the message's end");
  std::vector<std::uint8_t> short_record = Message({{"One", -50, false}});
  Put(short_record, kRecordsOffset + kRecordLengthOffset, kSignalOffset + 1, 4);
  Check(prvsly::AddScanResult(short_record, found, 0) == 0, name, "a record too short for its signal");
  std::vector<std::uint8_t> long_name = Message({{"One", -50, false}});
  Put(long_name, kRecordsOffset + kSsidLengthOffset, 200, 1);
  Check(prvsly::AddScanResult(long_name, found, 0) == 1 && std::string_view{found.at(0).ssid.data()} == "One", name,
        "a name's length past 32 is taken as 32, and nothing past the record is read");
  std::vector<std::uint8_t> too_many = Message({{"One", -50, false}});
  Put(too_many, kRecordCountOffset, 5, 2);
  std::array<AccessPoint, 4> fresh{};
  Check(prvsly::AddScanResult(too_many, fresh, 0) == 1, name, "a count of records past the message reads what is there");
}

}  // namespace

int main() {
  TestNetworks();
  TestEmbeddedNul();
  TestFull();
  TestBroken();
  return prvsly::test::Finish();
}
