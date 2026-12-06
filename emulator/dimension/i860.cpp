/**
 * @file i860.cpp
 * @brief The standalone NeXTdimension i860 adapter: see `i860.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860.hpp"

#include "emulator/dimension/i860_memory.hpp"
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
      m_program(*this),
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
  if (insn == kDualNop) {
    m_DimOp = m_Dim != DualMode::None;
  } else if (HasDualBit(insn)) {
    m_DimOp = true;
  }
}

NdI860::PairKind NdI860::KindOfPair(std::uint32_t low, std::uint32_t high) {
  /// The primary opcode bits of `st.c`, the one instruction that sets PSR.KNF: `0x38000000`.
  constexpr std::uint32_t kStoreControl = 0x38000000U;
  const auto asks_dual = [](std::uint32_t insn) { return insn == kDualNop || HasDualBit(insn); };
  if ((low & kPrimaryOpcodeMask) == kStoreControl && (high & kPrimaryOpcodeMask) == kFloatingFormat) {
    return PairKind::kGeneral;
  }
  return asks_dual(low) || asks_dual(high) ? PairKind::kDual : PairKind::kPlain;
}

bool NdI860::SkipFloatingInstruction(std::uint32_t insn) {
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
  // The translated blocks stay: each leaves itself before an entry that holds no pair at its address, and the refills
  // that follow drop those translated from other words (`I860Translator::Refilled()`).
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
    m_cregs[CR_PSR] &= ~kPsrKnf;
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

/// MAME's name for the core, under which its decoder defines the core's instructions (`i860_cpu_device::insn_ld_ctrl()`
/// and the others), so the decoder keeps MAME's names.
using i860_cpu_device = NdI860;

// MAME's decoder with Previously's patches (scripts/build/mame_i860.mk), from the build's copy, as a system header. It
// defines most of the core's member functions and the macros that read and write the core's registers, which the
// functions below use as well, and its functions call the inline ones below, so it is built into this file.
#include <i860dec.hxx>

namespace {

/// DIRBASE.ATE, address translation on: bit `0`.
constexpr unsigned kDirbaseAte = 0;
/// DIRBASE.CS8, instruction fetches from the 8-bit boot ROM: bit `7`.
constexpr unsigned kDirbaseCs8 = 7;
/// PSR.IM, the external interrupt enabled: bit `4`.
constexpr unsigned kPsrIm = 4;
/// PSR.PIM, PSR.IM before the last trap: bit `5`.
constexpr unsigned kPsrPim = 5;
/// PSR.U, user mode: bit `6`.
constexpr unsigned kPsrU = 6;
/// PSR.PU, PSR.U before the last trap: bit `7`.
constexpr unsigned kPsrPu = 7;
/// PSR.IN, the external interrupt taken: bit `9`.
constexpr unsigned kPsrIn = 9;
/// PSR.IAT, an instruction access fault: bit `10`.
constexpr unsigned kPsrIat = 10;
/// PSR.DAT, a data access fault: bit `11`.
constexpr unsigned kPsrDat = 11;
/// PSR.FT, a floating-point fault: bit `12`.
constexpr unsigned kPsrFt = 12;
/// PSR.DS, the dual-instruction mode about to change at the trap: bit `13`.
constexpr unsigned kPsrDs = 13;
/// PSR.DIM, the dual-instruction mode on at the trap: bit `14`.
constexpr unsigned kPsrDim = 14;
/// FSR.FTE, floating-point traps enabled: bit `5`.
constexpr unsigned kFsrFte = 5;
/// FSR.SE, a source exception: bit `8`.
constexpr unsigned kFsrSe = 8;
/// FSR.AO, the adder's last-stage result overflowed: bit `14`.
constexpr unsigned kFsrAo = 14;

/**
 * @brief Reads one bit of a control register, as the decoder's `GET_` macros do.
 * @param word The register's word.
 * @param bit The bit's number.
 * @return The bit, `0` or `1`.
 */
constexpr std::uint32_t Bit(std::uint32_t word, unsigned bit) { return (word >> bit) & 1U; }

/**
 * @brief Sets one bit of a control register to the low bit of a value, as the decoder's `SET_` macros do.
 * @param word The register's word.
 * @param bit The bit's number.
 * @param value The value, whose low bit the bit takes.
 * @return The word with the bit set or cleared.
 */
constexpr std::uint32_t WithBit(std::uint32_t word, unsigned bit, std::uint32_t value) { return (word & ~(1U << bit)) | ((value & 1U) << bit); }

}  // namespace

