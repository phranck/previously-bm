//
// shared_register_threads_test.cpp
//
// Tests the atomic access to the NeXTdimension's shared registers
// (emulator/previous/dimension/shared_register.hpp) with two threads on the
// host as the 68040's core and the i860's. On one thread each call gives
// what the plain operation it replaces gives. With two, one thread writes a
// register whole while the other sets and clears a bit, as the 68040 writes
// the memory controller's csr0 while the i860 marks its blanks there, and
// two threads set and clear a bit each, as both cores do with the NBIC's
// intstatus and remInter. No store and no bit is lost, and ThreadSanitizer,
// which the test is built with, reports any access that is not atomic as a
// data race.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/dimension/shared_register.hpp"

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <latch>
#include <thread>

namespace {

using prvsly::dimension::ClearRegisterBits;
using prvsly::dimension::LoadRegister;
using prvsly::dimension::RegisterValue;
using prvsly::dimension::SetRegisterBits;
using prvsly::dimension::SharedRegister;
using prvsly::dimension::StoreRegister;
using prvsly::test::Check;

/// The rounds each thread runs: `100000`, each a few atomic steps.
constexpr int kRounds = 100000;
/// The threads that start together: `2`, the 68040's core and the i860's.
constexpr std::ptrdiff_t kThreads = 2;
/// A register's value before a test changes it: `0xA5`, alternate bits set.
constexpr unsigned kInitial = 0xA5U;
/// Bits a test sets and clears on one thread: `0x3C`, two of them set in `kInitial` and two clear.
constexpr unsigned kSomeBits = 0x3CU;
/// What a test stores whole on one thread: `0x5A`, every bit of `kInitial` changed.
constexpr unsigned kWhole = 0x5AU;
/// The bit only the storing thread changes, as the 68040 its reset bit: `0x1`, bit 0.
constexpr unsigned kOwnBit = 0x1U;
/// The bit only the other thread sets and clears, as the i860 a blank bit: `0x2`, bit 1.
constexpr unsigned kBlankBit = 0x2U;
/// Where the storing thread's count of its stores sits in the register: from bit `2` up.
constexpr unsigned kCountShift = 2U;
/// The bit the second of two bit-changing threads owns, as the NBIC's interrupt bit: `0x80`, bit 7.
constexpr unsigned kOtherBit = 0x80U;

/**
 * @brief Checks on one thread that each call leaves the value the plain
 *        operation it replaces leaves, and that a set and a clear return
 *        what the register held before.
 * @tparam Register The register's type, `volatile` or not.
 * @param name The register it stands for, for the checks' lines.
 */
template <SharedRegister Register>
void TestOneThread(const char *name) {
  using Value = RegisterValue<Register>;
  constexpr auto initial = static_cast<Value>(kInitial);
  constexpr auto bits = static_cast<Value>(kSomeBits);
  constexpr auto whole = static_cast<Value>(kWhole);
  Value plain = initial;
  Register shared = initial;
  bool same = LoadRegister(shared) == plain;
  plain = static_cast<Value>(plain | bits);
  same = same && SetRegisterBits(shared, bits) == initial && LoadRegister(shared) == plain;
  const Value before_clear = plain;
  plain = static_cast<Value>(plain & static_cast<Value>(~bits));
  same = same && ClearRegisterBits(shared, bits) == before_clear && LoadRegister(shared) == plain;
  plain = whole;
  StoreRegister(shared, whole);
  same = same && LoadRegister(shared) == plain;
  Check(same, name, "on one thread, a load, a set, a clear and a store give what the plain operations give");
}

/**
 * @brief One thread stores the register whole, with a count of its stores
 *        and its own bit, and clears its bit again, while another sets and
 *        clears a bit of its own, `kRounds` times each; neither loses what
 *        the other wrote.
 *
 * The storing thread reads its count back with its bit cleared after every
 * round, which a write of the other thread from before its store would undo.
 * The other thread reads its bit back after each set: only a store clears
 * it, and every store changes the count, so the bit gone with the count
 * unchanged is a set the storing thread lost. After each clear its bit is
 * `0`, since the stores carry it as `0`.
 *
 * @tparam Register The register's type, `volatile` or not, wide enough for
 *         the count to reach `kRounds` without wrapping.
 * @param name The register it stands for, for the checks' lines.
 */
template <SharedRegister Register>
void TestStoreAgainstBits(const char *name) {
  using Value = RegisterValue<Register>;
  Register reg = 0;
  int lost_stores = 0;
  int lost_bits = 0;
  std::latch start{kThreads};
  std::thread storing([&] {
    start.arrive_and_wait();
    for (int round = 1; round <= kRounds; ++round) {
      const auto count = static_cast<Value>(round);
      StoreRegister(reg, static_cast<Value>((count << kCountShift) | kOwnBit));
      ClearRegisterBits(reg, kOwnBit);
      const Value now = LoadRegister(reg);
      if ((now >> kCountShift) != count || (now & kOwnBit) != 0) {
        ++lost_stores;
      }
    }
  });
  std::thread blanking([&] {
    start.arrive_and_wait();
    for (int round = 0; round < kRounds; ++round) {
      const Value before = SetRegisterBits(reg, kBlankBit);
      const Value set = LoadRegister(reg);
      if ((set & kBlankBit) == 0 && (set >> kCountShift) == (before >> kCountShift)) {
        ++lost_bits;
      }
      ClearRegisterBits(reg, kBlankBit);
      if ((LoadRegister(reg) & kBlankBit) != 0) {
        ++lost_bits;
      }
    }
  });
  storing.join();
  blanking.join();
  Check(lost_stores == 0, name, "100000 whole stores against a bit set and cleared: no bit change undoes a store");
  Check(lost_bits == 0, name, "and no change of the storing thread's own bit loses a set or cleared bit of the other");
}

/**
 * @brief Two threads each set and clear a bit of their own, `kRounds` times,
 *        and each finds its bit as it left it every time.
 * @tparam Register The register's type, `volatile` or not.
 * @param name The register it stands for, for the check's line.
 */
template <SharedRegister Register>
void TestBitsAgainstBits(const char *name) {
  using Value = RegisterValue<Register>;
  Register reg = 0;
  int lost_first = 0;
  int lost_second = 0;
  std::latch start{kThreads};
  const auto toggle = [&reg, &start](Value bit, int &lost) {
    start.arrive_and_wait();
    for (int round = 0; round < kRounds; ++round) {
      SetRegisterBits(reg, bit);
      if ((LoadRegister(reg) & bit) == 0) {
        ++lost;
      }
      ClearRegisterBits(reg, bit);
      if ((LoadRegister(reg) & bit) != 0) {
        ++lost;
      }
    }
  };
  std::thread first([&] { toggle(static_cast<Value>(kBlankBit), lost_first); });
  std::thread second([&] { toggle(static_cast<Value>(kOtherBit), lost_second); });
  first.join();
  second.join();
  Check(lost_first == 0 && lost_second == 0, name, "two threads set and clear a bit each 100000 times, and neither loses one");
}

}  // namespace

int main() {
  TestOneThread<std::uint8_t>("intstatus, std::uint8_t");
  TestOneThread<std::uint32_t>("csr0, std::uint32_t");
  TestOneThread<volatile std::uint32_t>("remInter, volatile std::uint32_t");
  TestStoreAgainstBits<std::uint32_t>("csr0, std::uint32_t");
  TestBitsAgainstBits<std::uint8_t>("intstatus, std::uint8_t");
  TestBitsAgainstBits<volatile std::uint32_t>("remInter, volatile std::uint32_t");
  return prvsly::test::Finish();
}
