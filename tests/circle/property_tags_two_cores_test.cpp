/**
 * @file property_tags_two_cores_test.cpp
 * @brief Checks that two cores asking the firmware at the same time through
 *        Circle's `CBcmPropertyTags` each get the answer to their own tag, also
 *        with objects made for early use, that a request the firmware refuses
 *        leaves the shared buffer free, and that an interrupt handler which
 *        asks on a core that is in a request is refused, while a call at
 *        interrupt level on a core in no request is answered.
 *
 * The test builds Circle's real `lib/bcmpropertytags.cpp` and calls it from
 * threads, which stand for cores (`CMultiCoreSupport::SetThisCore()`). Every
 * request goes through the one page `CMemorySystem::GetCoherentPage()` gives
 * (`tests/circle/property_stubs/`), as on the board. The firmware is this
 * file's `CBcmMailBox::WriteRead()`: it answers the request it finds in that
 * page, under a lock of its own as the mailbox's spin lock is. It can hold the
 * first caller until a second one arrives or waits for the lock that
 * `GetTags()` holds around the page, so a second core without that lock
 * writes its request while the first one waits for its answer. It can also
 * run an interrupt handler on the first caller's thread while that caller
 * waits for its answer, as an interrupt on the caller's core would.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "tests/circle/call_site.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/spinlock.h>
#include <circle/synchronize.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <mutex>
#include <string>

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
/// The core the tasks run on, and the one every thread stands for until it
/// says otherwise: `0`.
constexpr unsigned kTaskCore = 0;
/// A secondary core: `1`.
constexpr unsigned kSecondaryCore = 1;

/** @brief How the stand-in firmware behaves in one case; by default it answers at once. */
struct TCase {
  /// Whether the first caller waits for a second; default `false`.
  bool hold_first = false;
  /// Whether the next request is refused with `kCodeResponseFailure`; default `false`.
  bool refuse_next = false;
  /// Whether the next call answers another address than it was given; default `false`.
  bool wrong_address_next = false;
  /// Whether an interrupt handler runs on the first caller's thread while that caller waits for its answer
  /// (`Interrupt()`); default `false`.
  bool interrupt_first = false;
  /// The level the interrupt handler runs at: `IRQ_LEVEL`, the default, or `FIQ_LEVEL`.
  unsigned interrupt_level = IRQ_LEVEL;
};

/** @brief What the stand-in firmware does, and how far the callers are. */
struct TFirmware {
  /// The firmware's own lock, as the mailbox's spin lock; free at the start.
  std::mutex lock;
  /// Tells a waiting first caller, and the test, that a caller arrived.
  std::condition_variable arrived;
  /// The callers of `WriteRead()` since the last `Reset()`; default `0`.
  unsigned callers = 0;
  /// Whether a second caller found the lock around the page taken and waits
  /// for it (`NoteLockWait()`); default `false`.
  bool second_waits = false;
  /// How the firmware behaves in the current case; see `TCase`.
  TCase behavior;
};

/// The stand-in firmware; `Reset()` before each case.
TFirmware g_Firmware;

/** @brief What the interrupt handler of the last case saw (`Interrupt()`). */
struct TInterrupt {
  /// Whether the handler ran; default `false`.
  bool ran = false;
  /// What its call returned; default `TRUE`, which a refused call changes.
  boolean answered = TRUE;
  /// How many messages Circle logged during its call; default `0`.
  unsigned messages = 0;
};

/// What the interrupt handler of the last case saw; `Reset()` clears it.
TInterrupt g_Interrupt;

/**
 * @brief Starts a case: no callers yet, and how the firmware behaves.
 * @param behavior How the firmware behaves in this case.
 */
