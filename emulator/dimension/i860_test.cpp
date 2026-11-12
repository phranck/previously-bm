/**
 * @file i860_test.cpp
 * @brief Executes the standalone i860 core against a synthetic CS8 ROM and memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860.hpp"

#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace {

using prvsly::dimension::Control;
using prvsly::dimension::NdI860;
using prvsly::test::Check;

constexpr const char *kName = "dimension i860";
constexpr std::uint32_t kResetPc = 0xffffff00;
constexpr std::uint32_t kRomBase = 0xfffe0000;
constexpr std::size_t kRomBytes = std::size_t{128} * 1024;

/** @brief Encodes `addu #immediate,isrc2,idest`. */
constexpr std::uint32_t AddImmediate(std::uint16_t immediate, std::uint32_t source2, std::uint32_t destination) {
  return 0x84000000U | (source2 << 21) | (destination << 16) | immediate;
}

/** @brief Encodes `ld.l isrc1(isrc2),idest`. */
constexpr std::uint32_t LoadLong(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x14000001U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `st.l isrc1,0(isrc2)`. */
constexpr std::uint32_t StoreLong(std::uint32_t source1, std::uint32_t source2) { return 0x1c000001U | (source2 << 21) | (source1 << 11); }

/** @brief Encodes `fld.d isrc1(isrc2),fdest`. */
constexpr std::uint32_t LoadDouble(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x20000000U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `fst.d fdest,isrc1(isrc2)`. */
constexpr std::uint32_t StoreDouble(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x28000000U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `fld.q isrc1(isrc2),fdest`. */
constexpr std::uint32_t LoadQuad(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x20000004U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `fst.q fdest,isrc1(isrc2)`. */
constexpr std::uint32_t StoreQuad(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x28000004U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `fix fsrc1,fdest` with selected precision. */
constexpr std::uint32_t Fix(std::uint32_t source1, std::uint32_t destination, bool source_double, bool result_double, bool pipelined) {
  return 0x48000032U | (source1 << 11) | (destination << 16) | (source_double ? 0x100U : 0U) | (result_double ? 0x80U : 0U) | (pipelined ? 0x400U : 0U);
}

/** @brief Encodes `st.c isrc1,csrc2`. */
constexpr std::uint32_t StoreControl(std::uint32_t source1, std::uint32_t control) { return 0x38000000U | (control << 21) | (source1 << 11); }

/** @brief Encodes `call lbroff`. */
constexpr std::uint32_t Call(std::uint32_t offset) { return 0x6c000000U | (offset & 0x03ffffffU); }

/** @brief Encodes `bri isrc1ni`. */
constexpr std::uint32_t BranchIndirect(std::uint32_t source1) { return 0x40000000U | (source1 << 11); }

/** @brief Encodes `bc lbroff`. */
constexpr std::uint32_t BranchIfCondition(std::uint32_t offset) { return 0x70000000U | (offset & 0x03ffffffU); }

/** @brief Encodes an FP add whose D bit requests dual-instruction mode. */
constexpr std::uint32_t DualFloatingAdd() { return 0x48000230U; }

/** @brief Encodes `pfgt.ss fsrc1,fsrc2,fdest`. */
constexpr std::uint32_t CompareGreater(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x48000034U | (source1 << 11) | (source2 << 21) | (destination << 16);
}

/** @brief An FP escape with its D bit set and an invalid extended opcode. */
constexpr std::uint32_t kIllegalDualFloating = 0x4800027fU;
/** @brief A reserved primary opcode that always takes an instruction trap. */
constexpr std::uint32_t kIllegalInstruction = 0x18000000U;

/** @brief Physical ROM and RAM, including the board's callback word order. */
class Memory final : public NdI860::Bus {
public:
  std::array<std::uint8_t, kRomBytes> rom{};       ///< CS8 bytes.
  std::array<std::uint8_t, 64> ram{};              ///< Physical data bytes.
  std::vector<std::string> calls;                  ///< Accesses, in callback order.

  /** @brief Writes an instruction into the ROM. @param address Its physical address. @param value The instruction. */
  void Instruction(std::uint32_t address, std::uint32_t value) {
    const std::size_t offset = address - kRomBase;
    for (std::size_t index = 0; index < 4; ++index) {
      rom.at(offset + index) = static_cast<std::uint8_t>(value >> (index * 8));
    }
  }

  /** @brief Reads an instruction word from the ROM. @param address Its physical address. @return The word. */
  std::uint32_t InstructionWord(std::uint32_t address) const {
    const std::size_t offset = address - kRomBase;
    return static_cast<std::uint32_t>(rom.at(offset)) | (static_cast<std::uint32_t>(rom.at(offset + 1)) << 8) |
           (static_cast<std::uint32_t>(rom.at(offset + 2)) << 16) | (static_cast<std::uint32_t>(rom.at(offset + 3)) << 24);
  }

  std::uint8_t Read8(std::uint32_t address, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 7;
    return physical < ram.size() ? ram.at(physical) : 0;
  }

  std::uint16_t Read16(std::uint32_t address, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 6;
    const std::uint16_t first = physical < ram.size() ? ram.at(physical) : 0;
    const std::uint16_t second = physical + 1 < ram.size() ? ram.at(physical + 1) : 0;
    return static_cast<std::uint16_t>((first << 8) | second);
  }

  std::uint32_t Read32(std::uint32_t address, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 4;
    uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
      const std::uint8_t byte = physical + index < ram.size() ? ram.at(physical + static_cast<std::uint32_t>(index)) : 0;
      value |= static_cast<std::uint32_t>(byte) << (24 - index * 8);
    }
    return value;
  }

  std::array<std::uint32_t, 2> Read64(std::uint32_t address, bool big_endian) override {
    calls.push_back("R64:" + std::to_string(address));
    if (address >= kRomBase && address - kRomBase <= kRomBytes - 8) {
      if (big_endian) {
        return {InstructionWord(address + 4), InstructionWord(address)};
      }
      return {InstructionWord(address), InstructionWord(address + 4)};
    }
    if (big_endian) {
      return {Read32(address + 4, true), Read32(address, true)};
    }
    return {Read32(address, true), Read32(address + 4, true)};
  }

  std::array<std::uint32_t, 4> Read128(std::uint32_t address, bool big_endian) override {
    calls.push_back("R128:" + std::to_string(address));
    if (address >= kRomBase && address - kRomBase <= kRomBytes - 16) {
      if (big_endian) {
        return {InstructionWord(address + 4), InstructionWord(address), InstructionWord(address + 12), InstructionWord(address + 8)};
      }
      return {InstructionWord(address), InstructionWord(address + 4), InstructionWord(address + 8), InstructionWord(address + 12)};
    }
    if (big_endian) {
      return {Read32(address + 4, true), Read32(address, true), Read32(address + 12, true), Read32(address + 8, true)};
    }
    return {Read32(address, true), Read32(address + 4, true), Read32(address + 8, true), Read32(address + 12, true)};
  }

  void Write8(std::uint32_t address, std::uint8_t value, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 7;
    if (physical < ram.size()) {
      ram.at(physical) = value;
    }
  }

  void Write16(std::uint32_t address, std::uint16_t value, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 6;
    if (physical < ram.size()) {
      ram.at(physical) = static_cast<std::uint8_t>(value >> 8);
    }
    if (physical + 1 < ram.size()) {
      ram.at(physical + 1) = static_cast<std::uint8_t>(value);
    }
  }

  void Write32(std::uint32_t address, std::uint32_t value, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 4;
    for (std::size_t index = 0; index < 4; ++index) {
      if (physical + index < ram.size()) {
        ram.at(physical + static_cast<std::uint32_t>(index)) = static_cast<std::uint8_t>(value >> (24 - index * 8));
      }
    }
  }

  void Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) override {
    calls.push_back("W64:" + std::to_string(address));
    if (big_endian) {
      Write32(address + 4, value.at(0), true);
      Write32(address, value.at(1), true);
    } else {
      Write32(address, value.at(0), true);
      Write32(address + 4, value.at(1), true);
    }
  }

  void Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) override {
    calls.push_back("W128:" + std::to_string(address));
    if (big_endian) {
      Write32(address + 4, value.at(0), true);
      Write32(address, value.at(1), true);
      Write32(address + 12, value.at(2), true);
      Write32(address + 8, value.at(3), true);
    } else {
      for (std::size_t index = 0; index < 4; ++index) {
        Write32(address + static_cast<std::uint32_t>(index * 4), value.at(index), true);
      }
    }
  }

  std::uint32_t ReadCs8(std::uint32_t address) override {
    calls.push_back("CS8:" + std::to_string(address));
    const std::size_t offset = address - kRomBase;
    return static_cast<std::uint32_t>(rom.at(offset)) | (static_cast<std::uint32_t>(rom.at(offset + 1)) << 8) |
           (static_cast<std::uint32_t>(rom.at(offset + 2)) << 16) | (static_cast<std::uint32_t>(rom.at(offset + 3)) << 24);
  }
};

/** @brief Checks aligned instruction fetches, cache hits and ITI invalidation. */
void TestInstructionCache() {
  {
    constexpr std::uint32_t code = kResetPc;
    Memory memory;
    memory.Instruction(code + 0, AddImmediate(1, 0, 2));
    memory.Instruction(code + 4, AddImmediate(1, 0, 1));
    NdI860 core{memory};
    core.WriteControl(Control::Dirbase, 0);
    core.RunCycle();
    Check(core.ReadInteger(1) == 1 && core.ReadInteger(2) == 1 && core.Pc() == code + 8 && std::ranges::count(memory.calls, "R64:" + std::to_string(code)) == 1,
          kName, "a non-CS8 pair uses the board's big-endian 64-bit instruction order");
  }
  {
    constexpr std::uint32_t code = kResetPc;
    Memory memory;
    memory.Instruction(code + 0, AddImmediate(0, 0, 0));
    memory.Instruction(code + 4, StoreControl(16, 2));
    NdI860 core{memory};
    core.WriteInteger(16, 0x280c6001);
    core.WriteControl(Control::Dirbase, 0);
    core.RunCycle();
    Check(core.Pc() == code + 8 && core.ReadControl(Control::Dirbase) == 0x280c6001 && (core.ReadControl(Control::Psr) & (1U << 10)) == 0,
          kName, "the second instruction of a pair is fetched before the first enables ATE");
  }
  {
    constexpr std::uint32_t code = kResetPc;
    Memory memory;
    memory.Instruction(code + 0, AddImmediate(0, 0, 0));
    memory.Instruction(code + 4, BranchIndirect(1));
    NdI860 core{memory};
    core.WriteInteger(1, code);
    core.WriteControl(Control::Dirbase, 0);
    core.RunCycle();
    memory.Instruction(code + 4, kIllegalInstruction);
    core.RunCycle();
    Check(core.Pc() == code && (core.ReadControl(Control::Psr) & (1U << 8)) == 0 && std::ranges::count(memory.calls, "R64:" + std::to_string(code)) == 1,
          kName, "a tagged instruction pair is not fetched again even after its data page changes");
  }
  {
    constexpr std::uint32_t code = kResetPc;
    Memory memory;
    memory.Instruction(code + 0, AddImmediate(0, 0, 0));
    memory.Instruction(code + 4, StoreControl(16, 2));
    memory.Instruction(code + 8, AddImmediate(0, 0, 0));
    memory.Instruction(code + 12, BranchIndirect(1));
    NdI860 core{memory};
    core.WriteInteger(16, 0x20);
    core.WriteInteger(1, code);
    core.WriteControl(Control::Dirbase, 0);
    core.RunCycle();
    core.RunCycle();
    core.RunCycle();
    core.RunCycle();
    Check(core.Pc() == code && std::ranges::count(memory.calls, "R64:" + std::to_string(code)) == 2 &&
              std::ranges::count(memory.calls, "R64:" + std::to_string(code + 8)) == 1,
          kName, "ITI invalidates the tagged instruction pair");
  }
}

/** @brief Checks reset and one aligned pair of ordinary instructions. */
void TestResetAndArithmetic() {
  Memory memory;
  memory.Instruction(kResetPc, AddImmediate(1, 0, 1));
  memory.Instruction(kResetPc + 4, AddImmediate(1, 1, 2));
  NdI860 core{memory};
  Check(core.Pc() == kResetPc && core.ReadControl(Control::Dirbase) == 0x80 && core.ReadControl(Control::Epsr) == 0x00040601,
        kName, "reset selects the reset PC, CS8 and the NeXTdimension EPSR");
  core.RunCycle();
  Check(core.ReadInteger(1) == 1 && core.ReadInteger(2) == 2 && core.Pc() == kResetPc + 8,
        kName, "one aligned cycle executes both scalar instructions and advances by eight");
  Check(memory.calls == std::vector<std::string>{"CS8:4294967040", "CS8:4294967041", "CS8:4294967042", "CS8:4294967043",
                                                 "CS8:4294967044", "CS8:4294967045", "CS8:4294967046", "CS8:4294967047"},
        kName, "one aligned pair is fetched through CS8");
  core.Pause(true);
  Check(core.IsHalted(), kName, "pausing reports a halted core");
  core.RunCycle();
  Check(core.Pc() == kResetPc + 8, kName, "a halted core does not execute");
  core.Pause(false);
  Check(!core.IsHalted(), kName, "resuming reports a running core");
  core.WriteInteger(0, 99);
  Check(core.ReadInteger(0) == 0, kName, "integer register zero cannot be written");
}

/** @brief Checks that the core counts the pairs it executes, and only those. */
void TestCycleCount() {
  Memory memory;
  memory.Instruction(kResetPc, AddImmediate(1, 0, 1));
  memory.Instruction(kResetPc + 4, AddImmediate(1, 1, 2));
  memory.Instruction(kResetPc + 8, kIllegalInstruction);
  NdI860 core{memory};
  Check(core.CyclesRun() == 0, kName, "a new core has run no cycle");
  core.RunCycle();
  Check(core.CyclesRun() == 1, kName, "one executed pair counts as one cycle");
  core.Pause(true);
  core.RunCycle();
  Check(core.CyclesRun() == 1, kName, "a paused core counts no cycle");
  core.Pause(false);
  core.RunCycle();
  Check(core.CyclesRun() == 2 && core.Pc() == kResetPc, kName, "a pair that traps counts as a cycle");
  core.Reset();
  Check(core.CyclesRun() == 2, kName, "a reset keeps the count");
  core.RunCycle();
  Check(core.CyclesRun() == 3, kName, "the count goes on after a reset");
}

/** @brief Enters DIM through D bits and checks a delayed call with two delay instructions. */
void TestDualAndDelayedCall() {
  Memory branch;
  branch.Instruction(kResetPc, DualFloatingAdd());
  branch.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
  branch.Instruction(kResetPc + 8, DualFloatingAdd());
  branch.Instruction(kResetPc + 12, AddImmediate(0, 0, 0));
  branch.Instruction(kResetPc + 16, Call(2));
  branch.Instruction(kResetPc + 20, AddImmediate(9, 0, 3));
  branch.Instruction(kResetPc + 24, AddImmediate(1, 3, 3));
  branch.Instruction(kResetPc + 28, AddImmediate(1, 0, 4));
  NdI860 delayed{branch};
  delayed.RunCycle();
  delayed.RunCycle();
  Check(delayed.Pc() == kResetPc + 16, kName, "two D-bit instructions enter dual-instruction mode");
  delayed.RunCycle();
  Check(delayed.Pc() == kResetPc + 28 && delayed.ReadInteger(1) == kResetPc + 28,
        kName, "a DIM call targets and returns to the original PC plus twelve");
  Check(delayed.ReadInteger(3) == 10, kName, "both instructions of the DIM delay sequence execute");
}

/** @brief Checks data endianness and wide floating-point accesses. */
void TestDataEndiannessAndWidths() {
  Memory memory;
  constexpr std::array<std::uint8_t, 16> bytes{'H', 'G', 'F', 'E', 'D', 'C', 'B', 'A', 8, 7, 6, 5, 4, 3, 2, 1};
  std::ranges::copy(bytes, memory.ram.begin());
  memory.Instruction(kResetPc, LoadLong(0, 2, 3));
  memory.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
  memory.Instruction(kResetPc + 8, LoadLong(0, 2, 4));
  memory.Instruction(kResetPc + 12, LoadDouble(0, 2, 14));
  memory.Instruction(kResetPc + 16, LoadDouble(0, 2, 6));
  memory.Instruction(kResetPc + 20, LoadQuad(0, 2, 8));
  memory.Instruction(kResetPc + 24, StoreQuad(0, 2, 8));
  memory.Instruction(kResetPc + 28, AddImmediate(0, 0, 0));
  memory.Instruction(kResetPc + 32, StoreDouble(0, 2, 14));
  memory.Instruction(kResetPc + 36, StoreLong(5, 2));
  NdI860 core{memory};
  core.WriteInteger(2, 0);
  core.RunCycle();
  Check(core.ReadInteger(3) == 0x44434241, kName, "little-endian integer load");
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | (1U << 23));
  core.RunCycle();
  Check(core.ReadInteger(4) == 0x48474645, kName, "big-endian integer load");
  Check(core.ReadFloat64Bits(14) == 0x4847464544434241ULL, kName, "big-endian 64-bit floating-point load");
  Check(std::ranges::find(memory.calls, "R64:0") != memory.calls.end(), kName, "a 64-bit load is one bus transaction");
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) & ~(1U << 23));
  core.RunCycle();
  Check(core.ReadFloat64Bits(6) == 0x4142434445464748ULL, kName, "little-endian 64-bit floating-point load");
  Check(std::ranges::find(memory.calls, "R128:0") != memory.calls.end(), kName, "a 128-bit load is one bus transaction");
  core.RunCycle();
  Check(std::ranges::find(memory.calls, "W128:0") != memory.calls.end(), kName, "a 128-bit store is one bus transaction");
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | (1U << 23));
  core.WriteInteger(5, 0x48474645);
  core.RunCycle();
  Check(core.ReadFloat64Bits(14) == 0x4847464544434241ULL && std::ranges::find(memory.calls, "W64:0") != memory.calls.end(),
        kName, "a big-endian 64-bit store preserves the loaded value and is one transaction");
  Check(std::ranges::equal(std::array<std::uint8_t, 4>{'H', 'G', 'F', 'E'}, std::span<const std::uint8_t>{memory.ram}.first<4>()),
        kName, "a big-endian integer store writes the most significant byte first");
}

