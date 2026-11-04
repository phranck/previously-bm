/**
 * @file json_bodies_test.cpp
 * @brief Tests the kept JSON bodies (`json_bodies.hpp`): a body reads back what was written, a body is held until its connection gives it back, however long that takes, and a body that does not fit is refused.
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
using prvsly::admin::JsonBody;
using prvsly::admin::kJsonBodiesMax;
using prvsly::admin::kJsonBodyBytesMax;
using prvsly::test::Check;

constexpr const char *kName = "json bodies";
constexpr std::size_t kPieceBytes = 4;

/**
 * @brief Reads a body whole, in pieces.
 * @param body The body.
 * @return Its bytes.
 */
std::string ReadAll(const JsonBody &body) {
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
  JsonBody *body = bodies.Take();
  Check(body != nullptr, kName, "a fresh set has a free body");
  prvsly::json::Writer &writer = body->Begin();
  writer.BeginObject();
  writer.Key("ok");
  writer.Bool(true);
  writer.EndObject();
  Check(body->Finish() && body->Size() == std::string_view("{\"ok\":true}").size(), kName, "the body ends as the JSON written");
  Check(ReadAll(*body) == "{\"ok\":true}", kName, "and reads back in pieces");
}

void TestABodyIsHeldUntilItsConnectionGivesItBack() {
  JsonBodies bodies;
  std::array<JsonBody *, kJsonBodiesMax> taken{};
  for (JsonBody *&body : taken) {
    body = bodies.Take();
    body->Begin().Null();
    Check(body->Finish(), kName, "each body ends");
  }
  Check(bodies.Take() == nullptr, kName, "with every body held, none is free");
  static_cast<void>(ReadAll(*taken.front()));
  Check(bodies.Take() == nullptr, kName, "a body read to its end is still held until its connection gives it back");
  taken.front()->Release();
  Check(bodies.Take() == taken.front(), kName, "a body given back is free again, and only that one");
}

void TestABodyGoingOutSlowlyIsHeldAsLongAsItTakes() {
  JsonBodies bodies;
  std::array<JsonBody *, kJsonBodiesMax> taken{};
  for (JsonBody *&body : taken) {
    body = bodies.Take();
    body->Begin().String("a body sent piece by piece");
    Check(body->Finish(), kName, "each body ends");
  }
  std::array<char, 1> first{};
  Check(taken.front()->Read(0, first) == 1, kName, "the first body's answer has begun to go out");
  Check(bodies.Take() == nullptr, kName, "and while its connection still sends it, no request takes it, however long it takes");
}

void TestABodyThatDoesNotFitIsRefused() {
  JsonBodies bodies;
  JsonBody *body = bodies.Take();
  prvsly::json::Writer &writer = body->Begin();
  const std::string text(kJsonBodyBytesMax, 'x');
  writer.String(text);
  Check(!body->Finish() && body->Size() == 0, kName, "a body larger than the room fails and holds nothing");
}

}  // namespace

int main() {
  TestABodyReadsBackWhatWasWritten();
  TestABodyIsHeldUntilItsConnectionGivesItBack();
  TestABodyGoingOutSlowlyIsHeldAsLongAsItTakes();
  TestABodyThatDoesNotFitIsRefused();
  return prvsly::test::Finish();
}
