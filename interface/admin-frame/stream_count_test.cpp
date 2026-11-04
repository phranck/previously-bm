/**
 * @file stream_count_test.cpp
 * @brief Tests how many streams are counted (`stream_count.hpp`): per source, in all, and after one is given back.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/stream_count.hpp"
#include "core/testing/check.hpp"

#include <cstddef>

namespace {

using prvsly::admin::kStreamsInAll;
using prvsly::admin::kStreamsPerSource;
using prvsly::admin::SourceAddress;
using prvsly::admin::StreamCount;
using prvsly::test::Check;

constexpr const char *kName = "stream count";
constexpr SourceAddress kFirstSource = 100;
constexpr SourceAddress kSecondSource = 200;

/** @brief Takes streams for a source until it is refused. @return How many were counted. */
std::size_t TakeAll(StreamCount &streams, SourceAddress source) {
  std::size_t taken = 0;
  while (streams.Take(source)) {
    ++taken;
  }
  return taken;
}

void TestPerSource() {
  StreamCount streams;
  Check(TakeAll(streams, kFirstSource) == kStreamsPerSource, kName, "one source holds as many as are allowed per source");
  Check(streams.Take(kSecondSource), kName, "another source is not held back by it");
}

void TestInAll() {
  StreamCount streams;
  std::size_t taken = 0;
  for (SourceAddress source = 1; taken < kStreamsInAll; ++source) {
    taken += TakeAll(streams, source);
  }
  Check(taken == kStreamsInAll, kName, "all sources together hold as many as are allowed in all");
  Check(!streams.Take(kSecondSource), kName, "a source with none is refused when all are open");
}

void TestGivingBack() {
  StreamCount streams;
  const std::size_t taken = TakeAll(streams, kFirstSource);
  Check(!streams.Take(kFirstSource), kName, "refused at the limit");
  streams.GiveBack(kFirstSource);
  Check(streams.Take(kFirstSource) && !streams.Take(kFirstSource), kName, "one given back makes room for exactly one");
  streams.GiveBack(kSecondSource);
  Check(!streams.Take(kFirstSource), kName, "giving back a stream of a source that holds none changes nothing");
  for (std::size_t given = 0; given < taken; ++given) {
    streams.GiveBack(kFirstSource);
  }
  Check(TakeAll(streams, kFirstSource) == kStreamsPerSource, kName, "all given back, all can be taken again");
}

void TestGivingBackMakesRoomInAll() {
  StreamCount streams;
  SourceAddress source = 1;
  std::size_t taken = 0;
  while (taken < kStreamsInAll) {
    taken += TakeAll(streams, source++);
  }
  streams.GiveBack(1);
  Check(streams.Take(kSecondSource) && !streams.Take(kSecondSource + 1), kName, "a stream given back makes room for one from any source");
}

}  // namespace

int main() {
  TestPerSource();
  TestInAll();
  TestGivingBack();
  TestGivingBackMakesRoomInAll();
  return prvsly::test::Finish();
}
