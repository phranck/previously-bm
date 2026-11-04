/**
 * @file shared_members_test.cpp
 * @brief Tests the members both answers give (`shared_members.hpp`): the model, the board and the memory, with and without a reading.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/shared_members.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace {

using prvsly::admin::MemoryReading;
using prvsly::json::Writer;
using prvsly::test::Check;

constexpr const char *kName = "shared members";
constexpr std::size_t kBufferBytes = 256;
constexpr std::uint32_t kTotalMb = 8192;
constexpr std::uint32_t kAvailableMb = 5000;

/** @brief Writes one object whose members a function writes. @param members Writes them. @return The JSON. */
template <typename Members>
std::string Object(Members members) {
  std::array<char, kBufferBytes> buffer{};
  Writer body(buffer);
  body.BeginObject();
  members(body);
  body.EndObject();
  return body.Failed() ? std::string("failed") : std::string(body.Written());
}

void TestTheModelIsTextOrNull() {
  Check(Object([](Writer &body) { prvsly::admin::WriteModel(body, "Raspberry Pi 5 Model B Rev 1.0"); }) == R"({"model":"Raspberry Pi 5 Model B Rev 1.0"})", kName,
        "a model that is known is written as text");
  Check(Object([](Writer &body) { prvsly::admin::WriteModel(body, {}); }) == R"({"model":null})", kName, "a machine that does not say is null, not an empty text");
}

void TestTheBoardIsItsNameOrNull() {
  Check(Object([](Writer &body) { prvsly::admin::WriteBoard(body, PRVSLY_BOARD_PI4); }) == R"({"board":"pi4"})", kName, "a board the page draws is written by its name");
  Check(Object([](Writer &body) { prvsly::admin::WriteBoard(body, PRVSLY_BOARD_OTHER); }) == R"({"board":null})", kName, "any other board is null");
}

void TestTheMemoryIsItsTwoFiguresOrNull() {
  Check(Object([](Writer &body) { prvsly::admin::WriteMemory(body, MemoryReading{.total_mb = kTotalMb, .available_mb = kAvailableMb}); }) ==
            R"({"memory":{"total_mb":8192,"available_mb":5000}})",
        kName, "the memory is the total and what is available, in megabytes");
  Check(Object([](Writer &body) { prvsly::admin::WriteMemory(body, std::nullopt); }) == R"({"memory":null})", kName, "a memory that cannot be read is null");
}

}  // namespace

int main() {
  TestTheModelIsTextOrNull();
  TestTheBoardIsItsNameOrNull();
  TestTheMemoryIsItsTwoFiguresOrNull();
  return prvsly::test::Finish();
}
