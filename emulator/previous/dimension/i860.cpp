/**
 * @file i860.cpp
 * @brief Previous's board-facing i860 adapter: see `i860.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/dimension/i860.hpp"

#include "core/text/text_line.hpp"
#include "emulator/previous/dimension/i860cfg.h"
#include "emulator/previous/screen/dimension_rows.hpp"
#include "host/log.h"
#include "host/profiler.hpp"
#include "host/spare_core.h"

#include <configuration.h>

#include "third_party/previous/src/dimension/dimension.hpp"
#include "third_party/previous/src/dimension/nd_nbic.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <span>

namespace {

/// The cycles a clock of 1 MHz runs in a millisecond: `1000`.
constexpr int kCyclesPerMillisecondPerMhz = 1000;
/// The cycles the i860's clock runs in a millisecond: `33000`.
constexpr int kMillisecondCycles = i860_cpu_device::kMegahertz * kCyclesPerMillisecondPerMhz;
/// How far the m68k may run ahead of the i860 on the spare core, in the
/// i860's cycles: `33000`, a millisecond of its clock. A slice of the m68k
/// is about a hundred of its cycles, so the two are compared far more often
/// than that.
constexpr int kMostAheadCycles = kMillisecondCycles;
/// The longest an i860 that only waits rests before it runs again by itself,
/// in its cycles: `33000`, a millisecond of its clock
/// (`prvsly::dimension::I860Rest`). A word the m68k writes into the board's
/// memory without a message reaches a waiting i860 that much late at most,
/// and a waiting i860 runs once in each millisecond of its clock at least. A
/// longer rest wakes the i860's core less often and lets such a word wait
/// longer.
constexpr int kLongestRestCycles = kMillisecondCycles;
/// The second byte's shift in a little-endian instruction word.
constexpr unsigned kSecondByteShift = 8U;
/// The third byte's shift.
constexpr unsigned kThirdByteShift = 16U;
/// The fourth byte's shift.
constexpr unsigned kFourthByteShift = 24U;
/// A page the core reads and writes in place: `4096` bytes.
constexpr std::uint32_t kPageBytes = 4096;
/// The RAM banks a board has: `4`, the size of `NextDimension::ram_bank`.
constexpr std::size_t kRamBanks = 4;
/// The bytes of a 32-bit word: `4`.
constexpr std::size_t kWordBytes = 4;
/// The bytes `BoardBus::LiesAsPromised()` tests in a page: `16`, one 128-bit access.
constexpr std::size_t kProbeBytes = 4 * kWordBytes;
/// The first byte it writes through the host memory: `0x01`, each next one higher by one.
constexpr std::uint8_t kProbeThroughHost = 0x01;
/// The first byte it writes through the bus: `0x81`, each next one higher by one, so that none is what the host memory held.
constexpr std::uint8_t kProbeThroughBus = 0x81;
/// The last address of the board's space, whose bank is the last in `NextDimension::mem_banks`: `0xffffffff`.
constexpr std::uint32_t kLastAddress = 0xffffffffU;
/// The bits of an address below its bank's number in `NextDimension::mem_banks`: `16`, a bank being 64 KiB.
constexpr unsigned kBankShift = 16U;
/// How many snapshots of a trap a board writes to the log (`i860_cpu_device::LogActiveSnapshot()`): `4`. Each board's
/// count starts from `0`.
constexpr unsigned kSnapshotsLogged = 4;
/// The integer registers one line of a snapshot in the log names: `8`, so the 32 take four lines.
constexpr std::size_t kRegistersPerLine = 8;
static_assert(prvsly::dimension::kI860Registers % kRegistersPerLine == 0, "every line of registers is full");
/// The floating-point registers one line of a snapshot in the log names, each with what last wrote it: `4`, so the 32
/// take eight lines, each within a log line's `prvsly::TextLine::kLengthMax` characters.
constexpr std::size_t kFloatRegistersPerLine = 4;
static_assert(prvsly::dimension::kI860FloatRegisters % kFloatRegistersPerLine == 0, "every line of floating-point registers is full");
/// The hexadecimal digits a 32-bit word takes in the log: `8`.
constexpr unsigned kWordDigits = 8;

/// Where the bytes of an aligned 32-bit word lie in the host memory of a page the core reaches in place: for each of
/// the word's bytes, the most significant first, its offset in the word.
using WordOrder = std::array<std::size_t, kWordBytes>;
/// How RAM keeps a word (`NdI860::Bus::PlainPage()`): `0, 1, 2, 3`, each byte at its own offset.
constexpr WordOrder kPlainWordOrder{0, 1, 2, 3};
/// How video memory keeps a word (`NdI860::Bus::VideoPage()`): `2, 1, 0, 3`, the bytes at the offsets 0 and 2
/// swapped, as `ND_VRAM` in Previous's `src/dimension/nd_mem.cpp` keeps them.
constexpr WordOrder kVideoWordOrder{2, 1, 0, 3};

/**
 * @brief The words `NdI860::Bus::PlainPage()` or `NdI860::Bus::VideoPage()` promises of a big-endian 128-bit access to
 *        sixteen bytes of a page the core reaches in place.
 * @param bytes The sixteen bytes as they lie in the host memory.
 * @param order Where each word's bytes lie: `kPlainWordOrder` for RAM, `kVideoWordOrder` for video memory.
 * @return The big-endian words at the offsets 4, 0, 12 and 8, in that order.
 */
