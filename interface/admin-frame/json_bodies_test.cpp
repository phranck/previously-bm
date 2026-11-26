/**
 * @file json_bodies_test.cpp
 * @brief Tests the lent JSON bodies (`json_bodies.hpp`): a body reads back what was written, a body grows past the room it starts with, a read from the body's end on copies nothing, a body is held until its connection gives it back, however long that takes, and a body that fits no room is refused.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/json_bodies.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::JsonBodies;
using prvsly::admin::kJsonBodiesMax;
using prvsly::admin::kJsonBodyRoom;
using prvsly::admin::kJsonBodyRoomStart;
using prvsly::test::Check;

constexpr const char *kName = "json bodies";

/// How many bytes `ReadAll()` reads at a time: `4`, fewer than any body here, so every body is read in several pieces.
constexpr std::size_t kPieceBytes = 4;

/// The quotes a JSON string adds around its text: `2`.
constexpr std::size_t kQuoteBytes = 2;

/// A small room, so a value that fits none of its sizes is quick to write: from `16` bytes up to `64`.
constexpr prvsly::json::TextRoom kSmallRoom{.start = 16, .most = 64};

/**
 * @brief Reads a body whole, in pieces.
 * @param body The body.
 * @return Its bytes.
 */
std::string ReadAll(const prvsly::admin::BodySource &body) {
  std::string read;
  std::array<char, kPieceBytes> piece{};
  while (read.size() < body.Size()) {
    const std::size_t count = body.Read(read.size(), piece);
    if (count == 0) {
      break;
    }
    read.append(piece.data(), count);
  }
  return read;
}

void TestABodyReadsBackWhatWasWritten() {
  JsonBodies bodies;
  JsonBodies::Lease *lease = bodies.Take();
  Check(lease != nullptr, kName, "a fresh set has a free body");
  const bool written = lease->Held().Write(kJsonBodyRoom, [](prvsly::json::Writer &writer) {
    writer.BeginObject();
    writer.Key("ok");
    writer.Bool(true);
    writer.EndObject();
  });
  Check(written && lease->Size() == std::string_view("{\"ok\":true}").size(), kName, "the body ends as the JSON written");
  Check(ReadAll(*lease) == "{\"ok\":true}", kName, "and reads back in pieces");
}

void TestABodyGrowsPastTheRoomItStartsWith() {
  JsonBodies bodies;
  JsonBodies::Lease *lease = bodies.Take();
  const std::string text(kJsonBodyRoomStart, 'x');
  const bool written = lease->Held().Write(kJsonBodyRoom, [&text](prvsly::json::Writer &writer) { writer.String(text); });
  Check(written && lease->Size() == text.size() + kQuoteBytes, kName, "a value larger than the room it starts with fits once the room has grown");
  Check(ReadAll(*lease) == "\"" + text + "\"", kName, "and reads back whole");
}

void TestAReadFromTheEndOnCopiesNothing() {
  JsonBodies bodies;
  JsonBodies::Lease *lease = bodies.Take();
  Check(lease->Held().Write(kJsonBodyRoom, [](prvsly::json::Writer &writer) { writer.Null(); }), kName, "the body ends");
  std::array<char, kPieceBytes> piece{'a', 'b', 'c', 'd'};
  Check(lease->Read(lease->Size(), piece) == 0, kName, "a read that starts at the body's end copies nothing");
  Check(lease->Read(lease->Size() + 1, piece) == 0, kName, "nor does one that starts past it");
  Check(std::string_view(piece.data(), piece.size()) == "abcd", kName, "and neither touches where the piece would go");
}

void TestABodyIsHeldUntilItsConnectionGivesItBack() {
  JsonBodies bodies;
  std::array<JsonBodies::Lease *, kJsonBodiesMax> taken{};
  for (JsonBodies::Lease *&lease : taken) {
    lease = bodies.Take();
    Check(lease->Held().Write(kJsonBodyRoom, [](prvsly::json::Writer &writer) { writer.Null(); }), kName, "each body ends");
  }
  Check(bodies.Take() == nullptr, kName, "with every body held, none is free");
  static_cast<void>(ReadAll(*taken.front()));
  Check(bodies.Take() == nullptr, kName, "a body read to its end is still held until its connection gives it back");
  taken.front()->Release();
  Check(bodies.Take() == taken.front(), kName, "a body given back is free again, and only that one");
}

void TestABodyGoingOutSlowlyIsHeldAsLongAsItTakes() {
  JsonBodies bodies;
  std::array<JsonBodies::Lease *, kJsonBodiesMax> taken{};
  for (JsonBodies::Lease *&lease : taken) {
    lease = bodies.Take();
    Check(lease->Held().Write(kJsonBodyRoom, [](prvsly::json::Writer &writer) { writer.String("a body sent piece by piece"); }), kName, "each body ends");
  }
  std::array<char, 1> first{};
  Check(taken.front()->Read(0, first) == 1, kName, "the first body's answer has begun to go out");
  Check(bodies.Take() == nullptr, kName, "and while its connection still sends it, no request takes it, however long it takes");
}

void TestABodyThatFitsNoRoomIsRefused() {
  JsonBodies bodies;
  JsonBodies::Lease *lease = bodies.Take();
  const std::string text(kSmallRoom.most, 'x');
  const bool written = lease->Held().Write(kSmallRoom, [&text](prvsly::json::Writer &writer) { writer.String(text); });
  Check(!written && lease->Size() == 0, kName, "a body larger than the most room fails and holds nothing");
}

}  // namespace

int main() {
  TestABodyReadsBackWhatWasWritten();
  TestABodyGrowsPastTheRoomItStartsWith();
  TestAReadFromTheEndOnCopiesNothing();
  TestABodyIsHeldUntilItsConnectionGivesItBack();
  TestABodyGoingOutSlowlyIsHeldAsLongAsItTakes();
  TestABodyThatFitsNoRoomIsRefused();
  return prvsly::test::Finish();
}