/** @brief Checks exact 64- and 128-bit values through the board's callback order. */
void TestWideFloatingPointLayout() {
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 8> bytes{0xEF, 0xCD, 0xAB, 0x89, 0x67, 0x45, 0x23, 0x01};
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadDouble(0, 2, 6));
    memory.Instruction(kResetPc + 4, StoreDouble(0, 2, 6));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.RunCycle();
    Check(core.ReadFloat64Bits(6) == 0x0123456789ABCDEFULL, kName, "a little-endian 64-bit load preserves every bit");
    Check(std::ranges::equal(bytes, std::span<const std::uint8_t>{memory.ram}.first<8>()), kName, "a little-endian 64-bit store preserves physical bytes");
  }
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 8> bytes{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadDouble(0, 2, 6));
    memory.Instruction(kResetPc + 4, StoreDouble(0, 2, 6));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | (1U << 23));
    core.RunCycle();
    Check(core.ReadFloat64Bits(6) == 0x0123456789ABCDEFULL, kName, "a big-endian 64-bit load preserves every bit");
    Check(std::ranges::equal(bytes, std::span<const std::uint8_t>{memory.ram}.first<8>()), kName, "a big-endian 64-bit store preserves physical bytes");
  }
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 16> bytes{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadQuad(0, 2, 8));
    memory.Instruction(kResetPc + 4, StoreQuad(0, 2, 8));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.RunCycle();
    Check(core.ReadFloat64Bits(10) == 0xFFEEDDCCBBAA9988ULL && core.ReadFloat64Bits(8) == 0x7766554433221100ULL,
          kName, "a little-endian 128-bit load preserves both doubles and their register order");
    Check(std::ranges::equal(bytes, std::span<const std::uint8_t>{memory.ram}.first<16>()), kName, "a little-endian 128-bit store preserves physical bytes");
  }
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 16> bytes{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadQuad(0, 2, 8));
    memory.Instruction(kResetPc + 4, StoreQuad(0, 2, 8));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | (1U << 23));
    core.RunCycle();
    Check(core.ReadFloat64Bits(8) == 0x0011223344556677ULL && core.ReadFloat64Bits(10) == 0x8899AABBCCDDEEFFULL,
          kName, "a big-endian 128-bit load puts the double at the address into the lower register pair, as two 64-bit loads do");
    Check(std::ranges::equal(bytes, std::span<const std::uint8_t>{memory.ram}.first<16>()), kName, "a big-endian 128-bit store preserves physical bytes");
  }
  {
    // What a copy does that reads sixteen bytes at once and writes them eight at a time, as the NeXTdimension's window server moves a window.
    Memory memory;
    constexpr std::array<std::uint8_t, 16> bytes{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF};
    constexpr std::uint32_t kFirstCopy = 16;
    constexpr std::uint32_t kSecondCopy = 24;
    constexpr std::uint32_t kThirdCopy = 32;
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadQuad(0, 2, 8));
    memory.Instruction(kResetPc + 4, StoreDouble(3, 2, 8));
    memory.Instruction(kResetPc + 8, StoreDouble(4, 2, 10));
    memory.Instruction(kResetPc + 12, LoadDouble(0, 2, 12));
    memory.Instruction(kResetPc + 16, LoadDouble(6, 2, 14));
    memory.Instruction(kResetPc + 20, StoreQuad(5, 2, 12));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.WriteInteger(3, kFirstCopy);
    core.WriteInteger(4, kSecondCopy);
    core.WriteInteger(5, kThirdCopy);
    core.WriteInteger(6, 8);
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | (1U << 23));
    core.RunCycle();
    core.RunCycle();
    core.RunCycle();
    const std::span<const std::uint8_t> ram{memory.ram};
    Check(std::ranges::equal(bytes, ram.subspan(kFirstCopy, bytes.size())), kName,
          "big-endian, sixteen bytes loaded as a quad and stored as two doubles arrive in their order");
    Check(std::ranges::equal(bytes, ram.subspan(kThirdCopy, bytes.size())), kName,
          "big-endian, sixteen bytes loaded as two doubles and stored as a quad arrive in their order");
  }
}