inline NdI860::insn_exec_func NdI860::PrimaryHandler(std::uint32_t insn) { return decode_tbl[(insn >> 26) & 0x3f].insn_exec; }

std::uint64_t NdI860::fetch_pair(std::uint32_t pc) {
  const std::uint32_t vaddr = pc & ~7U;
  const std::size_t index = InstructionCacheIndex(vaddr);
  std::uint32_t paddr = vaddr;

  // A pair from the bus changes what the cache holds, which is an effect (`Effects()`).
  CountEffect();

  if (Bit(m_cregs[CR_DIRBASE], kDirbaseAte) != 0) {
    // Instructions come through the bus, which may give them in an order of its own, so the page's host memory is of
    // no use.
    HostPage unused{};
    paddr = get_address_translation(pc, 0, 0, unused) & ~7U;
    m_exiting_ifetch = 0;
    if (m_pending_trap && (Bit(m_cregs[CR_PSR], kPsrDat) != 0 || Bit(m_cregs[CR_PSR], kPsrIat) != 0)) {
      m_exiting_ifetch = 1;
      return 0xffeeffeeffeeffeeULL;
    }
  }

  std::uint64_t pair = 0;
  if (Bit(m_cregs[CR_DIRBASE], kDirbaseCs8) != 0) {
    for (unsigned byte = 0; byte < 8; ++byte) {
      pair |= static_cast<std::uint64_t>(m_pBus->ReadCs8(paddr + byte)) << (byte * 8);
    }
  } else {
    const auto words = m_pBus->Read64(paddr, true);
    pair = static_cast<std::uint64_t>(std::get<0>(words)) | (static_cast<std::uint64_t>(std::get<1>(words)) << 32U);
  }
  m_InstructionCacheAddress[index] = vaddr;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): InstructionCacheIndex() masks the index to the cache's size
  m_InstructionCache[index] = pair;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above

  const auto low = static_cast<std::uint32_t>(pair);
  const auto high = static_cast<std::uint32_t>(pair >> 32);
  m_DecodedPairs[index] = DecodedPair{PrimaryHandler(low), PrimaryHandler(high), KindOfPair(low, high)};  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
  // A block translated from other words at this address is wrong now.
  m_Translator->Refilled(vaddr, pair);
  return pair;
}

inline std::uint64_t NdI860::ifetch64(std::uint32_t pc) {
  const std::uint32_t vaddr = pc & ~7U;
  const std::size_t index = InstructionCacheIndex(vaddr);
  if (m_InstructionCacheAddress[index] != vaddr) {  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): InstructionCacheIndex() masks the index to the cache's size
    return fetch_pair(pc);
  }
  return m_InstructionCache[index];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
}

std::uint32_t NdI860::ifetch(std::uint32_t pc) {
  const std::uint64_t pair = ifetch64(pc);
  return (pc & 4) != 0 ? static_cast<std::uint32_t>(pair >> 32) : static_cast<std::uint32_t>(pair);
}

std::uint32_t NdI860::translate_by_walk(std::uint32_t vaddr, int is_dataref, int is_write, std::uint32_t kind) {  // NOLINT(bugprone-easily-swappable-parameters): MAME's order of the walk's arguments
  const std::uint32_t page = vaddr & ~kPageOffsetMask;
  Translation &entry = m_TranslationCache[(vaddr >> kPageShift) & (kTranslationEntries - 1)];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the mask keeps the index below kTranslationEntries
  bool translated = false;

  // A walk changes what the cache holds and sets the accessed bits of the tables, which is an effect (`Effects()`).
  CountEffect();

  const std::uint32_t paddr = walk_page_tables(vaddr, is_dataref, is_write, translated);
  if (!translated) {
    // A trap is never answered from the cache, and it ends what the cache held for its page.
    if (entry.page == page) {
      entry = Translation{};
    }
    return paddr;
  }

  const std::uint32_t frame = paddr & ~kPageOffsetMask;
  if (entry.page != page || entry.frame != frame) {
    entry = Translation{page, frame, 0, OfferedPage(frame)};
  }
  entry.kinds |= 1U << kind;
  return paddr;
}

