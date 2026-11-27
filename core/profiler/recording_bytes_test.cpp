//
// recording_bytes_test.cpp
//
// Tests of core/profiler/recording_bytes.hpp: a stopped recording reads as its header and then each core's
// records, whole or in pieces of any size, from where the records lie, and what a header could not describe is
// refused.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/profiler/recording.hpp"
#include "core/profiler/recording_bytes.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::profiler::CoreFigures;
using prvsly::profiler::Header;
using prvsly::profiler::HeldRuns;
using prvsly::profiler::kCoresMax;
using prvsly::profiler::kMarksMax;
using prvsly::profiler::RecordingBytes;
using prvsly::test::Check;

constexpr const char *kName = "recording bytes";

// Core 0's records lie across its room's end, in two runs, and core 1's in one. Every byte differs.
constexpr std::array<std::uint32_t, 3> kFirstRun{0x0403'0201, 0x0807'0605, 0x0C0B'0A09};
constexpr std::array<std::uint32_t, 2> kSecondRun{0x1413'1211, 0x1817'1615};
constexpr std::array<std::uint32_t, 4> kOtherCore{0x2423'2221, 0x2827'2625, 0x2C2B'2A29, 0x302F'2E2D};
// The words of both cores.
constexpr std::size_t kWords = kFirstRun.size() + kSecondRun.size() + kOtherCore.size();
// The recording's cores and its marks' names.
constexpr std::size_t kCores = 2;
constexpr std::array<std::string_view, 2> kMarks{"NeXT frame", "Admin request"};
// Sizes of the pieces a recording is read in: a byte, a size no word and no header field ends on, and a larger one.
constexpr std::array<std::size_t, 3> kPieces{1, 7, 64};

/** @brief A recording of two cores, as the test's own arrays hold it. */
struct Recording {
  /// The cores' figures, whose words held are the runs' words.
  std::array<CoreFigures, kCores> figures{{{.words_written = 5, .records_overwritten = 0, .words_held = 5},
                                           {.words_written = 9, .records_overwritten = 1, .words_held = 4}}};
  /// Core 0's two runs.
  HeldRuns first{std::span<const std::uint32_t>(kFirstRun), std::span<const std::uint32_t>(kSecondRun)};
  /// Core 1's, the second of them empty.
  HeldRuns second{std::span<const std::uint32_t>(kOtherCore), std::span<const std::uint32_t>()};
  /// Both cores' runs.
  std::array<HeldRuns, kCores> runs{first, second};

  /**
   * @brief The recording's header.
   * @return One over `figures` and `kMarks`.
   */
  [[nodiscard]] Header HeaderOf() const {
    return {.commit = "abc1234", .board = "Raspberry Pi 5", .clock_hz = 54'000'000, .period_us = 1000, .cores = figures, .marks = kMarks};
  }
};

/**
 * @brief What the recording reads as.
 * @param header Its header.
 * @return The header's bytes and then the words' bytes as they lie in memory, core 0's two runs first.
 */
std::string Expected(const Header &header) {
  std::array<std::byte, prvsly::profiler::kHeaderBytesMax> room{};
  std::string bytes;
  const auto append = [&bytes](std::span<const std::byte> part) {
    for (const std::byte byte : part) {
      bytes.push_back(std::to_integer<char>(byte));
    }
  };
  append(std::span<const std::byte>(room).first(prvsly::profiler::WriteHeader(header, room)));
  append(std::as_bytes(std::span(kFirstRun)));
  append(std::as_bytes(std::span(kSecondRun)));
  append(std::as_bytes(std::span(kOtherCore)));
  return bytes;
}

/**
 * @brief Reads a recording from its start in pieces of one size.
 * @param bytes The recording.
 * @param piece The size of a piece.
 * @return Everything it gave until a piece came back empty.
 */
std::string ReadInPieces(const RecordingBytes &bytes, std::size_t piece) {
  std::string all;
  std::string room(piece, '\0');
  for (std::size_t read = bytes.Read(0, room); read > 0; read = bytes.Read(all.size(), room)) {
    all.append(room.data(), read);
  }
  return all;
}

/** @brief A recording reads as its header and its cores' words, whole and in pieces. */
void TestReading() {
  const Recording recording;
  const Header header = recording.HeaderOf();
  const std::string expected = Expected(header);
  RecordingBytes bytes;
  Check(bytes.Size() == 0 && ReadInPieces(bytes, kPieces.back()).empty(), kName, "without a recording it is empty");
  Check(bytes.Assign(header, recording.runs) &&
            bytes.Size() == prvsly::profiler::HeaderBytes(kCores, kMarks.size()) + kWords * sizeof(std::uint32_t),
        kName, "a recording is as long as its header and its cores' words");
  std::string whole(expected.size() + 1, '\0');
  Check(bytes.Read(0, whole) == expected.size() && whole.substr(0, expected.size()) == expected, kName,
        "read whole it is the header and then each core's words as they lie in memory, a core's two runs in their order");
  for (const std::size_t piece : kPieces) {
    Check(ReadInPieces(bytes, piece) == expected, kName, "read in pieces it is the same bytes");
  }
  std::array<char, 4> room{};
  Check(bytes.Read(expected.size(), room) == 0 && bytes.Read(expected.size() + 1, room) == 0, kName,
        "a piece that starts at the end or after it is empty");
  Check(bytes.Read(expected.size() - 1, room) == 1 && room.front() == expected.back(), kName,
        "a piece that starts before the end and reaches past it holds what is left");
}

/** @brief What a header could not describe is refused, and nothing is held then. */
void TestRefusals() {
  const Recording recording;
  RecordingBytes bytes;
  Check(bytes.Assign(recording.HeaderOf(), recording.runs), kName, "the test's own recording is taken");

  Recording wrong;
  wrong.figures.front().words_held += 1;
  Check(!bytes.Assign(wrong.HeaderOf(), wrong.runs) && bytes.Size() == 0, kName,
        "a core whose runs are not the words its figures say is refused, and the recording held before is gone");

  Header fewer = recording.HeaderOf();
  fewer.cores = fewer.cores.first(1);
  Check(!bytes.Assign(fewer, recording.runs) && bytes.Size() == 0, kName, "a header of another number of cores than the runs is refused");

  const std::array<CoreFigures, kCoresMax + 1> many_figures{};
  const std::array<HeldRuns, kCoresMax + 1> many_runs{};
  Header many_cores = recording.HeaderOf();
  many_cores.cores = many_figures;
  Check(!bytes.Assign(many_cores, many_runs) && bytes.Size() == 0, kName, "more cores than a recording names are refused");

  const std::array<std::string_view, kMarksMax + 1> many_names{};
  Header many_marks = recording.HeaderOf();
  many_marks.marks = many_names;
  Check(!bytes.Assign(many_marks, recording.runs) && bytes.Size() == 0, kName, "more marks than a recording names are refused");

  const std::array<CoreFigures, kCoresMax> most_figures{};
  const std::array<HeldRuns, kCoresMax> most_runs{};
  const std::array<std::string_view, kMarksMax> most_names{};
  const Header most{.commit = "", .board = "", .clock_hz = 0, .period_us = 0, .cores = most_figures, .marks = most_names};
  Check(bytes.Assign(most, most_runs) && bytes.Size() == prvsly::profiler::kHeaderBytesMax, kName,
        "as many cores and marks as a recording names fit, and their header is the longest");
}

}  // namespace

int main() {
  TestReading();
  TestRefusals();
  return prvsly::test::Finish();
}
