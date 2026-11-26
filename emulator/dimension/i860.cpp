/**
 * @file i860.cpp
 * @brief The standalone NeXTdimension i860 adapter: see `i860.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860.hpp"

#include "emulator/dimension/i860_translator.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

// The i860's register numbers, byte shifts, delay lengths and reversed floating-point register file follow its hardware layout.
// NOLINTBEGIN(bugprone-signed-bitwise,cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-pro-bounds-pointer-arithmetic)
namespace prvsly::dimension {

NdI860::NdI860(Bus &bus)
    : m_iregs{},
      m_frg{},
      m_cregs{},
      m_pc(0),
      m_KR{},
      m_KI{},
      m_T{},
      m_merge(0),
      m_A{},
      m_M{},
      m_L{},
      m_G{},
      m_exiting_readmem(0),
      m_exiting_ifetch(0),
      m_pc_updated(0),
      m_pending_trap(0),
      m_fir_gets_trap_addr(0),
      m_Dim(DualMode::None),
      m_DimOp(false),
      m_FpOpSkipped(false),
      m_DelaySlotPc(0),
      m_DimCc(false),
      m_DimCcValid(false),
      m_InstructionCache{},
      m_InstructionCacheAddress{},
      m_pBus(&bus),
      m_Program(*this),
      m_Translator(std::make_unique<I860Translator>()),
      m_Halted(false),
      m_ExternalInterrupt(false),
      m_UseTranslation(m_Translator->Available()) {
  Reset();
}

NdI860::~NdI860() = default;

void NdI860::UseTranslation(bool enabled) { m_UseTranslation = enabled && m_Translator->Available(); }

std::uint64_t NdI860::TranslatedBlocks() const { return m_Translator->Translated(); }

void NdI860::Reset() {
  // A reset leaves nothing as it was, the registers `Fingerprint()` does not cover among it.
  CountEffect();
  m_exiting_readmem = 0;
  m_exiting_ifetch = 0;
  m_pc_updated = 0;
  m_pending_trap = 0;
  m_fir_gets_trap_addr = 0;
  m_Dim = DualMode::None;
  m_DimOp = false;
  m_FpOpSkipped = false;
  m_DelaySlotPc = 0;
  m_DimCc = false;
  m_DimCcValid = false;
  m_Halted.store(false, std::memory_order_relaxed);
  m_ExternalInterrupt = false;
  m_RaisedFaults = 0;
  reset_i860();
}

void NdI860::SetExternalInterrupt(bool active) {
  m_ExternalInterrupt = active;
  constexpr std::uint32_t kEpsrInt = 1U << 17;
  if (active) {
    m_cregs[CR_EPSR] |= kEpsrInt;
  } else {
    m_cregs[CR_EPSR] &= ~kEpsrInt;
  }
}

std::uint32_t NdI860::DelayReturnOffset() const { return m_Dim != DualMode::None ? 12 : 8; }
std::uint32_t NdI860::DelayNotTakenOffset() const { return DelayReturnOffset(); }

void NdI860::ClearFlow() {
  m_exiting_readmem = 0;
  m_exiting_ifetch = 0;
  m_pc_updated = 0;
  m_pending_trap = 0;
  m_RaisedFaults = 0;
}

void NdI860::CountFaults(bool by_instruction) {
  if (by_instruction && m_RaisedFaults != 0) {
    for (std::size_t index = 0; index < kI860FaultKinds; ++index) {
      if ((m_RaisedFaults & (1U << index)) == 0) {
        continue;
      }
      std::atomic<std::uint64_t> &count = m_FaultCounts.at(index);
      count.store(count.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
      m_LastFault.store(FaultAt(index), std::memory_order_relaxed);
    }
    m_LastFaultAddress.store(m_cregs[CR_FIR], std::memory_order_relaxed);
    // The kinds a snapshot is taken for: a fetch the page tables refused and an instruction the core does not know,
    // both of which say where the program counter went. A data access fault takes none.
    for (const I860Fault fault : {I860Fault::kInstructionAccess, I860Fault::kUnknownInstruction}) {
      if ((m_RaisedFaults & (1U << FaultIndex(fault))) != 0) {
        SnapshotFault(fault);
        break;
      }
    }
  }
  m_RaisedFaults = 0;
}

void NdI860::SnapshotFault(I860Fault fault) {
  if (m_SnapshotWaits.load(std::memory_order_acquire)) {
    return;
  }
  m_Snapshot.fault = fault;
  m_Snapshot.fir = m_cregs[CR_FIR];
  m_Snapshot.psr = m_cregs[CR_PSR];
  m_Snapshot.epsr = m_cregs[CR_EPSR];
  m_Snapshot.dirbase = m_cregs[CR_DIRBASE];
  m_Snapshot.cycle = m_CyclesRun.load(std::memory_order_relaxed);
  std::copy(std::begin(m_iregs), std::end(m_iregs), m_Snapshot.registers.begin());
  for (std::size_t index = 0; index < kI860FloatRegisters; ++index) {
    m_Snapshot.float_registers.at(index) = ReadFloat32Bits(index);
  }
  m_Snapshot.float_writes = m_FloatWrites;
  for (std::size_t index = 0; index < kI860PairHistory; ++index) {
    m_Snapshot.pairs.at(index) = m_PairHistory.at((m_PairsRecorded + index) & (kI860PairHistory - 1));
  }
  m_SnapshotWaits.store(true, std::memory_order_release);
}

std::optional<I860Snapshot> NdI860::TakeSnapshot() {
  if (!m_SnapshotWaits.load(std::memory_order_acquire)) {
    return std::nullopt;
  }
  I860Snapshot snapshot = m_Snapshot;
  m_SnapshotWaits.store(false, std::memory_order_release);
  return snapshot;
}

I860Faults NdI860::Faults() const {
  I860Faults faults;
  for (std::size_t index = 0; index < kI860FaultKinds; ++index) {
    faults.counts.at(index) = m_FaultCounts.at(index).load(std::memory_order_relaxed);
  }
  faults.last = m_LastFault.load(std::memory_order_relaxed);
  faults.last_address = m_LastFaultAddress.load(std::memory_order_relaxed);
  return faults;
}

void NdI860::MarkDualInstruction(std::uint32_t insn) {
  /// The D bit of a floating-point instruction, which asks for the dual-instruction mode: bit 9, `0x200`.
  constexpr std::uint32_t kDualBit = 1U << 9;
  if (insn == kDualNop) {
    m_DimOp = m_Dim != DualMode::None;
  } else if ((insn & (kPrimaryOpcodeMask | kDualBit)) == (kFloatingFormat | kDualBit)) {
    m_DimOp = true;
  }
}

bool NdI860::IsPlainPair(std::uint32_t low, std::uint32_t high) {
  /// The D bit of a floating-point instruction, which asks for the dual-instruction mode: bit 9, `0x200`.
  constexpr std::uint32_t kDualBit = 1U << 9;
  /// The primary opcode bits of `st.c`, the one instruction that sets PSR.KNF: `0x38000000`.
  constexpr std::uint32_t kStoreControl = 0x38000000U;
  const auto asks_dual = [](std::uint32_t insn) {
    return insn == kDualNop || (insn & (kPrimaryOpcodeMask | kDualBit)) == (kFloatingFormat | kDualBit);
  };
  const bool knf_reaches_high = (low & kPrimaryOpcodeMask) == kStoreControl && (high & kPrimaryOpcodeMask) == kFloatingFormat;
  return !asks_dual(low) && !asks_dual(high) && !knf_reaches_high;
}

bool NdI860::SkipFloatingInstruction(std::uint32_t insn) {
  constexpr std::uint32_t kPsrKnf = 1U << 15;
  if ((insn & kPrimaryOpcodeMask) == kFloatingFormat && (m_cregs[CR_PSR] & kPsrKnf) != 0 && !m_FpOpSkipped) {
    m_FpOpSkipped = true;
    return true;
  }
  return false;
}

void NdI860::SetConditionCode(std::uint32_t value) {
  if (!m_DimCcValid) {
    m_cregs[CR_PSR] = (m_cregs[CR_PSR] & ~(1U << 2)) | ((value & 1U) << 2);
  }
}

void NdI860::InvalidateInstructionCache() {
  m_InstructionCache.fill(0);
  m_InstructionCacheAddress.fill(kNoInstructionPair);
  m_Translator->Drop();
}

inline std::uint32_t NdI860::TranslationKind(bool store) const {
  /// PSR.U's bit in the PSR: `6`, set in user mode.
  constexpr unsigned kPsrUser = 6;
  /// EPSR.WP's bit in the EPSR: `14`, set where read-only pages are read-only for the supervisor too.
  constexpr unsigned kEpsrWriteProtect = 14;
  /// The kind's bit for user mode: `1`.
  constexpr unsigned kUserBit = 1;
  /// The kind's bit for a store under EPSR.WP: `2`.
  constexpr unsigned kWriteProtectBit = 2;
  const std::uint32_t user = (m_cregs[CR_PSR] >> kPsrUser) & 1U;
  const std::uint32_t write_protect = store ? (m_cregs[CR_EPSR] >> kEpsrWriteProtect) & 1U : 0U;
  return (store ? 1U : 0U) | (user << kUserBit) | (write_protect << kWriteProtectBit);
}

void NdI860::InvalidateTranslationCache() { m_TranslationCache.fill(Translation{}); }

NdI860::HostPage NdI860::OfferedPage(std::uint32_t address) {
  if (std::uint8_t *plain = m_pBus->PlainPage(address)) {
    return {.bytes = plain, .layout = PageLayout::Plain};
  }
  if (std::uint8_t *video = m_pBus->VideoPage(address)) {
    return {.bytes = video, .layout = PageLayout::Video};
  }
  return {};
}

void NdI860::SetDirbase(std::uint32_t value) {
  m_cregs[CR_DIRBASE] = value;
  InvalidateTranslationCache();
}

void NdI860::ExecuteDelaySlot(std::uint32_t original_pc) {
  m_DimCcValid = false;
  DimSwitch();
  m_pc += 4;
  m_DelaySlotPc = m_pc;
  std::uint32_t insn = ifetch(original_pc + 4);
  MarkDualInstruction(insn);
  if (m_FpOpSkipped) {
    m_FpOpSkipped = false;
    m_cregs[CR_PSR] &= ~(1U << 15);
  } else if (!SkipFloatingInstruction(insn)) {
    decode_exec(insn);
  }
  if (m_Dim != DualMode::None) {
    m_pc += 4;
    insn = ifetch(original_pc + 8);
    decode_exec(insn);
  }
  m_pc = original_pc;
}

std::uint8_t NdI860::Program::read_byte(std::uint32_t address) {
  return m_pCore->m_pBus->Read8(address, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

std::uint16_t NdI860::Program::read_word(std::uint32_t address) {
  return m_pCore->m_pBus->Read16(address, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

std::uint32_t NdI860::Program::read_dword(std::uint32_t address) {
  return m_pCore->m_pBus->Read32(address, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

void NdI860::Program::write_byte(std::uint32_t address, std::uint8_t value) {
  m_pCore->m_pBus->Write8(address, value, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

void NdI860::Program::write_word(std::uint32_t address, std::uint16_t value) {
  m_pCore->m_pBus->Write16(address, value, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

void NdI860::Program::write_dword(std::uint32_t address, std::uint32_t value) {
  m_pCore->m_pBus->Write32(address, value, (m_pCore->m_cregs[CR_EPSR] & (1U << 23)) != 0);
}

#include "third_party/mame-i860/i860dec.hxx"

namespace {

/// Where the mode word of `NdI860::Fingerprint()` keeps whether an instruction has asked to enter or leave the dual-instruction mode: bit `2`, above the two bits of the mode itself (`DualMode`).
constexpr unsigned kModeDualAsked = 2;
/// Where it keeps whether the next `ld.c` of `fir` gives the address a trap saved: bit `3`.
constexpr unsigned kModeFirHoldsTrap = 3;
/// Where it keeps the level of the interrupt line: bit `4`.
constexpr unsigned kModeInterruptLine = 4;

}  // namespace

I860Fingerprint NdI860::Fingerprint() const {
  I860Fingerprint now;
  std::get<I860Fingerprint::kPc>(now.words) = m_pc;
  std::get<I860Fingerprint::kPsr>(now.words) = m_cregs[CR_PSR];
  std::get<I860Fingerprint::kEpsr>(now.words) = m_cregs[CR_EPSR];
  std::get<I860Fingerprint::kDirbase>(now.words) = m_cregs[CR_DIRBASE];
  std::get<I860Fingerprint::kFir>(now.words) = m_cregs[CR_FIR];
  std::get<I860Fingerprint::kMode>(now.words) = static_cast<std::uint32_t>(m_Dim) | (m_DimOp ? 1U << kModeDualAsked : 0U) | (m_fir_gets_trap_addr != 0 ? 1U << kModeFirHoldsTrap : 0U) |
                                                (m_ExternalInterrupt ? 1U << kModeInterruptLine : 0U);
  static_assert(sizeof(m_iregs) == I860Fingerprint::kRegisters * sizeof(std::uint32_t), "the fingerprint has a word for each integer register");
  std::copy(std::begin(m_iregs), std::end(m_iregs), now.words.begin() + I860Fingerprint::kFirstRegister);
  return now;
}

std::uint32_t NdI860::ReadFloat32Bits(std::size_t index) const {
  const std::uint8_t *bytes = &m_frg[(31 - index) * 4];
  return (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) |
         (static_cast<std::uint32_t>(bytes[2]) << 8) | static_cast<std::uint32_t>(bytes[3]);
}

std::uint64_t NdI860::ReadFloat64Bits(std::size_t index) const {
  const std::uint8_t *bytes = &m_frg[(31 - (index + 1)) * 4];
  return (static_cast<std::uint64_t>(bytes[0]) << 56) | (static_cast<std::uint64_t>(bytes[1]) << 48) |
         (static_cast<std::uint64_t>(bytes[2]) << 40) | (static_cast<std::uint64_t>(bytes[3]) << 32) |
         (static_cast<std::uint64_t>(bytes[4]) << 24) | (static_cast<std::uint64_t>(bytes[5]) << 16) |
         (static_cast<std::uint64_t>(bytes[6]) << 8) | static_cast<std::uint64_t>(bytes[7]);
}

void NdI860::WriteFloat32Bits(std::size_t index, std::uint32_t value) {  // NOLINT(bugprone-easily-swappable-parameters): the register index precedes its bits throughout the core API
  CountEffect();
  float converted{};
  static_assert(sizeof(converted) == sizeof(value));
  std::memcpy(&converted, &value, sizeof(converted));
  set_fregval_s(static_cast<int>(index), converted);
}

void NdI860::WriteFloat64Bits(std::size_t index, std::uint64_t value) {  // NOLINT(bugprone-easily-swappable-parameters): the register index precedes its bits throughout the core API
  CountEffect();
  double converted{};
  static_assert(sizeof(converted) == sizeof(value));
  std::memcpy(&converted, &value, sizeof(converted));
  set_fregval_d(static_cast<int>(index), converted);
}

}  // namespace prvsly::dimension
// NOLINTEND(bugprone-signed-bitwise,cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-pro-bounds-pointer-arithmetic)