inline std::uint32_t NdI860::get_address_translation(std::uint32_t vaddr, int is_dataref, int is_write, HostPage &host) {
  const std::uint32_t kind = TranslationKind(is_dataref && is_write);
  const std::uint32_t page = vaddr & ~kPageOffsetMask;
  const Translation &entry = m_TranslationCache[(vaddr >> kPageShift) & (kTranslationEntries - 1)];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the mask keeps the index below kTranslationEntries

  if (entry.page == page && ((entry.kinds >> kind) & 1) != 0) {
    host = entry.host;
    return entry.frame | (vaddr & kPageOffsetMask);
  }

  // A walk that translates leaves the page in this entry, and one that traps leaves the entry without it.
  const std::uint32_t paddr = translate_by_walk(vaddr, is_dataref, is_write, kind);
  host = entry.page == page ? entry.host : HostPage{};
  return paddr;
}

inline void NdI860::get_physical_page(std::uint32_t paddr, HostPage &host) {
  const std::uint32_t page = paddr & ~kPageOffsetMask;
  Translation &entry = m_TranslationCache[(paddr >> kPageShift) & (kTranslationEntries - 1)];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): the mask keeps the index below kTranslationEntries
  if (entry.page != page) {
    entry = Translation{page, page, 0, OfferedPage(page)};
  }
  host = entry.host;
}

void NdI860::insn_fix(std::uint32_t insn) {
  const std::uint32_t fsrc1 = get_fsrc1(insn);
  const std::uint32_t fdest = get_fdest(insn);
  const std::uint32_t src_prec = insn & 0x100;
  const double source = src_prec != 0 ? get_fregval_d(static_cast<int>(fsrc1)) : static_cast<double>(get_fregval_s(static_cast<int>(fsrc1)));
  const std::uint32_t rounding = (m_cregs[CR_FSR] >> 2) & 0x3;
  double rounded = 0.0;
  if (rounding == 0) {
    rounded = std::nearbyint(source);
  } else if (rounding == 1) {
    rounded = std::floor(source);
  } else if (rounding == 2) {
    rounded = std::ceil(source);
  } else {
    rounded = std::trunc(source);
  }

  WriteConvertedInteger(fdest, source, rounded);
}

void NdI860::WriteConvertedInteger(std::uint32_t fdest, double source, double integral) {  // NOLINT(bugprone-easily-swappable-parameters): the register, then the value and its integer, as the conversion reads them
  const bool valid = std::isfinite(source);
  const bool fits = valid && integral >= static_cast<double>(INT32_MIN) && integral <= static_cast<double>(INT32_MAX);
  std::int32_t converted = INT32_MIN;
  if (fits) {
    converted = static_cast<std::int32_t>(integral);
  }
  m_cregs[CR_FSR] = WithBit(m_cregs[CR_FSR], kFsrSe, valid ? 0U : 1U);
  m_cregs[CR_FSR] = WithBit(m_cregs[CR_FSR], kFsrAo, valid && !fits ? 1U : 0U);
  if (!fits && Bit(m_cregs[CR_FSR], kFsrFte) != 0) {
    m_cregs[CR_PSR] = WithBit(m_cregs[CR_PSR], kPsrFt, 1U);
    RaiseFault(I860Fault::kFloatingPoint);
    m_pending_trap = 1;
  }
  float result{};
  std::memcpy(&result, &converted, sizeof(result));
  set_fregval_s(static_cast<int>(fdest), result);
}

void NdI860::insn_unknown(std::uint32_t insn) { unrecog_opcode(m_pc, insn); }

inline void NdI860::decode_exec(std::uint32_t insn) {
  if (m_exiting_ifetch != 0) {
    return;
  }

  PrimaryHandler(insn)(*this, insn);
}

inline void NdI860::DimSwitch() {
  // Outside dual-instruction mode, and with no instruction asking for it, there is nothing to advance. Every cycle comes
  // through here.
  if (m_Dim == DualMode::None && !m_DimOp) {
    return;
  }

  switch (m_Dim) {
    case DualMode::None:
      if (m_DimOp) {
        m_Dim = DualMode::Temp;
      }
      break;
    case DualMode::Temp:
      m_Dim = m_DimOp ? DualMode::Full : DualMode::None;
      break;
    case DualMode::Full:
      if (!m_DimOp) {
        m_Dim = DualMode::Temp;
      }
      break;
  }
  m_DimOp = false;
}

