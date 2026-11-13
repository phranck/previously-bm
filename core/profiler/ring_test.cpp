//
// ring_test.cpp
//
// Tests of core/profiler/ring.hpp and of the records in core/profiler/records.hpp: a record's head states its
// length, kind, mark and lane; a sample and a mark have their words where the layout says; a ring holds its records in
// order, gives the oldest up for a new one once it is full and counts them, hands its records out as two runs
// across the room's end, and refuses a record that cannot be stepped over later.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/profiler/records.hpp"
#include "core/profiler/ring.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using prvsly::profiler::kFramesMax;
using prvsly::profiler::kMarkWords;
using prvsly::profiler::kSampleFixedWords;
using prvsly::profiler::MarkRecord;
using prvsly::profiler::RecordHead;
using prvsly::profiler::RecordKind;
using prvsly::profiler::RecordWords;
using prvsly::profiler::Ring;
using prvsly::profiler::SampleWords;
using prvsly::test::Check;

constexpr const char *kRecords = "records";
constexpr const char *kRing = "ring";

// A time above 32 bits, so both of its words count.
constexpr std::uint64_t kTicks = 0x0000'0012'3456'789AULL;
// Addresses a sample holds: the kernel's program counter, the link register and the m68k's program counter.
constexpr std::uint32_t kPc = 0x0012'467C;
constexpr std::uint32_t kLr = 0x0012'4668;
constexpr std::uint32_t kGuestPc = 0x0400'1234;
// The first of a sample's return addresses; the next ones follow it one by one.
constexpr std::uint32_t kFirstFrame = 0x0013'F960;
// A mark's identifier and its lane, which differ in every bit.
constexpr std::uint8_t kMark = 0xA5;
constexpr std::uint8_t kLane = 0x5A;
// A room of sixteen words.
constexpr std::size_t kRoom = 16;
// A room that is no power of two, and the power of two below it, which a ring uses of it.
constexpr std::size_t kOddRoom = 12;
constexpr std::size_t kOddRoomUsed = 8;

/**
 * @brief A mark whose time tells it apart.
 * @param ticks The time.
 * @return The mark's words.
 */
prvsly::profiler::MarkWords Mark(std::uint64_t ticks) { return MarkRecord(RecordKind::MarkInstant, kMark, kLane, ticks); }

/**
 * @brief What a ring holds, as one run.
 * @param ring The ring.
 * @return Its two runs' words one after the other.
 */
std::vector<std::uint32_t> Words(const Ring &ring) {
  std::vector<std::uint32_t> words;
  for (const std::span<const std::uint32_t> run : ring.Held()) {
    words.insert(words.end(), run.begin(), run.end());
  }
  return words;
}

/**
 * @brief The times of the marks a ring holds, the oldest first.
 * @param ring A ring that holds marks alone.
 * @return Each mark's time.
 */
std::vector<std::uint64_t> Times(const Ring &ring) {
  const std::vector<std::uint32_t> words = Words(ring);
  std::vector<std::uint64_t> times;
  for (std::size_t at = 0; at + kMarkWords <= words.size(); at += RecordWords(words.at(at))) {
    times.push_back(prvsly::profiler::TicksOf(std::span<const std::uint32_t>(words).subspan(at, kMarkWords)));
  }
  return times;
}

