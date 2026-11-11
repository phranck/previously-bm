//
// host_calls_test.cpp
//
// Tests what Previous's host.h asks of the machine
// (emulator/previous/host/host_calls.cpp) and its temporary files
// (temporary_file.cpp), against a clock, a sleep and a log of the test's
// own: a lock or a mutex taken twice is reported once and nothing else is,
// the atomics give what they held, a long sleep goes out in parts of a
// second and is added to the profile, the counter counts microseconds,
// Previous is told of the spare core where the machine has one, and a
// temporary file reads back what was written to it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/host/prefix.h"
#include "emulator/previous/profile/profile.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/spare_core.h"

#include <host.h>

#include <array>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <string_view>
#include <vector>

namespace {

using prvsly::test::Check;

double s_Now = 0.0;                     ///< The test's clock, in seconds.
std::vector<unsigned> s_Sleeps;         ///< Each prvsly_sleep_us() call's microseconds.
std::vector<std::string_view> s_Lines;  ///< What prvsly_log() was given.
int s_SpareCore = 0;                    ///< What prvsly_spare_core_available() answers: `0` for none, `1` for one.

/// The microseconds in a second.
constexpr double kMicrosecondsPerSecond = 1e6;

void TestLock() {
  const char *name = "lock";
  s_Lines.clear();
  lock_t lock = 0;
  host_lock(&lock);
  host_unlock(&lock);
  host_lock(&lock);
  Check(s_Lines.empty() && lock == 1, name, "a lock taken, given back and taken again says nothing");
  host_lock(&lock);
  Check(s_Lines.size() == 1, name, "taken while held, it is reported once");
  host_unlock(&lock);
  Check(lock == 0, name, "and given back");
}

void TestMutex() {
  const char *name = "mutex";
  s_Lines.clear();
  mutex_t *mutex = host_mutex_create();
  Check(mutex != nullptr, name, "a mutex is made");
  host_mutex_lock(mutex);
  host_mutex_unlock(mutex);
  host_mutex_lock(mutex);
  Check(s_Lines.empty(), name, "locked, unlocked and locked again says nothing");
  host_mutex_lock(mutex);
  Check(s_Lines.size() == 1, name, "locked while locked, it is reported once");
  host_mutex_unlock(mutex);
  host_mutex_destroy(mutex);
  host_mutex_lock(nullptr);
  host_mutex_unlock(nullptr);
  host_mutex_destroy(nullptr);
  Check(s_Lines.size() == 1, name, "NULL is left alone");
}

void TestAtomics() {
  const char *name = "atomics";
  atomic_int atomic{};
  Check(host_atomic_set(&atomic, 5) == 0 && atomic.value == 5, name, "set gives what it held");
  Check(host_atomic_add(&atomic, 3) == 5 && atomic.value == 8, name, "add gives what it held, and adds");
  Check(host_atomic_get(&atomic) == 8, name, "get reads what it holds");
  Check(host_atomic_cas(&atomic, 8, 11) == 1 && atomic.value == 11, name, "CAS replaces a matching value");
  Check(host_atomic_cas(&atomic, 8, 12) == 0 && atomic.value == 11, name, "CAS leaves a mismatching value alone");
  host_atomic_set(&atomic, INT_MAX);
  Check(host_atomic_add(&atomic, 1) == INT_MAX && atomic.value == INT_MIN, name, "past INT_MAX it wraps");
}

void TestSleep() {
  const char *name = "sleep";
  s_Sleeps.clear();
  (void)prvsly_profile_take(PRVSLY_PROFILE_SLEEP);
  host_sleep_us(2500000);
  Check(s_Sleeps == std::vector<unsigned>{1000000, 1000000, 500000}, name, "2.5 s goes out as 1 s, 1 s and 0.5 s");
  Check(prvsly_profile_take(PRVSLY_PROFILE_SLEEP) == 2.5, name, "and the time slept goes to the profile");
  host_sleep_us(0);
  Check(s_Sleeps.size() == 3, name, "no time is no sleep");
}

void TestCounter() {
  const char *name = "counter";
  s_Now = 1.5;
  Check(host_get_counter() == 1500000 && host_get_counter_frequency() == 1000000, name,
        "the counter counts microseconds since the start");
}

void TestCores() {
  const char *name = "cores";
  s_SpareCore = 0;
  Check(host_num_cpus() == 1, name, "without a spare core, Previous has the emulator's core alone");
  s_SpareCore = 1;
  Check(host_num_cpus() == 2, name, "with one, it has two, and gives the NeXTdimension's i860 its thread");
}

void TestTemporaryFile() {
  const char *name = "temporary file";
  std::FILE *file = tmpfile();
  Check(file != nullptr, name, "tmpfile() makes one");
  if (file == nullptr) {
    return;
  }
  constexpr std::string_view kText = "[Section]\nkey = value\n";
  std::array<char, kText.size()> read{};
  const bool written = std::fwrite(kText.data(), 1, kText.size(), file) == kText.size();
  std::rewind(file);
  const bool back = std::fread(read.data(), 1, read.size(), file) == read.size();
  Check(written && back && std::string_view{read.data(), read.size()} == kText, name, "it reads back what was written");
  Check(std::fclose(file) == 0, name, "and closes");
}

}  // namespace

extern "C" {

double prvsly_time() {
  return s_Now;
}

void prvsly_sleep_us(unsigned us) {
  s_Sleeps.push_back(us);
  s_Now += us / kMicrosecondsPerSecond;
}

void prvsly_log(const char *message) {
  s_Lines.emplace_back(message);
}

int prvsly_spare_core_available(void) {
  return s_SpareCore;
}

}  // extern "C"

int main() {
  TestLock();
  TestMutex();
  TestAtomics();
  TestSleep();
  TestCounter();
  TestCores();
  TestTemporaryFile();
  return prvsly::test::Finish();
}