void NdI860::HandleTrap(std::uint32_t savepc) {
  // A trap taken is an effect (`Effects()`).
  CountEffect();

  m_cregs[CR_FIR] = (m_pending_trap & TRAP_IN_DELAY_SLOT) != 0 ? m_DelaySlotPc : savepc;
  // The faults this trap was taken for count (`Faults()`), unless the external interrupt alone raised it.
  CountFaults((m_pending_trap & TRAP_NORMAL) != 0);
  m_fir_gets_trap_addr = 1;
  std::uint32_t &psr = m_cregs[CR_PSR];
  psr = WithBit(psr, kPsrPu, Bit(psr, kPsrU));
  psr = WithBit(psr, kPsrPim, Bit(psr, kPsrIm));
  psr = WithBit(psr, kPsrU, 0U);
  psr = WithBit(psr, kPsrIm, 0U);
  psr = WithBit(psr, kPsrDim, m_Dim != DualMode::None ? 1U : 0U);
  psr = WithBit(psr, kPsrDs, (m_Dim == DualMode::None && m_DimOp) || (m_Dim == DualMode::Temp && !m_DimOp) ? 1U : 0U);
  m_DimCc = false;
  m_DimCcValid = false;
  m_pc = kTrapVector;
}

void NdI860::ReturnFromTrap() {
  const bool dual_slot = Bit(m_cregs[CR_PSR], kPsrDs) != 0;
  if (Bit(m_cregs[CR_PSR], kPsrDim) != 0) {
    m_Dim = DualMode::Full;
    m_DimOp = !dual_slot;
  } else {
    m_Dim = DualMode::None;
    m_DimOp = dual_slot;
  }
  m_fir_gets_trap_addr = 0;
}

inline void NdI860::EndCycle() {
  if (m_FpOpSkipped) {
    m_FpOpSkipped = false;
    m_cregs[CR_PSR] &= ~kPsrKnf;
  }
  if ((m_pc & 4) == 0) {
    DimSwitch();
  }
}

void NdI860::TranslatedCycleEnds(NdI860 &core, std::uint32_t savepc, std::uint32_t start) {
  if (core.m_pending_trap) {
    // In the dual-instruction mode a trap in a pair's high instruction saves the address the cycle began at, as
    // `StepPair()` keeps it.
    const bool dual_high = (savepc & 4) != 0 && core.m_Dim != DualMode::None;
    core.HandleTrap(dual_high ? start : savepc);
    if (dual_high) {
      core.m_FpOpSkipped = false;
    }
  }
  core.EndCycle();
}

template <bool kPlainPair>
inline void NdI860::StepPair(std::size_t index) {
  // Only this thread writes the count, so it needs no atomic add.
  m_CyclesRun.store(m_CyclesRun.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);

  ClearFlow();
  m_DimCcValid = false;
  std::uint32_t savepc = m_pc;
  const bool starts_high = (m_pc & 4) != 0;
  // A plain or dual pair is in the cache, so it is read there without a fetch. Its handlers are taken before the first
  // instruction executes, as the pair itself is: a write of dirbase with ITI in the low slot leaves the high slot to
  // execute what was fetched.
  const std::uint64_t pair = kPlainPair ? m_InstructionCache[index] : ifetch64(m_pc);  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): InstructionCacheIndex() masks the index to the cache's size
  const DecodedPair decoded = kPlainPair ? m_DecodedPairs[index] : DecodedPair{};  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
  // Kept for the snapshot of a fault this or a later cycle takes (`TakeSnapshot()`).
  RecordPair(savepc, pair);
  const std::uint32_t first_insn = starts_high ? static_cast<std::uint32_t>(pair >> 32) : static_cast<std::uint32_t>(pair);

  if ((m_pc & 4) == 0) {
    if constexpr (kPlainPair) {
      if (decoded.kind == PairKind::kDual) {
        MarkDualInstruction(first_insn);
      }
      decoded.low(*this, first_insn);
    } else {
      MarkDualInstruction(first_insn);
      if (!SkipFloatingInstruction(first_insn)) {
        decode_exec(first_insn);
      }
    }

    if (m_pending_trap) {
      HandleTrap(savepc);
      goto done;  // NOLINT(cppcoreguidelines-avoid-goto): both ends of the cycle meet at its end, which the hot loop keeps in one place
    }
    if (m_pc_updated) {
      goto done;  // NOLINT(cppcoreguidelines-avoid-goto): as above
    }

    m_pc += 4;
    ClearFlow();
  }

  if ((m_pc & 4) != 0) {
    if (m_Dim == DualMode::None) {
      savepc = m_pc;
    }
    const auto high_insn = static_cast<std::uint32_t>(pair >> 32);
    if constexpr (kPlainPair) {
      decoded.high(*this, high_insn);
    } else if (!SkipFloatingInstruction(high_insn)) {
      decode_exec(high_insn);
    }

    if (m_pending_trap) {
      HandleTrap(savepc);
      if (m_Dim != DualMode::None) {
        m_FpOpSkipped = false;
      }
    } else if (!m_pc_updated) {
      m_pc += 4;
    }
  }

