//
// recording_fixture_test.cpp
//
// A recording made with the kernel's own writers, for the reader on the Mac (tests/pi/profiler_recording.py). Two
// cores write samples and marks into rings of their own, the first one past its room's end, so it gives records up
// and its records wrap, and the recording is read through RecordingBytes as a download reads it. Run without
// arguments it checks that the recording came out as its writers meant. Run with `--write PATH` it also writes the
// recording's bytes to PATH and every record it wrote, as JSON, to PATH.json, which
// tests/pi/profiler_recording_test.py holds the reader to.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/profiler/recording.hpp"
#include "core/profiler/recording_bytes.hpp"
#include "core/profiler/records.hpp"
#include "core/profiler/ring.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::profiler::CoreFigures;
using prvsly::profiler::GuestCpu;
using prvsly::profiler::Header;
using prvsly::profiler::HeldRuns;
using prvsly::profiler::kFramesMax;
using prvsly::profiler::kSampleFixedWords;
using prvsly::profiler::MarkRecord;
using prvsly::profiler::RecordingBytes;
using prvsly::profiler::RecordKind;
using prvsly::profiler::Ring;
using prvsly::profiler::SampleWords;
using prvsly::profiler::SealSample;
using prvsly::test::Check;

/// The name every check of this test reports under.
constexpr const char *kName = "recording fixture";
/// The option that asks for the recording in a file and its records as JSON beside it: `--write PATH`.
constexpr std::string_view kWriteOption = "--write";
/// The arguments with `--write PATH`: `3`, the program's name, the option and the path.
constexpr std::size_t kWriteArguments = 3;
/// What is appended to PATH for the file of the records as JSON: `.json`.
constexpr std::string_view kJsonSuffix = ".json";
/// The exit status for arguments the test does not take: `2`, as `tests/pi/testloop.py` exits for its usage.
constexpr int kExitUsage = 2;

/// The recording's cores: `2`, enough for one that wraps and one that does not.
constexpr std::size_t kCores = 2;
/// The core whose records outgrow its room: `0`.
constexpr std::size_t kWrappingCore = 0;
/// The core that emulates the m68k: `1`.
constexpr std::size_t kGuestCore = 1;
/// The words of each core's room: `64`, a power of two, so a ring uses all of it. Core 0's records outgrow it.
constexpr std::size_t kRoomWords = 64;
/// The rounds of records core 0 writes: `5`, over 120 words, about twice its room.
constexpr std::size_t kWrappingRounds = 5;
/// The samples core 1 writes before and after its instant mark: `2` each.
constexpr std::size_t kGuestSamplesAround = 2;

/// The first record's time: above 32 bits, so both of a time's words count.
constexpr std::uint64_t kFirstTicks = 0x0000'0001'2345'6789ULL;
/// The clock's counts from one record to the next: `54000`, a millisecond at `kClockHz`.
constexpr std::uint64_t kTicksApart = 54'000;
/// The clock's frequency the header names: `54000000`, the Pi 5's counter.
constexpr std::uint64_t kClockHz = 54'000'000;
/// The period the header names, in microseconds: `1000`.
constexpr std::uint32_t kPeriodUs = 1000;
/// The commit the header names.
constexpr std::string_view kCommit = "fixture";
/// The board the header names.
constexpr std::string_view kBoard = "Raspberry Pi 5";
/// The marks' names, by their identifiers.
constexpr std::array<std::string_view, 2> kMarks{"NeXT frame", "Admin request"};
/// The identifier of the mark that steps never overlap in: `0`, the first name.
constexpr std::uint8_t kFrameMark = 0;
/// The identifier of the mark whose steps run in lanes: `1`, the second name.
constexpr std::uint8_t kRequestMark = 1;
/// The lane the overlapping steps run in: `3`, any but `0`.
constexpr std::uint8_t kRequestLane = 3;
/// The lane of a step that never overlaps: `0`.
constexpr std::uint8_t kNoLane = 0;

