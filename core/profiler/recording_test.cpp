//
// recording_test.cpp
//
// Tests of core/profiler/recording.hpp: a header has every field at the offset its layout names, low byte first,
// a text is cut to its field or followed by NULs, and room that is too short gets nothing.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/profiler/recording.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using prvsly::profiler::CoreFigures;
using prvsly::profiler::GuestCpu;
using prvsly::profiler::Header;
using prvsly::profiler::HeaderBytes;
using prvsly::profiler::kCoreBytes;
using prvsly::profiler::kFixedBytes;
using prvsly::profiler::kTextBytes;
using prvsly::profiler::WriteHeader;
using prvsly::test::Check;

constexpr const char *kName = "recording";

// Where the layout puts each field.
constexpr std::size_t kVersionAt = 4;
constexpr std::size_t kLengthAt = 8;
constexpr std::size_t kCoresAt = 12;
constexpr std::size_t kMarksAt = 16;
constexpr std::size_t kPeriodAt = 20;
constexpr std::size_t kClockAt = 24;
constexpr std::size_t kCommitAt = 32;
constexpr std::size_t kBoardAt = 64;
constexpr std::size_t kFiguresAt = 96;
// Within one core's figures.
constexpr std::size_t kOverwrittenIn = 8;
constexpr std::size_t kHeldIn = 16;
constexpr std::size_t kGuestIn = 20;

// A clock above 32 bits and figures that fill their fields, so every byte counts.
constexpr std::uint64_t kClockHz = 0x0000'0001'0337'F980ULL;
constexpr std::uint32_t kPeriodUs = 1000;
constexpr std::uint64_t kWritten = 0x0102'0304'0506'0708ULL;
constexpr std::uint64_t kOverwritten = 0x1112'1314'1516'1718ULL;
constexpr std::uint32_t kHeld = 0x2122'2324;
// The fill of the room before a header is written, which no field holds.
constexpr std::byte kUntouched{0xEE};
// A room larger than the header in these tests.
constexpr std::size_t kRoom = 512;
constexpr unsigned kByteBits = 8;

/**
 * @brief A number as the layout stores it.
 * @param bytes The header.
 * @param at Where the number begins.
 * @param size How many bytes it has, `4` or `8`.
 * @return The number, read low byte first.
 */
std::uint64_t Number(std::span<const std::byte> bytes, std::size_t at, std::size_t size) {
  std::uint64_t number = 0;
  for (std::size_t index = 0; index < size; ++index) {
    number |= std::to_integer<std::uint64_t>(bytes[at + index]) << (index * kByteBits);
  }
  return number;
}

/**
 * @brief Whether a text field holds a text, followed by NULs to the field's end.
 * @param bytes The header.
 * @param at Where the field begins.
 * @param text The text expected, at most as long as the field.
 * @return `true` if every byte of the field is the text's character or, after the text, `NUL`.
 */
bool HoldsText(std::span<const std::byte> bytes, std::size_t at, std::string_view text) {
  for (std::size_t index = 0; index < kTextBytes; ++index) {
    const char expected = index < text.size() ? text[index] : '\0';
    if (std::to_integer<char>(bytes[at + index]) != expected) {
      return false;
    }
  }
  return true;
}

}  // namespace

int main() {
  static_assert(kFixedBytes == kFiguresAt, "the cores' figures begin where the fixed fields end");
  constexpr std::string_view kCommit = "cfccc368";
  constexpr std::string_view kBoard = "Raspberry Pi 5";
  // A name of forty characters, eight more than a field takes.
  constexpr std::string_view kLongName = "0123456789012345678901234567890123456789";
  const std::array<CoreFigures, 2> cores = {
      CoreFigures{.words_written = 1, .records_overwritten = 2, .words_held = 3, .guest = GuestCpu::None},
      CoreFigures{.words_written = kWritten, .records_overwritten = kOverwritten, .words_held = kHeld, .guest = GuestCpu::M68k}};
  const std::array<std::string_view, 2> marks = {"NeXT frame", kLongName};
  const Header header{.commit = kCommit, .board = kBoard, .clock_hz = kClockHz, .period_us = kPeriodUs, .cores = cores, .marks = marks};
  const std::size_t length = HeaderBytes(cores.size(), marks.size());
  Check(length == kFixedBytes + cores.size() * kCoreBytes + marks.size() * kTextBytes, kName,
        "a header is its fixed fields, each core's figures and each mark's name");

  std::array<std::byte, kRoom> room{};
  room.fill(kUntouched);
  const std::size_t written = WriteHeader(header, room);
  const std::span<const std::byte> bytes(room);
  Check(written == length && bytes[length] == kUntouched, kName, "it writes its length and nothing after it");
  Check(std::to_integer<char>(bytes[0]) == 'P' && std::to_integer<char>(bytes[1]) == 'R' &&
            std::to_integer<char>(bytes[2]) == 'V' && std::to_integer<char>(bytes[3]) == 'P',
        kName, "it begins with PRVP");
  Check(Number(bytes, kVersionAt, sizeof(std::uint32_t)) == prvsly::profiler::kFormatVersion &&
            Number(bytes, kLengthAt, sizeof(std::uint32_t)) == length,
        kName, "then the format's version and the header's length");
  Check(Number(bytes, kCoresAt, sizeof(std::uint32_t)) == cores.size() &&
            Number(bytes, kMarksAt, sizeof(std::uint32_t)) == marks.size() &&
            Number(bytes, kPeriodAt, sizeof(std::uint32_t)) == kPeriodUs &&
            Number(bytes, kClockAt, sizeof(std::uint64_t)) == kClockHz,
        kName, "the counts of cores and marks, the period and the clock's frequency");
  Check(HoldsText(bytes, kCommitAt, kCommit) && HoldsText(bytes, kBoardAt, kBoard), kName,
        "the commit and the board, each followed by NULs to its field's end");
  const std::size_t second = kFiguresAt + kCoreBytes;
  Check(Number(bytes, kFiguresAt, sizeof(std::uint64_t)) == 1 &&
            Number(bytes, second, sizeof(std::uint64_t)) == kWritten &&
            Number(bytes, second + kOverwrittenIn, sizeof(std::uint64_t)) == kOverwritten &&
            Number(bytes, second + kHeldIn, sizeof(std::uint32_t)) == kHeld &&
            Number(bytes, second + kGuestIn, sizeof(std::uint32_t)) == static_cast<std::uint32_t>(GuestCpu::M68k),
        kName, "each core's figures in the cores' order");
  const std::size_t names = kFiguresAt + cores.size() * kCoreBytes;
  Check(HoldsText(bytes, names, marks.front()) && HoldsText(bytes, names + kTextBytes, kLongName.substr(0, kTextBytes)), kName,
        "the marks' names in their order, a longer one cut to its field");

  std::array<std::byte, kRoom> small{};
  small.fill(kUntouched);
  Check(WriteHeader(header, std::span<std::byte>(small).first(length - 1)) == 0 &&
            std::all_of(small.begin(), small.end(), [](std::byte byte) { return byte == kUntouched; }),
        kName, "room one byte too short gets nothing");

  std::array<std::byte, kFixedBytes> least{};
  Check(WriteHeader(Header{}, least) == kFixedBytes && Number(least, kCoresAt, sizeof(std::uint32_t)) == 0 &&
            HoldsText(least, kCommitAt, ""),
        kName, "a header of no cores and no marks is its fixed fields, with empty texts");
  return prvsly::test::Finish();
}
