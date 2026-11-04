//
// query_number_test.cpp
//
// Tests how a value of a request's query is read as a whole number in a range
// (interface/admin-http/query_number.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-http/query_number.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::http::NumberRange;
using prvsly::http::QueryNumber;
using prvsly::test::Check;

constexpr const char *kName = "query";
constexpr NumberRange kSmall = {.minimum = 0, .maximum = 255};

void TestNumbers() {
  Check(QueryNumber("usage=4", "usage", kSmall) == 4 && QueryNumber("usage=0x2a", "usage", kSmall) == 42, kName, "a decimal number, or a hexadecimal one after 0x");
  Check(QueryNumber("dx=-3", "dx", {.minimum = -5, .maximum = 5}) == -3, kName, "a negative one");
  Check(!QueryNumber("usage=256", "usage", kSmall) && !QueryNumber("usage=-1", "usage", kSmall), kName, "not outside its range");
  Check(QueryNumber("usage=255", "usage", kSmall) == 255 && QueryNumber("usage=0", "usage", kSmall) == 0, kName, "but both ends of it");
  Check(!QueryNumber("", "usage", kSmall) && !QueryNumber("usage=", "usage", kSmall) && !QueryNumber("usage", "usage", kSmall), kName, "not a value that is missing or empty");
  Check(!QueryNumber("usage=4x", "usage", kSmall) && !QueryNumber("usage=+4", "usage", kSmall) && !QueryNumber("usage=0x", "usage", kSmall), kName, "not text that is not all a number");
  Check(!QueryNumber("usage=0000000000000004", "usage", kSmall) && QueryNumber("usage=000000000000004", "usage", kSmall) == 4, kName, "not a value of more than 15 characters, but one of 15");
}

}  // namespace

int main() {
  TestNumbers();
  return prvsly::test::Finish();
}