std::array<std::uint32_t, 4> PromisedWords(const std::array<std::uint8_t, kProbeBytes> &bytes, const WordOrder &order) {
  const auto word = [&bytes, &order](std::size_t offset) {
    return (static_cast<std::uint32_t>(bytes.at(offset + order.at(0))) << kFourthByteShift) |
           (static_cast<std::uint32_t>(bytes.at(offset + order.at(1))) << kThirdByteShift) |
           (static_cast<std::uint32_t>(bytes.at(offset + order.at(2))) << kSecondByteShift) | static_cast<std::uint32_t>(bytes.at(offset + order.at(3)));
  };
  return {word(kWordBytes), word(0), word(kWordBytes * 3), word(kWordBytes * 2)};
}

/** @brief Ignores the m68k cycle budget while no NeXTdimension is active. @param cycles The m68k cycles, ignored. */
extern "C" void NoI860(int cycles) {
  static_cast<void>(cycles);
}

/**
 * @brief The cycles the i860's clock runs while the m68k runs a slice.
 * @param m68k_cycles The m68k's cycles.
 * @return Them by `i860_cpu_device::kMegahertz` over the m68k's clock, `ConfigureParams.System.nCpuFreq`; `0` where that is not above `0`.
 */
int I860Cycles(int m68k_cycles) {
  const int host_mhz = ConfigureParams.System.nCpuFreq;
  return host_mhz > 0 ? m68k_cycles * i860_cpu_device::kMegahertz / host_mhz : 0;
}

/**
 * @brief A log line of a board, begun as the board's other lines begin.
 * @param slot The board's slot.
 * @return The line, holding `"[ND] Slot "`, the slot and `": "`.
 */
prvsly::TextLine BoardLine(int slot) {
  prvsly::TextLine line;
  line << "[ND] Slot " << slot << ": ";
  return line;
}

/**
 * @brief A 32-bit word as the log writes it.
 * @param value The word.
 * @return It in `kWordDigits` hexadecimal digits.
 */
prvsly::Hex Word(std::uint32_t value) { return {.value = value, .digits = kWordDigits}; }

/**
 * @brief Writes a snapshot of a trap to the log, as `i860_cpu_device::LogActiveSnapshot()` describes.
 * @param slot The board's slot, which every line names.
 * @param snapshot The snapshot (`prvsly::dimension::NdI860::TakeSnapshot()`).
 */
