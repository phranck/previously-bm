/**
 * @file property_tags_two_cores_test.cpp
 * @brief Checks that two cores asking the firmware at the same time through
 *        Circle's `CBcmPropertyTags` each get the answer to their own tag, and
 *        that a request the firmware refuses leaves the shared buffer free.
 *
 * The test builds Circle's real `lib/bcmpropertytags.cpp` and calls it from
 * two threads, which stand for two cores. Every request goes through the one
 * page `CMemorySystem::GetCoherentPage()` gives
 * (`tests/circle/property_stubs/`), as on the board. The firmware is this
 * file's `CBcmMailBox::WriteRead()`: it answers the request it finds in that
 * page, under a lock of its own as the mailbox's spin lock is, and it holds
 * the first caller until a second one arrives or waits for the lock that
 * `GetTags()` holds around the page, so a second core without that lock writes
 * its request while the first one waits for its answer.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/memory.h>
#include <circle/spinlock.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <mutex>

namespace {

/// The SoC temperature the stand-in firmware reports, in thousandths of a
/// degree Celsius: `61000`.
constexpr u32 kTemperature = 61000;
/// The ARM clock the stand-in firmware reports, in Hz: `2400000000`.
constexpr u32 kArmClockHz = 2400000000;
/// What the firmware writes into `nCode` for an answered request:
/// `0x80000000`, `CODE_RESPONSE_SUCCESS` of `lib/bcmpropertytags.cpp`.
constexpr u32 kCodeResponseSuccess = 0x80000000;
/// What the firmware writes into `nCode` for a refused request:
/// `0x80000001`, `CODE_RESPONSE_FAILURE` of `lib/bcmpropertytags.cpp`.
constexpr u32 kCodeResponseFailure = 0x80000001;
/// Where `nCode` sits in the page: `4` bytes in, after `nBufferSize`
/// (`TPropertyBuffer` in `lib/bcmpropertytags.cpp`).
constexpr std::size_t kCodeOffset = 4;
/// Where the first tag sits in the page: `8` bytes in, after `nCode`.
constexpr std::size_t kTagsOffset = 8;
/// The values of the tags the test asks for: two words, an id and the value.
constexpr std::size_t kTagValueWords = 2;
/// How long the firmware holds the first caller at most for a second one: `1`
/// s, long enough for the second thread to start under the sanitizers. The
/// second caller arrives at the firmware, or with the lock in `GetTags()`
/// waits for that lock, which the lock's stand-in reports
/// (`g_pSpinLockWaitHook`), long before.
constexpr auto kSecondCallerWait = std::chrono::seconds(1);
/// How long a request may take before the test counts it as stuck: `10` s.
constexpr auto kStuckAfter = std::chrono::seconds(10);
/// How far off a wrong mailbox answer is from the address it was given:
/// `4`, one word.
constexpr u32 kWrongAddressStep = 4;

/** @brief What the stand-in firmware does, and how far the callers are. */
struct TFirmware {
  /// The firmware's own lock, as the mailbox's spin lock; free at the start.
  std::mutex lock;
  /// Tells a waiting first caller, and the test, that a caller arrived.
  std::condition_variable arrived;
  /// The callers of `WriteRead()` since the last `Reset()`; default `0`.
  unsigned callers = 0;
  /// Whether the first caller waits for a second; default `false`.
  bool hold_first = false;
  /// Whether a second caller found the lock around the page taken and waits
  /// for it (`NoteLockWait()`); default `false`.
  bool second_waits = false;
  /// Whether the next request is refused with `kCodeResponseFailure`;
  /// default `false`.
  bool refuse_next = false;
  /// Whether the next call answers another address than it was given;
  /// default `false`.
  bool wrong_address_next = false;
};

/// The stand-in firmware; `Reset()` before each case.
TFirmware g_Firmware;

/**
 * @brief Starts a case: no callers yet, and how the firmware behaves.
 * @param hold_first Whether the first caller waits for a second.
 * @param refuse_next Whether the next request is refused.
 * @param wrong_address_next Whether the next call answers a wrong address.
 */