/** @brief Checks saved DIM and DS bits, delay FIR, and restoration through `bri`. */
void TestTrapAndDualState() {
  constexpr std::uint32_t dim = 1U << 14;
  constexpr std::uint32_t ds = 1U << 13;
  {
    Memory memory;
    memory.Instruction(kResetPc, kIllegalDualFloating);
    NdI860 core{memory};
    core.RunCycle();
    Check((core.ReadControl(Control::Psr) & (dim | ds)) == ds && core.ReadControl(Control::Fir) == kResetPc,
          kName, "a D-bit FP trap from DIM_NONE saves DIM clear and DS set");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, DualFloatingAdd());
    memory.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
    memory.Instruction(kResetPc + 8, kIllegalInstruction);
    NdI860 core{memory};
    core.RunCycle();
    core.RunCycle();
    Check((core.ReadControl(Control::Psr) & (dim | ds)) == (dim | ds) && core.ReadControl(Control::Fir) == kResetPc + 8,
          kName, "a non-DIM trap from DIM_TEMP saves both DIM and DS");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, DualFloatingAdd());
    memory.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
    memory.Instruction(kResetPc + 8, DualFloatingAdd());
    memory.Instruction(kResetPc + 12, AddImmediate(0, 0, 0));
    memory.Instruction(kResetPc + 16, kIllegalInstruction);
    NdI860 core{memory};
    core.RunCycle();
    core.RunCycle();
    core.RunCycle();
    Check((core.ReadControl(Control::Psr) & (dim | ds)) == dim && core.ReadControl(Control::Fir) == kResetPc + 16,
          kName, "a trap from DIM_FULL saves DIM set and DS clear");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, Call(2));
    memory.Instruction(kResetPc + 4, kIllegalInstruction);
    memory.Instruction(kResetPc + 8, AddImmediate(0, 0, 0));
    NdI860 core{memory};
    core.RunCycle();
    Check(core.Pc() == kResetPc && core.ReadControl(Control::Fir) == kResetPc + 4,
          kName, "a delay-slot trap records the delay slot's first PC in FIR");
  }
  {
    Memory memory;
    constexpr std::uint32_t code = kResetPc - 0x100;
    memory.Instruction(kResetPc, BranchIndirect(1));
    memory.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
    memory.Instruction(kResetPc + 8, AddImmediate(0, 0, 0));
    memory.Instruction(code, kIllegalDualFloating);
    memory.Instruction(code + 4, AddImmediate(0, 0, 0));
    memory.Instruction(code + 8, kIllegalInstruction);
    NdI860 core{memory};
    core.WriteInteger(1, code);
    core.RunCycle();
    Check(core.Pc() == code, kName, "the initial indirect branch reaches the test code");
    core.RunCycle();
    Check((core.ReadControl(Control::Psr) & (dim | ds)) == ds, kName, "the first trap establishes DIM_NONE with DIM_OP pending");
    core.WriteInteger(1, code + 8);
    core.RunCycle();
    Check(core.Pc() == code + 8 && (core.ReadControl(Control::Psr) & 0x1f00U) == 0,
          kName, "bri returns to its target and clears the old trap bits");
    core.RunCycle();
    Check((core.ReadControl(Control::Psr) & (dim | ds)) == (dim | ds),
          kName, "bri restores DIM_OP so the next boundary enters DIM_TEMP");
  }
}