/// The first of the kernel's code addresses the samples hold; each next one is `kCodeStep` further.
constexpr std::uint32_t kCodeBase = 0x0008'0000;
/// The distance from one code address to the next: `0x100`.
constexpr std::uint32_t kCodeStep = 0x0100;
/// The first of the m68k's addresses core 1's samples hold; each next one is `kGuestStep` further.
constexpr std::uint32_t kGuestBase = 0x0400'0000;
/// The distance from one m68k address to the next: `4`.
constexpr std::uint32_t kGuestStep = 4;
/// The return addresses of a sample in the middle of a chain: `3`.
constexpr std::size_t kSomeFrames = 3;

/** @brief One record as its writer was given it, which the JSON hands to the reader's test. */
struct Written {
  /// What the record is; a sample by default.
  RecordKind kind = RecordKind::Sample;
  /// The clock's count it carries; `0` by default.
  std::uint64_t ticks = 0;
  /// A sample's kernel program counter; `0` by default and for a mark.
  std::uint32_t pc = 0;
  /// A sample's link register; `0` by default and for a mark.
  std::uint32_t lr = 0;
  /// A sample's emulated CPU's program counter; `0` by default, for a mark and where the core runs none.
  std::uint32_t guest_pc = 0;
  /// A sample's return addresses, the innermost first; none by default and for a mark.
  std::vector<std::uint32_t> frames;
  /// A mark's identifier; `0` by default and for a sample.
  std::uint8_t mark = 0;
  /// A mark's lane; `0` by default and for a sample.
  std::uint8_t lane = 0;
};

/** @brief One core's ring, over a room of its own, and the records written into it. */
struct CoreRecording {
  /** @brief An empty ring over the room. */
  CoreRecording() = default;
  CoreRecording(const CoreRecording &) = delete;
  CoreRecording &operator=(const CoreRecording &) = delete;
  CoreRecording(CoreRecording &&) = delete;
  CoreRecording &operator=(CoreRecording &&) = delete;
  ~CoreRecording() = default;

  /// The ring's room; all `0` at first.
  std::array<std::uint32_t, kRoomWords> room{};
  /// The ring over `room`, which it never leaves.
  Ring ring{std::span<std::uint32_t>(room)};
  /// Every record written, the oldest first, those the ring gave up included; none at first.
  std::vector<Written> written;
  /// The CPU the core emulates; none by default.
  GuestCpu guest = GuestCpu::None;
  /// Whether every write was taken; `true` until one is refused.
  bool all_taken = true;
};

/**
 * @brief Writes a sample into a core's ring and remembers it.
 * @param core The core.
 * @param written What the sample holds; its kind is a sample.
 */
void WriteSample(CoreRecording &core, const Written &written) {
  SampleWords words{};
  std::ranges::copy(written.frames, std::span<std::uint32_t>(words).subspan(kSampleFixedWords).begin());
  core.all_taken = core.ring.Write(SealSample(words, written.frames.size(),
                                              {.ticks = written.ticks, .pc = written.pc, .lr = written.lr, .guest_pc = written.guest_pc})) &&
                   core.all_taken;
  core.written.push_back(written);
}

/**
 * @brief Writes a mark into a core's ring and remembers it.
 * @param core The core.
 * @param written What the mark holds: its kind, time, identifier and lane.
 */
void WriteMark(CoreRecording &core, const Written &written) {
  core.all_taken = core.ring.Write(MarkRecord(written.kind, written.mark, written.lane, written.ticks)) && core.all_taken;
  core.written.push_back(written);
}

/**
 * @brief A run of return addresses.
 * @param count How many, at most `kFramesMax`.
 * @param first The innermost one; each next one is `kCodeStep` further.
 * @return The addresses.
 */
std::vector<std::uint32_t> Frames(std::size_t count, std::uint32_t first) {
  std::vector<std::uint32_t> frames;
  for (std::uint32_t address = first; frames.size() < count; address += kCodeStep) {
    frames.push_back(address);
  }
  return frames;
}

