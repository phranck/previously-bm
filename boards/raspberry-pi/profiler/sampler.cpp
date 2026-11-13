/**
 * @file sampler.cpp
 * @brief The Pi's profiler: see `sampler.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/profiler/sampler.hpp"

#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "core/profiler/frame_walk.hpp"
#include "core/profiler/records.hpp"
#include "host/profiler.hpp"

#include <circle/bcm2835int.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/sysconfig.h>

#include <algorithm>
#include <atomic>
#include <limits>
#include <memory>
#include <new>

/// The address after the kernel's last instruction, which Circle's linker script sets (`circle.ld`). Only its
/// address is read.
extern "C" const unsigned char _etext;  // NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the linker script names it

namespace prvsly::profiler {

namespace {

/// The virtual timer's place among a core's private interrupts: `11`, as Raspberry Pi's device trees for the Pi 4
/// and the Pi 5 give it. Circle names none for these boards.
constexpr unsigned kVirtualTimerPpi = 11;
/// The virtual timer's interrupt. It is private to a core, which enables it for itself.
constexpr unsigned kTimerIrq = GIC_PPI(kVirtualTimerPpi);
/// The inter-processor interrupt that tells a core to begin or to end its recording: Circle's first free one.
constexpr unsigned kControlIpi = IPI_USER;
/// The words of one core's ring: 2^20, which are 4 MiB. A sample has at most `kSampleWordsMax` words, so a ring
/// holds at least 47 seconds of samples at `kPeriodDefaultUs`.
constexpr std::size_t kRingWords = std::size_t{1} << 20U;
/// The microseconds in a second, which turn a period into counts of the counter.
constexpr std::uint64_t kMicrosecondsPerSecond = 1'000'000;
/// A start or a stop waits for the cores' answers for one second divided by this: a tenth of a second. A core
/// answers in its next interrupt, which comes within microseconds unless the core has stopped.
constexpr std::uint64_t kAnswerWaitsPerSecond = 10;
/// `CNTV_CTL_EL0` for a timer that runs and interrupts: its `ENABLE` bit alone.
constexpr std::uint64_t kTimerOn = 1;
/// `CNTV_CTL_EL0` for a timer that is off.
constexpr std::uint64_t kTimerOff = 0;

/**
 * @brief What `IRQStub` (Circle, `lib/exceptionstub64.S`) pushes first, as it lies right under the top of a core's
 *        exception stack, the lowest address first.
 *
 * A core's exception stack is empty when an interrupt comes, and the stub pushes the interrupted code's `x29` and
 * `x30` and then `elr_el1` and `spsr_el1`. `tests/circle/irq_stub_test.py` fails once the stub pushes anything else
 * first.
 */
struct Interrupted {
  /// `elr_el1`, the program counter of the interrupted code; `0` by default.
  std::uint64_t pc = 0;
  /// `spsr_el1`, its processor state; `0` by default.
  std::uint64_t status = 0;
  /// `x29`, its frame pointer; `0` by default.
  std::uint64_t frame_pointer = 0;
  /// `x30`, its link register; `0` by default.
  std::uint64_t link_register = 0;
};

// A record holds a code address in 32 bits. The kernel's text ends below Circle's `MEM_KERNEL_END`, and a walk keeps
// only return addresses in the text (`Connect()`).
static_assert(MEM_KERNEL_END <= std::numeric_limits<std::uint32_t>::max(), "the kernel's code addresses take 32 bits");

/**
 * @brief What one core keeps of its recording.
 *
 * Only the core itself writes it, in its interrupts or with them masked, so nothing here needs a lock. Two fields
 * are read by other cores and are atomic for that: `guest` and `answered`. A core's state fills cache lines of
 * its own, so no core's write takes a line from another core.
 */
struct alignas(kCacheLineBytes) Core {
  /// The core's records. The admin's task gives the ring its room before the core's first recording, and reads it
  /// once the core has answered a stop.
  Ring ring;
  /// The counter's counts between two of the core's samples; `0` before its first recording.
  std::uint64_t period_ticks = 0;
  /// The function that reads the program counter of the CPU the core emulates; `nullptr`, none, by default.
  GuestPc guest_pc = nullptr;
  /// What `guest_pc` is given; `nullptr` by default.
  const void *guest_context = nullptr;
  /// Whether the core records: `false` by default, `true` from a start's interrupt to a stop's.
  bool recording = false;
  /// The CPU the core emulates, for the recording's header; `GuestCpu::None` by default.
  std::atomic<GuestCpu> guest{GuestCpu::None};
  /// The number of the latest request the core has done; `0`, none, by default.
  std::atomic<std::uint32_t> answered{0};
};