/** @brief Checks saved CC for a DIM branch and KNF suppression of FP instructions. */
void TestConditionCodeAndKnf() {
  {
    Memory memory;
    memory.Instruction(kResetPc, DualFloatingAdd());
    memory.Instruction(kResetPc + 4, AddImmediate(0, 0, 0));
    memory.Instruction(kResetPc + 8, CompareGreater(2, 4, 6));
    memory.Instruction(kResetPc + 12, BranchIfCondition(1));
    NdI860 core{memory};
    core.WriteFloat32Bits(2, 0x3f800000U);
    core.WriteFloat32Bits(4, 0x40000000U);
    core.RunCycle();
    core.WriteControl(Control::Psr, 1U << 2);
    core.RunCycle();
    Check(core.Pc() == kResetPc + 20 && (core.ReadControl(Control::Psr) & (1U << 2)) == 0,
          kName, "a DIM conditional branch uses the CC saved before the FP comparison");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, Fix(2, 4, false, true, false));
    memory.Instruction(kResetPc + 4, AddImmediate(7, 0, 5));
    memory.Instruction(kResetPc + 8, AddImmediate(1, 5, 5));
    memory.Instruction(kResetPc + 12, Fix(2, 4, false, true, false));
    memory.Instruction(kResetPc + 16, Fix(2, 4, false, true, false));
    memory.Instruction(kResetPc + 20, Fix(2, 4, false, true, false));
    NdI860 core{memory};
    core.WriteFloat32Bits(2, 0x3fc00000U);
    core.WriteControl(Control::Psr, 1U << 15);
    core.RunCycle();
    Check(core.ReadFloat32Bits(4) == 0 && core.ReadInteger(5) == 7 && (core.ReadControl(Control::Psr) & (1U << 15)) == 0,
          kName, "KNF skips a low FP instruction, executes the high core instruction, and then clears");
    core.WriteControl(Control::Psr, 1U << 15);
    core.RunCycle();
    Check(core.ReadFloat32Bits(4) == 0 && core.ReadInteger(5) == 8 && (core.ReadControl(Control::Psr) & (1U << 15)) == 0,
          kName, "KNF skips a high FP instruction after the low core instruction");
    core.WriteControl(Control::Psr, 1U << 15);
    core.RunCycle();
    Check(core.ReadFloat32Bits(4) == 2 && (core.ReadControl(Control::Psr) & (1U << 15)) == 0,
          kName, "the high FP instruction executes when the low one consumed KNF");
  }
}