void LogSnapshot(int slot, const prvsly::dimension::I860Snapshot &snapshot) {
  prvsly::TextLine head = BoardLine(slot);
  head << "the i860 trapped for " << prvsly::dimension::FaultName(snapshot.fault) << " at 0x" << Word(snapshot.fir) << ", psr 0x" << Word(snapshot.psr)
       << ", epsr 0x" << Word(snapshot.epsr) << ", dirbase 0x" << Word(snapshot.dirbase);
  prvsly_log(head.CString());
  for (std::size_t first = 0; first < snapshot.registers.size(); first += kRegistersPerLine) {
    prvsly::TextLine line = BoardLine(slot);
    line << 'r' << first << " to r" << (first + kRegistersPerLine - 1) << ':';
    for (std::size_t index = first; index < first + kRegistersPerLine; ++index) {
      line << ' ' << Word(snapshot.registers.at(index));
    }
    prvsly_log(line.CString());
  }
  for (std::size_t first = 0; first < snapshot.float_registers.size(); first += kFloatRegistersPerLine) {
    prvsly::TextLine line = BoardLine(slot);
    for (std::size_t index = first; index < first + kFloatRegistersPerLine; ++index) {
      const prvsly::dimension::I860FloatWrite &write = snapshot.float_writes.at(index);
      line << (index == first ? "" : "; ") << 'f' << index << ' ' << Word(snapshot.float_registers.at(index));
      if (write.cycle == 0) {
        line << " before the first cycle";
      } else {
        line << " by 0x" << Word(write.address) << ' ' << (snapshot.cycle - write.cycle) << " cycles before";
      }
    }
    prvsly_log(line.CString());
  }
  for (std::size_t index = 0; index < snapshot.pairs.size(); ++index) {
    const prvsly::dimension::I860Pair &pair = snapshot.pairs.at(index);
    prvsly::TextLine line = BoardLine(slot);
    line << "cycle " << (index + 1) << " of " << snapshot.pairs.size() << " at 0x" << Word(pair.address) << ": " << Word(pair.low) << ' ' << Word(pair.high);
    prvsly_log(line.CString());
  }
}

}  // namespace

extern "C" {
/** @brief Runs the active board, or does nothing without one. */
i860_run_func i860_Run = &NoI860;
}
i860_cpu_device *i860_cpu_device::s_Active = nullptr;

std::uint8_t BoardBus::Read8(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd8_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd8_le(m_Nd, address, &value);
  }
  return static_cast<std::uint8_t>(value);
}

std::uint16_t BoardBus::Read16(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd16_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd16_le(m_Nd, address, &value);
  }
  return static_cast<std::uint16_t>(value);
}

std::uint32_t BoardBus::Read32(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd32_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd32_le(m_Nd, address, &value);
  }
  return value;
}

std::array<std::uint32_t, 2> BoardBus::Read64(std::uint32_t address, bool big_endian) {
  std::array<std::uint32_t, 2> value{};
  if (big_endian) {
    NextDimension::i860_rd64_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_rd64_le(m_Nd, address, value.data());
  }
  return value;
}

std::array<std::uint32_t, 4> BoardBus::Read128(std::uint32_t address, bool big_endian) {
  std::array<std::uint32_t, 4> value{};
  if (big_endian) {
    NextDimension::i860_rd128_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_rd128_le(m_Nd, address, value.data());
  }
  return value;
}

void BoardBus::Write8(std::uint32_t address, std::uint8_t value, bool big_endian) {  // NOLINT(bugprone-easily-swappable-parameters): the Bus interface keeps address before value
  const std::uint32_t word = value;
  if (big_endian) {
    NextDimension::i860_wr8_be(m_Nd, address, &word);
  } else {
    NextDimension::i860_wr8_le(m_Nd, address, &word);
  }
}

void BoardBus::Write16(std::uint32_t address, std::uint16_t value, bool big_endian) {  // NOLINT(bugprone-easily-swappable-parameters): the Bus interface keeps address before value
  const std::uint32_t word = value;
  if (big_endian) {
    NextDimension::i860_wr16_be(m_Nd, address, &word);
  } else {
    NextDimension::i860_wr16_le(m_Nd, address, &word);
  }
}

void BoardBus::Write32(std::uint32_t address, std::uint32_t value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr32_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_wr32_le(m_Nd, address, &value);
  }
}