// A sample touches the ring's line and the line of the fields after it, and no line another core writes.
static_assert(sizeof(Core) == 2 * kCacheLineBytes, "a core's state is its ring's cache line and one more");

/**
 * @brief What a start or a stop asks of every core.
 *
 * The admin's task writes it and then stores the request's number, and a core reads it only after it has loaded
 * that number, so each core sees what the request it answers set.
 */
struct Request {
  /// The cores' rings, one after the other; none until the first start.
  std::unique_ptr<std::uint32_t[]> room;  // NOLINT(cppcoreguidelines-avoid-c-arrays): an array from the heap, whose size the rings' spans hold
  /// The counter's counts between two samples of a core; `0` before the first start.
  std::uint64_t period_ticks = 0;
  /// The same time in microseconds, as the start was given it; `0` before the first start.
  std::uint32_t period_us = 0;
  /// What the cores are asked: `true` to record, `false` to stop; `false` by default.
  bool record = false;
  /// Whether a recording runs, as the admin's task knows it; `false` by default.
  bool recording = false;
  /// The counter's count once every core had answered the latest stop; `0` before the first stop.
  std::uint64_t stopped_ticks = 0;
  /// The latest request's number; `0`, none, by default.
  std::atomic<std::uint32_t> number{0};
};

/// What the latest start or stop asks of the cores.
Request s_Request;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one profiler's, which the interrupts reach without a pointer
/// Each core's state, by the core's number.
std::array<Core, kPiCores> s_Cores;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): as s_Request

/**
 * @brief What every core's walks may read and keep.
 *
 * `Connect()` sets it while the kernel starts, before the other cores run, and nothing writes it after, so every
 * core reads it without a lock. It fills a cache line of its own, so no write to another variable takes the line
 * from the cores that read it.
 */
struct alignas(kCacheLineBytes) Walks {
  /// The memory a walk may read frame records in, from the first kernel stack to the end of the low memory, which
  /// holds every core's stack and the heap the tasks' stacks come from, and the kernel's text, from
  /// `MEM_KERNEL_START` up to `_etext`, which the return addresses it keeps lie in. Both are empty until `Connect()`.
  WalkBounds bounds;
};

/// The walks' bounds.
Walks s_Walks;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set once by Connect(), which needs the low memory's size

/**
 * @brief The virtual counter.
 * @return `CNTVCT_EL0`, which counts `ClockHz()` times a second on every core alike.
 */
std::uint64_t Counter() {
  std::uint64_t count = 0;
  asm volatile("mrs %0, cntvct_el0" : "=r"(count));
  return count;
}

/**
 * @brief The count the calling core's virtual timer interrupts at.
 * @return `CNTV_CVAL_EL0`.
 */
std::uint64_t TimerCompare() {
  std::uint64_t count = 0;
  asm volatile("mrs %0, cntv_cval_el0" : "=r"(count));
  return count;
}

/**
 * @brief Sets the count the calling core's virtual timer interrupts at.
 * @param count The counter's value from which the timer's interrupt is pending.
 */
void SetTimerCompare(std::uint64_t count) { asm volatile("msr cntv_cval_el0, %0" : : "r"(count)); }

/**
 * @brief Switches the calling core's virtual timer.
 * @param control `kTimerOn` or `kTimerOff`, for `CNTV_CTL_EL0`.
 */
void SetTimerControl(std::uint64_t control) { asm volatile("msr cntv_ctl_el0, %0" : : "r"(control)); }

/**
 * @brief Masks the calling core's IRQs.
 *
 * The compiler is told that memory changes here, so it reads the core's state after the mask and not before.
 *
 * @return The core's interrupt masks as they were (`DAIF`), for `RestoreInterrupts()`.
 */
std::uint64_t MaskInterrupts() {
  std::uint64_t masks = 0;
  // `#2` is the IRQ bit of `DAIFSet`.
  asm volatile("mrs %0, daif\n\tmsr daifset, #2" : "=r"(masks) : : "memory");
  return masks;
}

/**
 * @brief Puts the calling core's interrupt masks back.
 * @param masks What `MaskInterrupts()` returned.
 */