/** @brief A head states the length, the kind, the mark and the lane, and a sample and a mark have their words in place. */
void TestRecords() {
  const std::uint32_t head = RecordHead(RecordKind::MarkEnd, kMarkWords, kMark, kLane);
  Check(RecordWords(head) == kMarkWords && prvsly::profiler::KindOf(head) == RecordKind::MarkEnd &&
            prvsly::profiler::MarkOf(head) == kMark && prvsly::profiler::LaneOf(head) == kLane,
        kRecords, "a head gives back its length, its kind, its mark and its lane");

  SampleWords words{};
  constexpr std::size_t kFrames = 3;
  for (std::size_t frame = 0; frame < kFrames; ++frame) {
    words.at(kSampleFixedWords + frame) = kFirstFrame + static_cast<std::uint32_t>(frame);
  }
  const std::span<const std::uint32_t> sample = prvsly::profiler::SealSample(words, kFrames, {.ticks = kTicks, .pc = kPc, .lr = kLr, .guest_pc = kGuestPc});
  Check(sample.size() == kSampleFixedWords + kFrames && RecordWords(sample.front()) == sample.size() &&
            prvsly::profiler::KindOf(sample.front()) == RecordKind::Sample && prvsly::profiler::MarkOf(sample.front()) == 0 &&
            prvsly::profiler::LaneOf(sample.front()) == 0,
        kRecords, "a sample is its fixed words and its return addresses, and its head says so");
  Check(prvsly::profiler::TicksOf(sample) == kTicks && sample[prvsly::profiler::kPcWord] == kPc &&
            sample[prvsly::profiler::kLrWord] == kLr && sample[prvsly::profiler::kGuestPcWord] == kGuestPc &&
            sample[kSampleFixedWords] == kFirstFrame && sample.back() == kFirstFrame + kFrames - 1,
        kRecords, "a sample holds its time, the three program counters and the return addresses in their order");

  const std::span<const std::uint32_t> deepest = prvsly::profiler::SealSample(words, kFramesMax + 1, {.ticks = kTicks, .pc = kPc, .lr = kLr});
  Check(deepest.size() == prvsly::profiler::kSampleWordsMax && RecordWords(deepest.front()) == deepest.size(), kRecords,
        "more return addresses than a sample holds count as the most it holds");

  const prvsly::profiler::MarkWords mark = MarkRecord(RecordKind::MarkBegin, kMark, kLane, kTicks);
  Check(RecordWords(mark.front()) == kMarkWords && prvsly::profiler::KindOf(mark.front()) == RecordKind::MarkBegin &&
            prvsly::profiler::MarkOf(mark.front()) == kMark && prvsly::profiler::LaneOf(mark.front()) == kLane &&
            prvsly::profiler::TicksOf(mark) == kTicks,
        kRecords, "a mark is its head, with its step and its lane, and its time");
}

/** @brief A ring holds its records in order, counts what it wrote, and starts again once cleared. */
void TestOrder() {
  std::array<std::uint32_t, kRoom> room{};
  Ring ring(room);
  Check(ring.WordsHeld() == 0 && ring.WordsWritten() == 0 && ring.RecordsOverwritten() == 0 && Words(ring).empty(), kRing,
        "empty at first");
  Check(ring.Write(Mark(1)) && ring.Write(Mark(2)) && ring.WordsHeld() == 2 * kMarkWords &&
            ring.WordsWritten() == 2 * kMarkWords,
        kRing, "it holds what was written, and counts the words");
  Check(Times(ring) == std::vector<std::uint64_t>{1, 2} && ring.Held().at(1).empty(), kRing,
        "the records come out in the order they went in, as one run while they do not wrap");
  ring.Clear();
  Check(ring.WordsHeld() == 0 && ring.WordsWritten() == 0 && ring.RecordsOverwritten() == 0 && Words(ring).empty(), kRing,
        "cleared, it holds nothing and has counted nothing");
}

/** @brief A full ring gives its oldest records up for a new one, counts them, and hands the rest out across its end. */
void TestWrap() {
  std::array<std::uint32_t, kRoom> room{};
  Ring ring(room);
  // Five marks take fifteen of the sixteen words.
  constexpr std::uint64_t kFitting = kRoom / kMarkWords;
  bool all = true;
  for (std::uint64_t time = 1; time <= kFitting; ++time) {
    all = all && ring.Write(Mark(time));
  }
  Check(all && ring.WordsHeld() == kFitting * kMarkWords && ring.RecordsOverwritten() == 0, kRing,
        "as many records as fit are all held");
  // The sixth needs three words where one is free, so the oldest goes, and it wraps around the room's end.
  Check(ring.Write(Mark(kFitting + 1)) && ring.RecordsOverwritten() == 1 && ring.WordsHeld() == kFitting * kMarkWords, kRing,
        "one more gives the oldest up and counts it");
  Check(Times(ring) == std::vector<std::uint64_t>{2, 3, 4, 5, 6} && !ring.Held().at(1).empty(), kRing,
        "the records still come out whole and in order, now as two runs");
  Check(ring.WordsWritten() == (kFitting + 1) * kMarkWords, kRing, "the words written count the record given up too");

  // A sample of ten words, where one word is free, needs the room of three more marks.
  SampleWords words{};
  constexpr std::size_t kFrames = 4;
  const std::span<const std::uint32_t> sample = prvsly::profiler::SealSample(words, kFrames, {.ticks = kTicks, .pc = kPc, .lr = kLr, .guest_pc = kGuestPc});
  constexpr std::uint64_t kMarksGivenUp = 3;
  Check(ring.Write(sample) && ring.RecordsOverwritten() == 1 + kMarksGivenUp, kRing,
        "a longer record gives up as many of the oldest as it needs");
  const std::vector<std::uint32_t> held = Words(ring);
  Check(held.size() == 2 * kMarkWords + sample.size() &&
            prvsly::profiler::KindOf(held.at(2 * kMarkWords)) == RecordKind::Sample && held.back() == sample.back(),
        kRing, "and follows the records that stayed");

  // A record as long as the room takes all of it.
  std::array<std::uint32_t, kRoom> whole{};
  whole.front() = RecordHead(RecordKind::Sample, kRoom, 0, 0);
  Check(ring.Write(whole) && ring.WordsHeld() == kRoom && Words(ring).front() == whole.front(), kRing,
        "a record as long as the room replaces everything");
}