void Reset(const TCase &behavior) {
  const std::lock_guard<std::mutex> guard(g_Firmware.lock);
  g_Firmware.callers = 0;
  g_Firmware.second_waits = false;
  g_Firmware.behavior = behavior;
  g_Interrupt = TInterrupt{};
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
  if (g_Firmware.behavior.refuse_next) {
    g_Firmware.behavior.refuse_next = false;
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
 * @param early_use Whether the object is made for early use, `TRUE` or
 *        `FALSE`, as `CMemorySystem` makes its own.
 * @param core The core the calling thread stands for, `kTaskCore` or
 *        `kSecondaryCore`.
 * @param level The level the call runs at: `TASK_LEVEL`, or `IRQ_LEVEL` or
 *        `FIQ_LEVEL` for an interrupt handler or a task with its interrupts
 *        disabled.
 * @return The temperature in thousandths of a degree Celsius, or `0` if
 *         `GetTag()` failed.
 */
u32 AskTemperature(boolean early_use, unsigned core, unsigned level) {
  CMultiCoreSupport::SetThisCore(core);
  g_nExecutionLevel = level;
  CBcmPropertyTags tags(early_use);
  TPropertyTagTemperature tag{};
  tag.nTemperatureId = TEMPERATURE_ID;
  const boolean answered = tags.GetTag(PROPTAG_GET_TEMPERATURE, &tag, sizeof tag, sizeof tag.nTemperatureId);
  g_nExecutionLevel = TASK_LEVEL;
  return answered ? tag.nValue : 0;
}

/**
 * @brief Asks the firmware for the ARM clock, as a core would.
 * @param early_use Whether the object is made for early use, `TRUE` or
 *        `FALSE`.
 * @param core The core the calling thread stands for, `kTaskCore` or
 *        `kSecondaryCore`.
 * @return The clock in Hz, or `0` if `GetTag()` failed.
 */
u32 AskArmClock(boolean early_use, unsigned core) {
  CMultiCoreSupport::SetThisCore(core);
  CBcmPropertyTags tags(early_use);
  TPropertyTagClockRate tag{};
  tag.nClockId = CLOCK_ID_ARM;
  return tags.GetTag(PROPTAG_GET_CLOCK_RATE, &tag, sizeof tag, sizeof tag.nClockId) ? tag.nRate : 0;
}

/**
 * @brief The interrupt handler `WriteRead()` runs on the first caller's
 *        thread: it asks for the ARM clock at the case's level, after
 *        `MarkCallSite()`, and notes in `g_Interrupt` what came back and what
 *        Circle logged. At `IRQ_LEVEL` it calls `GetTag()`, at `FIQ_LEVEL`
 *        `GetTags()` with the tag's header filled in, so both ways in are
 *        refused. The caller does not hold `g_Firmware.lock`.
 */
void Interrupt() {
  const unsigned written = CLogger::Get()->Written();
  const unsigned level = g_Firmware.behavior.interrupt_level;
  g_nExecutionLevel = level;
  CBcmPropertyTags tags;
  TPropertyTagClockRate tag{};
  tag.nClockId = CLOCK_ID_ARM;
  boolean answered = FALSE;
  if (level == FIQ_LEVEL) {
    tag.Tag.nTagId = PROPTAG_GET_CLOCK_RATE;
    tag.Tag.nValueBufSize = sizeof tag - sizeof tag.Tag;
    tag.Tag.nValueLength = sizeof tag.nClockId;
    prvsly::test::MarkCallSite();
    answered = tags.GetTags(&tag, sizeof tag);
  } else {
    prvsly::test::MarkCallSite();
    answered = tags.GetTag(PROPTAG_GET_CLOCK_RATE, &tag, sizeof tag, sizeof tag.nClockId);
  }
  g_nExecutionLevel = TASK_LEVEL;
  g_Interrupt.ran = true;
  g_Interrupt.answered = answered;
  g_Interrupt.messages = CLogger::Get()->Written() - written;
}

/**
 * @brief Two cores ask at the same time: the second writes its request
 *        while the first waits for its answer. Each has to get its own, and
 *        the second is not refused, because its core is in no request.
 * @param early_use Whether both make their objects for early use, after the
 *        secondary cores have started, which the stand-in lock always stands
 *        for.
 * @param name The case's name, for the checks.
 */
void TestTwoCoresGetTheirOwnAnswers(boolean early_use, const char *name) {
  Reset({.hold_first = true});
  std::future<u32> first = std::async(std::launch::async, AskTemperature, early_use, kTaskCore, TASK_LEVEL);
  {
    std::unique_lock<std::mutex> lock(g_Firmware.lock);
    g_Firmware.arrived.wait_for(lock, kStuckAfter, [] { return g_Firmware.callers >= 1; });
  }
  std::future<u32> second = std::async(std::launch::async, AskArmClock, early_use, kSecondaryCore);
  const u32 temperature = Within(first, "the first core's request is stuck");
  const u32 clock = Within(second, "the second core's request is stuck");
  prvsly::test::Check(temperature == kTemperature, name, "the first core gets the temperature it asked for");
  prvsly::test::Check(clock == kArmClockHz, name, "the second core gets the clock it asked for");
}

/**
 * @brief A request the firmware refuses, and one whose mailbox answer names
 *        another address, fail, and leave the buffer free for the next core.
 */
void TestAFailedRequestFreesTheBuffer() {
  constexpr const char *kName = "failed request";
  Reset({.refuse_next = true});
  std::future<u32> refused = std::async(std::launch::async, AskTemperature, FALSE, kTaskCore, TASK_LEVEL);
  prvsly::test::Check(Within(refused, "a refused request is stuck") == 0, kName, "a refused request fails");
  std::future<u32> after_refusal = std::async(std::launch::async, AskArmClock, FALSE, kSecondaryCore);
  prvsly::test::Check(Within(after_refusal, "the request after a refused one is stuck") == kArmClockHz, kName,
                      "another core is answered after a refused request");

  Reset({.wrong_address_next = true});
  std::future<u32> wrong = std::async(std::launch::async, AskTemperature, FALSE, kTaskCore, TASK_LEVEL);
  prvsly::test::Check(Within(wrong, "a request with a wrong mailbox answer is stuck") == 0, kName,
                      "a request whose mailbox answer names another address fails");
  std::future<u32> after_wrong = std::async(std::launch::async, AskArmClock, FALSE, kSecondaryCore);
  prvsly::test::Check(Within(after_wrong, "the request after a wrong mailbox answer is stuck") == kArmClockHz, kName,
                      "another core is answered after a wrong mailbox answer");
}

/**
 * @brief An interrupt handler asks while its core waits for the answer to a
 *        request. Its call fails before it touches the buffer or the
 *        firmware, the interrupted request gets its own answer, and the next
 *        call on that core is answered. The refusal is logged once, naming
 *        the core and the place of the call: at `IRQ_LEVEL` by the refused
 *        call, at `FIQ_LEVEL`, where Circle's logger can't be used, by the
 *        interrupted request once it is done.
 * @param level The level the handler runs at, `IRQ_LEVEL` or `FIQ_LEVEL`.
 * @param name The case's name, for the checks.
 */
void TestInterruptOfARequestIsRefused(unsigned level, const char *name) {
  Reset({.interrupt_first = true, .interrupt_level = level});
  const unsigned written = CLogger::Get()->Written();
  std::future<u32> interrupted = std::async(std::launch::async, AskTemperature, FALSE, kTaskCore, TASK_LEVEL);
  const u32 temperature = Within(interrupted, "the interrupted request is stuck");
  prvsly::test::Check(g_Interrupt.ran, name, "the interrupt handler runs during the request");
  prvsly::test::Check(g_Interrupt.answered == FALSE, name, "the interrupt handler's call fails");
  prvsly::test::Check(temperature == kTemperature, name, "the interrupted request gets the temperature it asked for");
  {
    const std::lock_guard<std::mutex> guard(g_Firmware.lock);
    prvsly::test::Check(g_Firmware.callers == 1, name, "the refused call does not reach the firmware");
  }
  prvsly::test::Check(g_Interrupt.messages == (level == FIQ_LEVEL ? 0 : 1), name,
                      level == FIQ_LEVEL ? "the refused call logs nothing at FIQ_LEVEL"
                                         : "the refused call is logged at IRQ_LEVEL");
  const std::string message = CLogger::Get()->Last();
  prvsly::test::Check(CLogger::Get()->Written() == written + 1, name, "the refusal is logged once");
  prvsly::test::Check(message.find("refused") != std::string::npos && message.find("core 0") != std::string::npos,
                      name, "the message names the refusal and the core");
  prvsly::test::Check(prvsly::test::NamesCallSite(message), name, "the message names the place of the call");
  std::future<u32> after = std::async(std::launch::async, AskArmClock, FALSE, kTaskCore);
  prvsly::test::Check(Within(after, "the request after a refused interrupt is stuck") == kArmClockHz, name,
                      "the next call on the same core is answered");
  prvsly::test::Check(CLogger::Get()->Written() == written + 1, name, "and logs nothing");
}

/**
 * @brief A call at `IRQ_LEVEL` and one at `FIQ_LEVEL`, as from an interrupt
 *        handler or from a task with its interrupts disabled, are answered
 *        when their core is in no request, and log nothing.
 */
void TestInterruptLevelWithoutARequestIsAnswered() {
  constexpr const char *kName = "interrupt level without a request";
  Reset({});
  const unsigned written = CLogger::Get()->Written();
  std::future<u32> at_irq = std::async(std::launch::async, AskTemperature, FALSE, kTaskCore, IRQ_LEVEL);
  prvsly::test::Check(Within(at_irq, "a call at IRQ_LEVEL is stuck") == kTemperature, kName,
                      "a call at IRQ_LEVEL is answered");
  std::future<u32> at_fiq = std::async(std::launch::async, AskTemperature, FALSE, kSecondaryCore, FIQ_LEVEL);
  prvsly::test::Check(Within(at_fiq, "a call at FIQ_LEVEL is stuck") == kTemperature, kName,
                      "a call at FIQ_LEVEL is answered");
  prvsly::test::Check(CLogger::Get()->Written() == written, kName, "neither call logs anything");
}

}  // namespace

CBcmMailBox::CBcmMailBox(unsigned nChannel, boolean bEarlyUse) : m_nChannel(nChannel), m_bEarlyUse(bEarlyUse) {}

CBcmMailBox::~CBcmMailBox() = default;

/**
 * @brief The stand-in firmware: answers the request in the shared page under
 *        its own lock. In a case that asks for it, it first runs the
 *        interrupt handler on the first caller's thread (`Interrupt()`), or
 *        holds the first caller until a second caller arrives, one waits for
 *        the lock around the page (`NoteLockWait()`), or `kSecondCallerWait`
 *        passes.
 * @param nData The bus address of the page, as `GetTags()` passes it.
 * @return @p nData, or another address once `wrong_address_next` is set.
 */
u32 CBcmMailBox::WriteRead(unsigned nData) {
  std::unique_lock<std::mutex> lock(g_Firmware.lock);
  const unsigned caller = ++g_Firmware.callers;
  g_Firmware.arrived.notify_all();
  if (g_Firmware.behavior.interrupt_first && caller == 1) {
    g_Firmware.behavior.interrupt_first = false;
    lock.unlock();
    Interrupt();
    lock.lock();
  }
  if (g_Firmware.behavior.hold_first && caller == 1) {
    g_Firmware.arrived.wait_for(lock, kSecondCallerWait,
                                [] { return g_Firmware.callers >= 2 || g_Firmware.second_waits; });
  }
  if (g_Firmware.behavior.wrong_address_next) {
    g_Firmware.behavior.wrong_address_next = false;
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
  TestTwoCoresGetTheirOwnAnswers(FALSE, "two cores");
  TestTwoCoresGetTheirOwnAnswers(TRUE, "two cores with objects for early use");
  TestAFailedRequestFreesTheBuffer();
  TestInterruptLevelWithoutARequestIsAnswered();
  TestInterruptOfARequestIsRefused(IRQ_LEVEL, "interrupt at IRQ_LEVEL");
  TestInterruptOfARequestIsRefused(FIQ_LEVEL, "interrupt at FIQ_LEVEL");
  return prvsly::test::Finish();
}