void RestoreInterrupts(std::uint64_t masks) { asm volatile("msr daif, %0" : : "r"(masks) : "memory"); }

/**
 * @brief The calling core's state.
 * @return Its entry of `s_Cores`.
 */
Core &OwnCore() { return s_Cores.at(CMultiCoreSupport::ThisCore()); }

/**
 * @brief What `IRQStub` saved of the code the calling core's interrupt found; in an interrupt.
 * @param core The calling core's number.
 * @return What lies under the top of the core's exception stack.
 */
const Interrupted &Saved(std::size_t core) {
  const std::uintptr_t top = MEM_EXCEPTION_STACK + core * EXCEPTION_STACK_SIZE;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr): Circle's memory map names the stack by its address
  return *reinterpret_cast<const Interrupted *>(top - sizeof(Interrupted));
}

/**
 * @brief The virtual timer's interrupt on any core: writes one sample and arms the timer for the next.
 *
 * It takes no lock, allocates nothing and logs nothing. The next sample is due one period after this one was,
 * so the samples keep their pace however long the handler waited, and one period from now where that is past.
 */
void OnTimer(void * /*parameter*/) {
  const std::uint64_t now = Counter();
  const std::size_t number = CMultiCoreSupport::ThisCore();
  Core &core = s_Cores.at(number);
  if (!core.recording) {
    SetTimerControl(kTimerOff);
    return;
  }
  const std::uint64_t due = TimerCompare() + core.period_ticks;
  SetTimerCompare(due > now ? due : now + core.period_ticks);

  const Interrupted &interrupted = Saved(number);
  SampleWords words{};
  const std::size_t frames = WalkFrames(static_cast<std::uintptr_t>(interrupted.frame_pointer), s_Walks.bounds,
                                        std::span<std::uint32_t>(words).subspan(kSampleFixedWords));
  core.ring.Write(SealSample(words, frames,
                             {.ticks = now,
                              .pc = static_cast<std::uint32_t>(interrupted.pc),
                              .lr = static_cast<std::uint32_t>(interrupted.link_register),
                              .guest_pc = core.guest_pc != nullptr ? core.guest_pc(core.guest_context) : 0}));
}

/**
 * @brief Does on the calling core what the latest request asks, and answers it; with the core's IRQs masked.
 *
 * To record, the core empties its ring, takes the period, and arms its timer one period from now. To stop, it
 * switches its timer off. From its answer on, a core that was asked to stop writes its ring no more.
 *
 * @param core The calling core's state.
 */
void Obey(Core &core) {
  const std::uint32_t number = s_Request.number.load(std::memory_order_acquire);
  if (s_Request.record) {
    core.ring.Clear();
    core.period_ticks = s_Request.period_ticks;
    core.recording = true;
    SetTimerCompare(Counter() + core.period_ticks);
    SetTimerControl(kTimerOn);
  } else {
    SetTimerControl(kTimerOff);
    core.recording = false;
  }
  core.answered.store(number, std::memory_order_release);
}

/**
 * @brief Sends the request `s_Request` holds to every core and waits for their answers; the admin's task.
 * @return `true` once every core has answered; `false` if one has not within a tenth of a second.
 */
bool Ask() {
  const std::uint32_t number = s_Request.number.load(std::memory_order_relaxed) + 1;
  s_Request.number.store(number, std::memory_order_release);
  const unsigned own = CMultiCoreSupport::ThisCore();
  for (unsigned core = 0; core < kPiCores; ++core) {
    if (core != own) {
      CMultiCoreSupport::SendIPI(core, kControlIpi);
    }
  }
  const std::uint64_t masks = MaskInterrupts();
  Obey(OwnCore());
  RestoreInterrupts(masks);

  const auto answered = [number](const Core &core) { return core.answered.load(std::memory_order_acquire) == number; };
  const std::uint64_t deadline = Counter() + ClockHz() / kAnswerWaitsPerSecond;
  while (!std::all_of(s_Cores.begin(), s_Cores.end(), answered)) {
    if (Counter() > deadline) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Takes the cores' rings from the heap, unless they are there; the admin's task, while no core records.
 * @return `true` once every core's ring has its room; `false` if the heap has none.
 */
bool TakeRooms() {
  if (s_Request.room != nullptr) {
    return true;
  }
  constexpr std::size_t kWords = kRingWords * kPiCores;
  // `new` without the nothrow tag would stop the Pi where this must answer.
  s_Request.room.reset(new (std::nothrow) std::uint32_t[kWords]());  // NOLINT(cppcoreguidelines-owning-memory,cppcoreguidelines-avoid-c-arrays): a smart pointer takes it at once
  if (s_Request.room == nullptr) {
    return false;
  }
  const std::span<std::uint32_t> words(s_Request.room.get(), kWords);
  for (std::size_t core = 0; core < kPiCores; ++core) {
    s_Cores.at(core).ring = Ring(words.subspan(core * kRingWords, kRingWords));
  }
  return true;
}

}  // namespace

void Connect(CInterruptSystem &interrupts) {
  s_Walks.bounds = {.records = {.lowest = MEM_KERNEL_END, .end = CMemorySystem::GetLowMemSize()},
                    .code = {.lowest = MEM_KERNEL_START, .end = reinterpret_cast<std::uintptr_t>(&_etext)}};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): a walk takes addresses as numbers
  SetTimerControl(kTimerOff);
  interrupts.ConnectIRQ(kTimerIrq, OnTimer, nullptr);
}