/** @brief Checks scalar fix in every FSR rounding mode, including double input. */
void TestFixRounding() {
  constexpr std::array<std::int32_t, 4> positive{2, 1, 2, 1};
  constexpr std::array<std::int32_t, 4> negative{-2, -2, -1, -1};
  for (std::uint32_t mode = 0; mode < 4; ++mode) {
    Memory memory;
    memory.Instruction(kResetPc, Fix(2, 4, false, true, false));
    NdI860 core{memory};
    core.WriteControl(Control::Fsr, mode << 2);
    core.WriteFloat32Bits(2, 0x3fc00000U);
    core.RunCycle();
    Check(static_cast<std::int32_t>(core.ReadFloat32Bits(4)) == positive.at(mode), kName, "fix rounds +1.5 by FSR.RM");
    Memory negative_memory;
    negative_memory.Instruction(kResetPc, Fix(2, 4, false, true, false));
    NdI860 negative_core{negative_memory};
    negative_core.WriteControl(Control::Fsr, mode << 2);
    negative_core.WriteFloat32Bits(2, 0xbfc00000U);
    negative_core.RunCycle();
    Check(static_cast<std::int32_t>(negative_core.ReadFloat32Bits(4)) == negative.at(mode), kName, "fix rounds -1.5 by FSR.RM");
  }
  Memory doubled;
  doubled.Instruction(kResetPc, Fix(2, 4, true, true, false));
  NdI860 core{doubled};
  core.WriteFloat64Bits(2, 0x3ff8000000000000ULL);
  core.RunCycle();
  Check(core.ReadFloat32Bits(4) == 2, kName, "fix accepts a double-precision source");
}

