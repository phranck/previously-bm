/**
 * @file span_writer_test.cpp
 * @brief Tests text written into a buffer the caller owns (`span_writer.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/span_writer.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <string>

namespace {

using prvsly::SpanWriter;
using prvsly::test::Check;

constexpr const char *kName = "span writer";

void TestText() {
  std::array<char, 8> buffer{};
  SpanWriter writer(buffer);
  Check(writer.Written().empty() && !writer.Failed(), kName, "a new writer has written nothing and has not failed");
  writer.Append("ab");
  writer.Append("");
  writer.Append("cd");
  Check(writer.Written() == "abcd" && !writer.Failed(), kName, "texts follow one another");
  writer.Append("efgh");
  Check(writer.Written() == "abcdefgh" && !writer.Failed(), kName, "a text that fills the buffer fits");
  writer.Append("i");
  Check(writer.Written() == "abcdefgh" && writer.Failed(), kName, "a text one byte too long is not written and fails the writer");
  writer.Append("");
  Check(writer.Failed() && writer.Written() == "abcdefgh", kName, "a failed writer stays failed");
}

void TestNoRoomForAnythingAfterAFailure() {
  std::array<char, 4> buffer{};
  SpanWriter writer(buffer);
  writer.Append("abcde");
  writer.Append("a");
  Check(writer.Written().empty() && writer.Failed(), kName, "a text that does not fit is written in no part, and a later one is refused");
}

void TestNumbers() {
  std::array<char, 40> buffer{};
  SpanWriter unsigned_writer(buffer);
  unsigned_writer.AppendUnsigned(0);
  unsigned_writer.Append(",");
  unsigned_writer.AppendUnsigned(std::numeric_limits<std::uint64_t>::max());
  Check(unsigned_writer.Written() == "0,18446744073709551615", kName, "unsigned numbers, the smallest and the largest");

  std::array<char, 48> other{};
  SpanWriter signed_writer(other);
  signed_writer.AppendSigned(-1);
  signed_writer.Append(",");
  signed_writer.AppendSigned(std::numeric_limits<std::int64_t>::min());
  signed_writer.Append(",");
  signed_writer.AppendSigned(std::numeric_limits<std::int64_t>::max());
  Check(signed_writer.Written() == "-1,-9223372036854775808,9223372036854775807", kName, "signed numbers, the most negative and the largest");

  std::array<char, 3> small{};
  SpanWriter narrow(small);
  narrow.AppendUnsigned(1234);
  Check(narrow.Failed() && narrow.Written().empty(), kName, "a number that does not fit fails the writer");
}

void TestFail() {
  std::array<char, 8> buffer{};
  SpanWriter writer(buffer);
  writer.Append("ab");
  writer.Fail();
  writer.Append("c");
  Check(writer.Failed() && writer.Written() == "ab", kName, "a writer failed by its user writes nothing more");
}

}  // namespace

int main() {
  TestText();
  TestNoRoomForAnythingAfterAFailure();
  TestNumbers();
  TestFail();
  return prvsly::test::Finish();
}