void Reset(bool hold_first, bool refuse_next, bool wrong_address_next) {
  const std::lock_guard<std::mutex> guard(g_Firmware.lock);
  g_Firmware.callers = 0;
  g_Firmware.hold_first = hold_first;
  g_Firmware.second_waits = false;
  g_Firmware.refuse_next = refuse_next;
  g_Firmware.wrong_address_next = wrong_address_next;
}

/**
 * @brief Notes that a caller waits for a `CSpinLock` another holds, and tells
 *        a first caller the firmware holds; `g_pSpinLockWaitHook` in
 *        `tests/circle/stubs/circle/spinlock.h` calls it.
 */
void NoteLockWait() {
  const std::lock_guard<std::mutex> guard(g_Firmware.lock);
  g_Firmware.second_waits = true;
  g_Firmware.arrived.notify_all();
}

/**
 * @brief Answers the request in the shared page, as the firmware would:
 *        the temperature for `PROPTAG_GET_TEMPERATURE`, the ARM clock for
 *        `PROPTAG_GET_CLOCK_RATE`, and a refusal for any other tag or when
 *        `refuse_next` is set. The caller holds `g_Firmware.lock`.
 */
void AnswerPage() {
  u8 *page = CMemorySystem::Page().data();
  TPropertyTag tag{};
  u32 values[kTagValueWords] = {};
  std::memcpy(&tag, page + kTagsOffset, sizeof tag);
  std::memcpy(values, page + kTagsOffset + sizeof tag, sizeof values);
  u32 code = kCodeResponseSuccess;
  if (tag.nTagId == PROPTAG_GET_TEMPERATURE) {
    values[1] = kTemperature;
  } else if (tag.nTagId == PROPTAG_GET_CLOCK_RATE) {
    values[1] = kArmClockHz;
  } else {
    code = kCodeResponseFailure;
  }
  if (g_Firmware.refuse_next) {
    g_Firmware.refuse_next = false;
    code = kCodeResponseFailure;
  }
  // VALUE_LENGTH_RESPONSE is (1 << 31), an int; as a u32 it is the response bit.
  tag.nValueLength = static_cast<u32>(VALUE_LENGTH_RESPONSE) | static_cast<u32>(sizeof values);
  std::memcpy(page + kTagsOffset, &tag, sizeof tag);
  std::memcpy(page + kTagsOffset + sizeof tag, values, sizeof values);
  std::memcpy(page + kCodeOffset, &code, sizeof code);
}

/**
 * @brief Waits for a request on another thread, and stops the program if it
 *        is stuck, because a stuck thread can't be joined.
 * @param request The request.
 * @param what What a stuck request means, for the failure line.
 * @return What the request returned.
 */
u32 Within(std::future<u32> &request, const char *what) {
  if (request.wait_for(kStuckAfter) != std::future_status::ready) {
    prvsly::test::Check(false, "property tags", what);
    static_cast<void>(std::fflush(stdout));
    std::_Exit(EXIT_FAILURE);
  }
  return request.get();
}

/**
 * @brief Asks the firmware for the SoC temperature, as a core would.
 * @return The temperature in thousandths of a degree Celsius, or `0` if
 *         `GetTag()` failed.
 */
u32 AskTemperature() {
  CBcmPropertyTags tags;
  TPropertyTagTemperature tag{};
  tag.nTemperatureId = TEMPERATURE_ID;
  return tags.GetTag(PROPTAG_GET_TEMPERATURE, &tag, sizeof tag, sizeof tag.nTemperatureId) ? tag.nValue : 0;
}

/**
 * @brief Asks the firmware for the ARM clock, as a core would.
 * @return The clock in Hz, or `0` if `GetTag()` failed.
 */
u32 AskArmClock() {
  CBcmPropertyTags tags;
  TPropertyTagClockRate tag{};
  tag.nClockId = CLOCK_ID_ARM;
  return tags.GetTag(PROPTAG_GET_CLOCK_RATE, &tag, sizeof tag, sizeof tag.nClockId) ? tag.nRate : 0;
}