/** @brief A ring names the time of its oldest record, also where that record lies across the room's end. */
void TestOldest() {
  std::array<std::uint32_t, kRoom> room{};
  Ring ring(room);
  Check(!ring.OldestTicks(), kRing, "a ring that holds nothing names no oldest time");
  static_cast<void>(ring.Write(Mark(kTicks)));
  Check(ring.OldestTicks() == kTicks, kRing, "the first record's time is the oldest, both of its words");
  // Ten marks in sixteen words leave the sixth as the oldest. It begins in the room's last word, so its time
  // lies in the first two.
  constexpr std::uint64_t kMarks = 10;
  constexpr std::uint64_t kAcrossTheEnd = 6;
  ring.Clear();
  for (std::uint64_t mark = 1; mark <= kMarks; ++mark) {
    static_cast<void>(ring.Write(Mark(kTicks + mark)));
  }
  Check(ring.OldestTicks() == kTicks + kAcrossTheEnd && !ring.Held().at(1).empty() && ring.Held().at(0).size() == 1, kRing,
        "the oldest record's time is read across the room's end");
}

/** @brief A ring refuses what it could not step over later, and stays as it was. */
void TestRefusals() {
  std::array<std::uint32_t, kRoom> room{};
  Ring ring(room);
  static_cast<void>(ring.Write(Mark(1)));
  std::array<std::uint32_t, kRoom + 1> larger{};
  larger.front() = RecordHead(RecordKind::Sample, larger.size(), 0, 0);
  Check(!ring.Write(larger), kRing, "a record larger than the room is refused");
  prvsly::profiler::MarkWords wrong = Mark(2);
  wrong.front() = RecordHead(RecordKind::MarkInstant, kMarkWords + 1, kMark, kLane);
  Check(!ring.Write(wrong), kRing, "a record whose head states another length is refused");
  Check(!ring.Write({}), kRing, "an empty record is refused");
  Check(Times(ring) == std::vector<std::uint64_t>{1} && ring.WordsWritten() == kMarkWords, kRing,
        "and the ring is as it was after each");

  Ring none;
  Check(!none.Write(Mark(1)) && none.WordsHeld() == 0 && Words(none).empty(), kRing, "a ring without room refuses every record");

  std::array<std::uint32_t, kOddRoom> odd{};
  Ring rounded(odd);
  std::array<std::uint32_t, kOddRoomUsed> fills{};
  fills.front() = RecordHead(RecordKind::Sample, kOddRoomUsed, 0, 0);
  std::array<std::uint32_t, kOddRoomUsed + 1> exceeds{};
  exceeds.front() = RecordHead(RecordKind::Sample, kOddRoomUsed + 1, 0, 0);
  Check(rounded.Write(fills) && !rounded.Write(exceeds), kRing, "a room that is no power of two is used up to the one below it");
}

}  // namespace

int main() {
  TestRecords();
  TestOrder();
  TestWrap();
  TestOldest();
  TestRefusals();
  Check(alignof(Ring) == prvsly::profiler::kCacheLineBytes && sizeof(Ring) == prvsly::profiler::kCacheLineBytes, kRing,
        "a ring is aligned to a cache line and fills one");
  return prvsly::test::Finish();
}