void EnableOnThisCore() {
  SetTimerControl(kTimerOff);
  CInterruptSystem::EnableIRQ(kTimerIrq);
}

bool HandleIpi(unsigned ipi) {
  if (ipi != kControlIpi) {
    return false;
  }
  Obey(OwnCore());
  return true;
}

StartResult Start(std::uint32_t period_us) {
  if (s_Request.recording) {
    return StartResult::Recording;
  }
  if (period_us < kPeriodMinUs || period_us > kPeriodMaxUs) {
    return StartResult::BadPeriod;
  }
  if (!TakeRooms()) {
    return StartResult::NoMemory;
  }
  s_Request.period_us = period_us;
  s_Request.period_ticks = ClockHz() * period_us / kMicrosecondsPerSecond;
  s_Request.record = true;
  s_Request.recording = true;
  return Ask() ? StartResult::Started : StartResult::CoreSilent;
}

StopResult Stop() {
  if (!s_Request.recording) {
    return StopResult::NotRecording;
  }
  s_Request.record = false;
  if (!Ask()) {
    return StopResult::CoreSilent;
  }
  s_Request.recording = false;
  s_Request.stopped_ticks = Counter();
  return StopResult::Stopped;
}

State Now() {
  if (s_Request.recording) {
    return State::Recording;
  }
  // Every start that took the rings set `recording`, so rings without it are a recording that was stopped.
  return s_Request.room != nullptr ? State::Stopped : State::None;
}

std::uint64_t HeldTicks() {
  std::uint64_t oldest = s_Request.stopped_ticks;
  for (const Core &core : s_Cores) {
    oldest = std::min(oldest, core.ring.OldestTicks().value_or(oldest));
  }
  return s_Request.stopped_ticks - oldest;
}

std::uint32_t PeriodUs() { return s_Request.period_us; }

std::uint64_t ClockHz() {
  std::uint64_t hertz = 0;
  asm volatile("mrs %0, cntfrq_el0" : "=r"(hertz));
  return hertz;
}

CoreFigures Figures(std::size_t core) {
  const Core &state = s_Cores.at(core);
  return {.words_written = state.ring.WordsWritten(),
          .records_overwritten = state.ring.RecordsOverwritten(),
          .words_held = static_cast<std::uint32_t>(state.ring.WordsHeld()),
          .guest = state.guest.load(std::memory_order_relaxed)};
}

std::array<std::span<const std::uint32_t>, kHeldRuns> Held(std::size_t core) { return s_Cores.at(core).ring.Held(); }

void WriteMark(RecordKind kind, Mark mark, std::uint8_t lane) {
  const std::uint64_t masks = MaskInterrupts();
  Core &core = OwnCore();
  if (core.recording) {
    core.ring.Write(MarkRecord(kind, static_cast<std::uint8_t>(mark), lane, Counter()));
  }
  RestoreInterrupts(masks);
}

void RegisterGuestPc(GuestCpu cpu, GuestPc pc, const void *context) {
  const std::uint64_t masks = MaskInterrupts();
  Core &core = OwnCore();
  core.guest_pc = pc;
  core.guest_context = context;
  core.guest.store(cpu, std::memory_order_relaxed);
  RestoreInterrupts(masks);
}

}  // namespace prvsly::profiler