void BoardBus::Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr64_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_wr64_le(m_Nd, address, value.data());
  }
}

void BoardBus::Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr128_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_wr128_le(m_Nd, address, value.data());
  }
}

std::uint32_t BoardBus::ReadCs8(std::uint32_t address) {
  const std::uint32_t first = NextDimension::i860_cs8get(m_Nd, address);
  const std::uint32_t second = NextDimension::i860_cs8get(m_Nd, address + 1);
  const std::uint32_t third = NextDimension::i860_cs8get(m_Nd, address + 2);
  const std::uint32_t fourth = NextDimension::i860_cs8get(m_Nd, address + 3);
  return first | (second << kSecondByteShift) | (third << kThirdByteShift) | (fourth << kFourthByteShift);
}

// Previous keeps the board's banks, their masks and its RAM in C arrays and plain pointers.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)
std::uint8_t *BoardBus::RamPage(std::uint32_t address) const {
  const ND_Addrbank *bank = m_Nd->mem_banks[(address | ND_BOARD_BITS) >> kBankShift];
  for (std::size_t index = 0; index < kRamBanks; ++index) {
    // A RAM bank's byte for an address is at the address under the bank's mask in the board's RAM (`ND_RAM` in Previous's `nd_mem.cpp`); an empty bank has no mask.
    if (bank == m_Nd->ram_bank[index] && m_Nd->bankmask[index] != 0) {
      return m_Nd->ram + (address & m_Nd->bankmask[index] & ~(kPageBytes - 1));
    }
  }
  return nullptr;
}

void BoardBus::CheckPlainRam() {
  m_PlainRam = false;
  std::array<bool, kRamBanks> tested{};
  bool found = false;
  bool plain = true;
  // Every bank of the board's space in Previous's own table, so that no RAM bank's address is repeated here.
  for (std::uint32_t slot = ND_BOARD_BITS >> kBankShift; slot <= kLastAddress >> kBankShift; ++slot) {
    for (std::size_t index = 0; index < kRamBanks; ++index) {
      if (tested.at(index) || m_Nd->bankmask[index] == 0 || m_Nd->mem_banks[slot] != m_Nd->ram_bank[index]) {
        continue;
      }
      tested.at(index) = true;
      found = true;
      if (!LiesAsPromised(RamPage(slot << kBankShift), slot << kBankShift, prvsly::dimension::PageLayout::Plain)) {
        plain = false;
        Log_Printf(LOG_WARN, "[ND] Slot %i: RAM bank %i does not lie as the i860 core reads plain RAM, so every access to the board's RAM stays a call\n", m_Nd->slot,  // NOLINT(cppcoreguidelines-pro-type-vararg): Previous's log is a C variadic function
                   static_cast<int>(index));
      }
    }
  }
  m_PlainRam = found && plain;
}

std::uint8_t *BoardBus::VideoMemoryPage(std::uint32_t address) const {
  if (m_Nd->mem_banks[(address | ND_BOARD_BITS) >> kBankShift] != m_Nd->vram_bank) {
    return nullptr;
  }
  // The video bank's byte for an address is at the address under the video memory's mask in the board's video memory (`ND_VRAM` in Previous's `nd_mem.cpp`).
  return m_Nd->vram + (address & kDimensionVideoMask & ~(kPageBytes - 1));
}

void BoardBus::CheckVideoMemory() {
  m_VideoPages = false;
  // The first bank of the board's space that Previous's own table maps to the video memory, so that no address of it is repeated here.
  for (std::uint32_t slot = ND_BOARD_BITS >> kBankShift; slot <= kLastAddress >> kBankShift; ++slot) {
    if (m_Nd->mem_banks[slot] != m_Nd->vram_bank) {
      continue;
    }
    const std::uint32_t address = slot << kBankShift;
    m_VideoPages = LiesAsPromised(VideoMemoryPage(address), address, prvsly::dimension::PageLayout::Video);
    if (!m_VideoPages) {
      Log_Printf(LOG_WARN, "[ND] Slot %i: the video memory does not lie as the i860 core reads video memory, so every access to it stays a call\n", m_Nd->slot);  // NOLINT(cppcoreguidelines-pro-type-vararg): Previous's log is a C variadic function
    }
    return;
  }
}
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-constant-array-index)