/**
 * @brief Writes both cores' records.
 *
 * Core 0 writes rounds of a step's begin, a sample without a frame record, one with a chain of `kSomeFrames`, a step
 * in a lane, a sample whose walk filled every place, and the step's end, so its ring gives the oldest up and its
 * records wrap. Core 1 emulates the m68k and writes samples around an instant mark, which fit its room.
 *
 * @param cores Both cores, written into here.
 */
void WriteRecords(std::array<CoreRecording, kCores> &cores) {
  std::uint64_t ticks = kFirstTicks;
  std::uint32_t code = kCodeBase;
  const auto next_ticks = [&ticks]() { return ticks += kTicksApart; };
  const auto next_code = [&code]() { return code += kCodeStep; };

  CoreRecording &wrapping = cores.at(kWrappingCore);
  for (std::size_t round = 0; round < kWrappingRounds; ++round) {
    WriteMark(wrapping, {.kind = RecordKind::MarkBegin, .ticks = next_ticks(), .mark = kFrameMark, .lane = kNoLane});
    WriteSample(wrapping, {.ticks = next_ticks(), .pc = next_code(), .lr = next_code()});
    WriteSample(wrapping, {.ticks = next_ticks(), .pc = next_code(), .lr = next_code(), .frames = Frames(kSomeFrames, next_code())});
    WriteMark(wrapping, {.kind = RecordKind::MarkBegin, .ticks = next_ticks(), .mark = kRequestMark, .lane = kRequestLane});
    WriteSample(wrapping, {.ticks = next_ticks(), .pc = next_code(), .lr = next_code(), .frames = Frames(kFramesMax, next_code())});
    WriteMark(wrapping, {.kind = RecordKind::MarkEnd, .ticks = next_ticks(), .mark = kRequestMark, .lane = kRequestLane});
    WriteMark(wrapping, {.kind = RecordKind::MarkEnd, .ticks = next_ticks(), .mark = kFrameMark, .lane = kNoLane});
  }

  CoreRecording &guest = cores.at(kGuestCore);
  guest.guest = GuestCpu::M68k;
  std::uint32_t guest_pc = kGuestBase;
  for (std::size_t sample = 0; sample < 2 * kGuestSamplesAround; ++sample) {
    if (sample == kGuestSamplesAround) {
      WriteMark(guest, {.kind = RecordKind::MarkInstant, .ticks = next_ticks(), .mark = kFrameMark, .lane = kNoLane});
    }
    guest_pc += kGuestStep;
    WriteSample(guest, {.ticks = next_ticks(), .pc = next_code(), .lr = next_code(), .guest_pc = guest_pc,
                        .frames = Frames(sample, next_code())});
  }
}

/**
 * @brief A number as JSON.
 * @param value The number.
 * @return Its decimal digits.
 */
std::string Number(std::uint64_t value) { return std::to_string(value); }

/**
 * @brief A text as JSON; the test's own texts hold no character JSON escapes.
 * @param text The text.
 * @return It in quotes.
 */
std::string Quoted(std::string_view text) { return "\"" + std::string(text) + "\""; }

/**
 * @brief A record as JSON.
 * @param written The record.
 * @return An object with its kind as `RecordKind`'s value and its time, and a sample's addresses or a mark's
 *         identifier and lane.
 */
std::string RecordJson(const Written &written) {
  std::string json = "{\"kind\":" + Number(static_cast<std::uint64_t>(written.kind)) + ",\"ticks\":" + Number(written.ticks);
  if (written.kind == RecordKind::Sample) {
    json += ",\"pc\":" + Number(written.pc) + ",\"lr\":" + Number(written.lr) + ",\"guest_pc\":" + Number(written.guest_pc) +
            ",\"frames\":[";
    for (std::size_t index = 0; index < written.frames.size(); ++index) {
      json += (index == 0 ? "" : ",") + Number(written.frames[index]);
    }
    json += "]";
  } else {
    json += ",\"mark\":" + Number(written.mark) + ",\"lane\":" + Number(written.lane);
  }
  return json + "}";
}