/** @brief Checks external interrupt levels, FIR after a pair, and an illegal instruction. */
void TestInterruptAndIllegalInstruction() {
  Memory memory;
  memory.Instruction(kResetPc, AddImmediate(1, 0, 1));
  memory.Instruction(kResetPc + 4, AddImmediate(1, 0, 2));
  memory.Instruction(kResetPc + 8, AddImmediate(1, 0, 3));
  NdI860 core{memory};
  core.SetExternalInterrupt(true);
  Check((core.ReadControl(Control::Epsr) & (1U << 17)) != 0, kName, "raising INT sets EPSR.INT even while IM is clear");
  core.RunCycle();
  Check(core.Pc() == kResetPc + 8, kName, "a raised INT does not trap while IM is clear");
  core.SetExternalInterrupt(false);
  core.WriteControl(Control::Psr, 1U << 4);
  core.RunCycle();
  Check(core.Pc() == kResetPc + 16, kName, "lowering INT before IM is enabled prevents the trap");
  core.SetExternalInterrupt(true);
  core.RunCycle();
  Check(core.Pc() == kResetPc && core.ReadControl(Control::Fir) == kResetPc + 24,
        kName, "an external trap uses the PC after the completed aligned pair");
  Check((core.ReadControl(Control::Psr) & (1U << 4)) == 0, kName, "the trap masks further interrupts");
  core.SetExternalInterrupt(false);
  Check((core.ReadControl(Control::Epsr) & (1U << 17)) == 0, kName, "lowering INT clears EPSR.INT");

  Memory illegal;
  illegal.Instruction(kResetPc, kIllegalInstruction);
  NdI860 trapped{illegal};
  trapped.RunCycle();
  Check(trapped.Pc() == kResetPc && (trapped.ReadControl(Control::Psr) & (1U << 8)) != 0 && trapped.ReadControl(Control::Fir) == kResetPc,
        kName, "an unrecognized opcode takes an instruction trap");
}

}  // namespace

int main() {
  TestInstructionCache();
  TestResetAndArithmetic();
  TestCycleCount();
  TestDualAndDelayedCall();
  TestDataEndiannessAndWidths();
  TestWideFloatingPointLayout();
  TestTrapAndDualState();
  TestConditionCodeAndKnf();
  TestFixRounding();
  TestInterruptAndIllegalInstruction();
  return prvsly::test::Finish();
}