bool BoardBus::LiesAsPromised(std::uint8_t *page, std::uint32_t address, prvsly::dimension::PageLayout layout) {
  const WordOrder &order = layout == prvsly::dimension::PageLayout::Video ? kVideoWordOrder : kPlainWordOrder;
  const std::span<std::uint8_t> host{page, kProbeBytes};
  std::array<std::uint8_t, kProbeBytes> kept{};
  std::ranges::copy(host, kept.begin());
  std::array<std::uint8_t, kProbeBytes> through_host{};
  std::iota(through_host.begin(), through_host.end(), kProbeThroughHost);
  std::array<std::uint8_t, kProbeBytes> through_bus{};
  std::iota(through_bus.begin(), through_bus.end(), kProbeThroughBus);

  std::ranges::copy(through_host, host.begin());
  const bool reads = Read128(address, true) == PromisedWords(through_host, order);
  Write128(address, PromisedWords(through_bus, order), true);
  const bool writes = std::ranges::equal(host, through_bus);
  std::ranges::copy(kept, host.begin());
  return reads && writes;
}

std::uint8_t *BoardBus::PlainPage(std::uint32_t address) { return m_PlainRam ? RamPage(address) : nullptr; }

std::uint8_t *BoardBus::VideoPage(std::uint32_t address) { return m_VideoPages ? VideoMemoryPage(address) : nullptr; }

void BoardBus::VideoStored(std::uint32_t address, std::uint32_t bytes) { prvsly::MarkDimensionStore(address & kDimensionVideoMask, bytes); }

i860_cpu_device::i860_cpu_device(NextDimension *nd) : m_Nd(nd), m_Bus(nd), m_Core(m_Bus), m_Runner(m_RunnerBoard, m_SpareCore, {.most_ahead = kMostAheadCycles, .longest_rest = kLongestRestCycles}) {}

i860_cpu_device::~i860_cpu_device() { uninit(); }

void i860_cpu_device::init() {
  m_Bus.CheckPlainRam();
  m_Bus.CheckVideoMemory();
  m_Core.Reset();
}

void i860_cpu_device::uninit() {
  m_Runner.Stop();
  m_Core.Pause(true);
  if (s_Active == this) {
    s_Active = nullptr;
    i860_Run = &NoI860;
  }
}

void i860_cpu_device::set_run_func() {
  s_Active = this;
  if (ConfigureParams.Dimension.bI860Thread && !m_Runner.Started()) {
    // Refused where the spare core runs another board's i860, and then this one runs here.
    static_cast<void>(m_Runner.Start());
  }
  i860_Run = m_Runner.Started() ? &TellSpareCore : &Run;
}

void i860_cpu_device::pause(bool pause) {
  if (m_Runner.Started()) {
    m_Runner.Pause(pause);
    return;
  }
  m_Core.Pause(pause);
}

bool i860_cpu_device::handle_msgs(int msg) {
  const auto messages = static_cast<unsigned>(msg);
  if ((messages & static_cast<unsigned>(MSG_I860_RESET)) != 0) {
    m_Core.Reset();
  }
  if ((messages & static_cast<unsigned>(MSG_RAISE_INTR)) != 0) {
    m_Core.SetExternalInterrupt(true);
  }
  if ((messages & static_cast<unsigned>(MSG_LOWER_INTR)) != 0) {
    m_Core.SetExternalInterrupt(false);
  }
  if ((messages & static_cast<unsigned>(MSG_DBG_BREAK)) != 0) {
    m_Core.Pause(true);
  }
  return true;
}

const char *i860_cpu_device::reports(std::uint64_t realTime, std::uint64_t hostTime) {  // NOLINT(bugprone-easily-swappable-parameters): Previous's report API supplies real time before host time
  static_cast<void>(realTime);
  static_cast<void>(hostTime);
  return "";
}