/**
 * @brief The recording as JSON, which the reader's test compares the reader's findings with.
 * @param header The recording's header.
 * @param cores Both cores.
 * @return An object with the header's fields and, for each core, its figures and every record it wrote.
 */
std::string RecordingJson(const Header &header, const std::array<CoreRecording, kCores> &cores) {
  std::string json = "{\"commit\":" + Quoted(header.commit) + ",\"board\":" + Quoted(header.board) +
                     ",\"clock_hz\":" + Number(header.clock_hz) + ",\"period_us\":" + Number(header.period_us) + ",\"marks\":[";
  for (std::size_t index = 0; index < header.marks.size(); ++index) {
    json += (index == 0 ? "" : ",") + Quoted(header.marks[index]);
  }
  json += "],\"cores\":[";
  for (std::size_t index = 0; index < cores.size(); ++index) {
    const CoreFigures &figures = header.cores[index];
    json += std::string(index == 0 ? "" : ",") + "{\"guest\":" + Number(static_cast<std::uint64_t>(figures.guest)) +
            ",\"words_written\":" + Number(figures.words_written) + ",\"records_overwritten\":" + Number(figures.records_overwritten) +
            ",\"words_held\":" + Number(figures.words_held) + ",\"records\":[";
    const std::vector<Written> &written = cores.at(index).written;
    for (std::size_t record = 0; record < written.size(); ++record) {
      json += (record == 0 ? "" : ",") + RecordJson(written[record]);
    }
    json += "]}";
  }
  return json + "]}\n";
}

/**
 * @brief Writes bytes to a file in place of what it held.
 * @param path The file.
 * @param bytes What it holds afterwards.
 * @return `true` once every byte is written.
 */
bool WriteFile(const std::string &path, std::string_view bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return file.good();
}

}  // namespace

int main(int argc, char **argv) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  const bool write = arguments.size() == kWriteArguments && arguments[1] == kWriteOption;
  if (!write && arguments.size() != 1) {
    std::printf("usage: recording_fixture_test [%s PATH]\n", kWriteOption.data());
    return kExitUsage;
  }

  std::array<CoreRecording, kCores> cores;
  WriteRecords(cores);
  Check(std::ranges::all_of(cores, [](const CoreRecording &core) { return core.all_taken; }), kName,
        "every record the cores wrote was taken");
  const Ring &wrapping = cores.at(kWrappingCore).ring;
  Check(wrapping.RecordsOverwritten() > 0 && !wrapping.Held().at(1).empty(), kName,
        "core 0 gave records up and its records wrap across its room's end");
  Check(cores.at(kGuestCore).ring.RecordsOverwritten() == 0, kName, "core 1 kept every record");

  std::array<CoreFigures, kCores> figures{};
  std::array<HeldRuns, kCores> runs{};
  std::size_t words_held = 0;
  for (std::size_t index = 0; index < kCores; ++index) {
    const CoreRecording &core = cores.at(index);
    figures.at(index) = {.words_written = core.ring.WordsWritten(),
                         .records_overwritten = core.ring.RecordsOverwritten(),
                         .words_held = static_cast<std::uint32_t>(core.ring.WordsHeld()),
                         .guest = core.guest};
    runs.at(index) = core.ring.Held();
    words_held += core.ring.WordsHeld();
  }
  const Header header{.commit = kCommit, .board = kBoard, .clock_hz = kClockHz, .period_us = kPeriodUs, .cores = figures, .marks = kMarks};
  RecordingBytes bytes;
  Check(bytes.Assign(header, runs) &&
            bytes.Size() == prvsly::profiler::HeaderBytes(kCores, kMarks.size()) + words_held * sizeof(std::uint32_t),
        kName, "the recording is its header and the words the cores hold");

  if (write) {
    std::string whole(bytes.Size(), '\0');
    const std::string path(arguments[2]);
    Check(bytes.Read(0, whole) == whole.size() && WriteFile(path, whole), kName, "the recording is written to the file named");
    Check(WriteFile(path + std::string(kJsonSuffix), RecordingJson(header, cores)), kName,
          "every record written is described beside it");
  }
  return prvsly::test::Finish();
}