done:
  EndCycle();

  // The decoded form's caller takes the interrupt (`RunToBatchEnd()`).
  if constexpr (!kPlainPair) {
    TakeExternalInterrupt();
  }
}

inline void NdI860::TakeExternalInterrupt() {
  // Only the external interrupt sets TRAP_WAS_EXTERNAL.
  if (m_ExternalInterrupt && Bit(m_cregs[CR_PSR], kPsrIm) != 0) {
    m_cregs[CR_PSR] = WithBit(m_cregs[CR_PSR], kPsrIn, 1U);
    m_pending_trap |= TRAP_WAS_EXTERNAL;
  }
  if ((m_pending_trap & TRAP_WAS_EXTERNAL) != 0) {
    HandleTrap(m_pc);
  }
}

void NdI860::RunToBatchEnd() {
  // The same thread changes the external interrupt between calls of `RunCycles()` and `RunBatches()`
  // (`SetExternalInterrupt()`), so it holds for every batch of one.
  const bool interrupt = m_ExternalInterrupt;
  while (m_PairsRecorded < m_BatchEnd) {
    const std::uint32_t vaddr = m_pc & ~7U;
    const std::size_t index = InstructionCacheIndex(vaddr);
    // The decoded form leaves the floating-point instructions to their handlers, so PSR.KNF has to be clear for it,
    // and `m_FpOpSkipped` is, as `EndCycle()` clears it. With the interrupt asserted, PSR.IM has to be clear, so the
    // pair takes no interrupt; it stays clear to a block's end, as only st.c and bri set it, which end their block
    // (`TreatmentOf()` in i860_translator.cpp).
    const PairKind kind = m_DecodedPairs[index].kind;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): InstructionCacheIndex() masks the index to the cache's size
    if (m_UseDecodedPairs && m_InstructionCacheAddress[index] == vaddr && kind != PairKind::kGeneral && (m_cregs[CR_PSR] & kPsrKnf) == 0 &&  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
        !(interrupt && Bit(m_cregs[CR_PSR], kPsrIm) != 0)) {
      // A translated block runs as many plain and dual cycles as it can, and none where there is no block yet or the
      // block holds only plain pairs while the dual-instruction mode is on.
      if (!(m_UseTranslation && m_Translator->Run(*this))) {
        StepPair<true>(index);
      }
      if (interrupt) {
        TakeExternalInterrupt();
      }
    } else {
      StepPair<false>(index);
    }
  }
}

void NdI860::RunCycles(int count) {
  // Only the thread that runs the core pauses it, and never within a batch, so one look before the first pair answers
  // for all.
  if (count <= 0 || m_Halted.load(std::memory_order_relaxed)) {
    return;
  }
  // One batch, which a block never moves on from.
  m_BatchEnd = m_PairsRecorded + static_cast<std::size_t>(count);
  m_RoundEnd = m_BatchEnd;
  m_BatchStartEffects = m_Effects;
  RunToBatchEnd();
}

int NdI860::RunBatches(int batches, int batch_cycles) {  // NOLINT(bugprone-easily-swappable-parameters): how many batches, then how long each, as the runner asks
  m_BatchStartEffects = m_Effects;
  if (m_Halted.load(std::memory_order_relaxed)) {
    return 1;
  }
  const std::size_t start = m_PairsRecorded;
  m_BatchCycles = static_cast<std::size_t>(batch_cycles);
  m_BatchEnd = start + m_BatchCycles;
  m_RoundEnd = start + (static_cast<std::size_t>(batches) * m_BatchCycles);
  for (;;) {
    RunToBatchEnd();
    // A block that ended at a batch end has looked at it already, and this finds the same answer.
    if (m_BatchEnd >= m_RoundEnd || m_Effects == m_BatchStartEffects) {
      break;
    }
    m_BatchStartEffects = m_Effects;
    m_BatchEnd += m_BatchCycles;
  }
  return static_cast<int>((m_BatchEnd - start) / m_BatchCycles);
}

void NdI860::RunCycle() { RunCycles(1); }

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