std::optional<std::uint64_t> i860_cpu_device::ActiveCyclesRun() {
  if (s_Active == nullptr) {
    return std::nullopt;
  }
  return s_Active->m_Core.CyclesRun() + s_Active->m_Runner.Rested();
}

bool i860_cpu_device::ActiveHalted() { return s_Active != nullptr && s_Active->m_Core.IsHalted(); }

prvsly::dimension::I860Faults i860_cpu_device::ActiveFaults() { return s_Active != nullptr ? s_Active->m_Core.Faults() : prvsly::dimension::I860Faults{}; }

void i860_cpu_device::LogActiveSnapshot() {
  if (s_Active == nullptr || s_Active->m_nSnapshotsLogged >= kSnapshotsLogged) {
    return;
  }
  const std::optional<prvsly::dimension::I860Snapshot> snapshot = s_Active->m_Core.TakeSnapshot();
  if (snapshot) {
    ++s_Active->m_nSnapshotsLogged;
    LogSnapshot(s_Active->m_Nd->slot, *snapshot);
  }
}

void i860_cpu_device::Run(int cycles) {
  if (s_Active == nullptr) {
    return;
  }
  s_Active->m_Runner.RunHere(I860Cycles(cycles));
  nd_nbic_interrupt();
}

void i860_cpu_device::TellSpareCore(int cycles) {
  if (s_Active == nullptr) {
    return;
  }
  s_Active->m_Runner.Grant(I860Cycles(cycles));
  nd_nbic_interrupt();
}

void i860_cpu_device::RunnerBoard::TakeMessages() {
  // Cleared before the messages are taken: a message that comes in between sets it again, so it never says that
  // none waits while one does.
  m_pDevice->m_bMessageWaits.store(false);
  static_cast<void>(m_pDevice->m_Nd->handle_msgs());
}

bool i860_cpu_device::RunnerBoard::MessageWaits() { return m_pDevice->m_bMessageWaits.load(); }

bool i860_cpu_device::RunnerBoard::Halted() { return m_pDevice->m_Core.IsHalted(); }

void i860_cpu_device::RunnerBoard::RunCycles(int cycles) { m_pDevice->m_Core.RunCycles(cycles); }

prvsly::dimension::I860Runner::Board::BatchRun i860_cpu_device::RunnerBoard::RunBatches(int batches) {
  const int ran = m_pDevice->m_Core.RunBatches(batches, prvsly::dimension::kRunnerBatchCycles);
  return {.batches = ran, .last_start_effects = m_pDevice->m_Core.LastBatchEffects()};
}

std::uint64_t i860_cpu_device::RunnerBoard::Effects() { return m_pDevice->m_Core.Effects(); }

prvsly::dimension::I860Fingerprint i860_cpu_device::RunnerBoard::Fingerprint() { return m_pDevice->m_Core.Fingerprint(); }

bool i860_cpu_device::SpareCore::Start(void (*run)(void *context), void *context) {
  m_pRun = run;
  m_pContext = context;
  return prvsly_spare_core_start(&RunLoop, this) != 0;
}

void i860_cpu_device::SpareCore::RunLoop(void *context) {
  const auto *self = static_cast<const SpareCore *>(context);
  prvsly::profiler::SetGuestPc(prvsly::profiler::GuestCpu::I860, &ProgramCounter, self->m_pCore);
  self->m_pRun(self->m_pContext);
  prvsly::profiler::SetGuestPc(prvsly::profiler::GuestCpu::I860, nullptr, nullptr);
}

std::uint32_t i860_cpu_device::SpareCore::ProgramCounter(const void *context) {
  return static_cast<const prvsly::dimension::NdI860 *>(context)->Pc();
}

void i860_cpu_device::SpareCore::Wait() { prvsly_spare_core_wait(); }

void i860_cpu_device::SpareCore::Wake() { prvsly_spare_core_wake(); }

void i860_cpu_device::SpareCore::Join() { prvsly_spare_core_join(); }

void i860_cpu_device::SpareCore::EmulatorWait() { prvsly_emulator_core_wait(); }

void i860_cpu_device::SpareCore::EmulatorWake() { prvsly_emulator_core_wake(); }
