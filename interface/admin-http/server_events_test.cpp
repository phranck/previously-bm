/**
 * @file server_events_test.cpp
 * @brief Tests the bytes of a Server-Sent Events stream (`server_events.hpp`): the retry line and an event of a kind carrying one line of data, and what does not fit.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/server_events.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <string>

namespace {

using prvsly::http::WriteEvent;
using prvsly::http::WriteEventRetry;
using prvsly::test::Check;

constexpr const char *kName = "server events";

void TestRetry() {
  std::array<char, 32> buffer{};
  const std::size_t bytes = WriteEventRetry(2000, buffer);
  Check(std::string(buffer.data(), bytes) == "retry: 2000\n\n", kName, "the retry line");
  std::array<char, 12> small{};
  Check(WriteEventRetry(2000, small) == 0, kName, "a retry line that does not fit is not written");
}

void TestEvent() {
  std::array<char, 64> buffer{};
  const std::size_t bytes = WriteEvent("rest", R"({"load":1})", buffer);
  Check(std::string(buffer.data(), bytes) == "event: rest\ndata: {\"load\":1}\n\n", kName, "an event of a kind with its data");
  std::array<char, 30> exact{};
  Check(WriteEvent("rest", R"({"load":1})", exact) == 30, kName, "an event that fills the buffer is written");
  std::array<char, 29> small{};
  Check(WriteEvent("rest", R"({"load":1})", small) == 0, kName, "an event one byte too long is not written");
  Check(WriteEvent("rest", "a\nb", buffer) == 0, kName, "data with a line end is refused, since it would end the event");
  Check(WriteEvent("re\nst", "{}", buffer) == 0, kName, "so is a kind with one");
}

}  // namespace

int main() {
  TestRetry();
  TestEvent();
  return prvsly::test::Finish();
}