/**
 * @brief Two cores ask at the same time: the second writes its request
 *        while the first waits for its answer. Each has to get its own.
 */
void TestTwoCoresGetTheirOwnAnswers() {
  constexpr const char *kName = "two cores";
  Reset(true, false, false);
  std::future<u32> first = std::async(std::launch::async, AskTemperature);
  {
    std::unique_lock<std::mutex> lock(g_Firmware.lock);
    g_Firmware.arrived.wait_for(lock, kStuckAfter, [] { return g_Firmware.callers >= 1; });
  }
  std::future<u32> second = std::async(std::launch::async, AskArmClock);
  const u32 temperature = Within(first, "the first core's request is stuck");
  const u32 clock = Within(second, "the second core's request is stuck");
  prvsly::test::Check(temperature == kTemperature, kName, "the first core gets the temperature it asked for");
  prvsly::test::Check(clock == kArmClockHz, kName, "the second core gets the clock it asked for");
}

/**
 * @brief A request the firmware refuses, and one whose mailbox answer names
 *        another address, fail, and leave the buffer free for the next core.
 */
void TestAFailedRequestFreesTheBuffer() {
  constexpr const char *kName = "failed request";
  Reset(false, true, false);
  std::future<u32> refused = std::async(std::launch::async, AskTemperature);
  prvsly::test::Check(Within(refused, "a refused request is stuck") == 0, kName, "a refused request fails");
  std::future<u32> after_refusal = std::async(std::launch::async, AskArmClock);
  prvsly::test::Check(Within(after_refusal, "the request after a refused one is stuck") == kArmClockHz, kName,
                      "another core is answered after a refused request");

  Reset(false, false, true);
  std::future<u32> wrong = std::async(std::launch::async, AskTemperature);
  prvsly::test::Check(Within(wrong, "a request with a wrong mailbox answer is stuck") == 0, kName,
                      "a request whose mailbox answer names another address fails");
  std::future<u32> after_wrong = std::async(std::launch::async, AskArmClock);
  prvsly::test::Check(Within(after_wrong, "the request after a wrong mailbox answer is stuck") == kArmClockHz, kName,
                      "another core is answered after a wrong mailbox answer");
}

}  // namespace

CBcmMailBox::CBcmMailBox(unsigned nChannel, boolean bEarlyUse) : m_nChannel(nChannel), m_bEarlyUse(bEarlyUse) {}

CBcmMailBox::~CBcmMailBox() = default;

/**
 * @brief The stand-in firmware: answers the request in the shared page under
 *        its own lock, after holding the first caller of a case that asks for
 *        it until a second caller arrives, one waits for the lock around the
 *        page (`NoteLockWait()`), or `kSecondCallerWait` passes.
 * @param nData The bus address of the page, as `GetTags()` passes it.
 * @return @p nData, or another address once `wrong_address_next` is set.
 */
u32 CBcmMailBox::WriteRead(unsigned nData) {
  std::unique_lock<std::mutex> lock(g_Firmware.lock);
  const unsigned caller = ++g_Firmware.callers;
  g_Firmware.arrived.notify_all();
  if (g_Firmware.hold_first && caller == 1) {
    g_Firmware.arrived.wait_for(lock, kSecondCallerWait, [] { return g_Firmware.callers >= 2 || g_Firmware.second_waits; });
  }
  if (g_Firmware.wrong_address_next) {
    g_Firmware.wrong_address_next = false;
    return nData + kWrongAddressStep;
  }
  AnswerPage();
  return nData;
}

/**
 * @brief Runs the cases one after the other.
 * @return `0` if every check held, `1` otherwise.
 */
int main() {
  g_pSpinLockWaitHook = NoteLockWait;
  TestTwoCoresGetTheirOwnAnswers();
  TestAFailedRequestFreesTheBuffer();
  return prvsly::test::Finish();
}
