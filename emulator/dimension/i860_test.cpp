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
#include <cstdio>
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
/** @brief The physical RAM's size: `65536` bytes from address `0`, sixteen pages for page tables and data. */
constexpr std::size_t kRamBytes = std::size_t{64} * 1024;
/** @brief The size of a page the memory offers as plain RAM: `4096` bytes. */
constexpr std::uint32_t kPlainPageBytes = 4096;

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

/** @brief Encodes `ld.b r0(isrc2),idest`. */
constexpr std::uint32_t LoadByte(std::uint32_t source2, std::uint32_t destination) { return (source2 << 21) | (destination << 16); }

/** @brief Encodes `ld.s r0(isrc2),idest`. */
constexpr std::uint32_t LoadShort(std::uint32_t source2, std::uint32_t destination) { return 0x10000000U | (source2 << 21) | (destination << 16); }

/** @brief Encodes `st.b isrc1,0(isrc2)`. */
constexpr std::uint32_t StoreByte(std::uint32_t source1, std::uint32_t source2) { return 0x0c000000U | (source2 << 21) | (source1 << 11); }

/** @brief Encodes `st.s isrc1,0(isrc2)`. */
constexpr std::uint32_t StoreShort(std::uint32_t source1, std::uint32_t source2) { return 0x1c000000U | (source2 << 21) | (source1 << 11); }

/** @brief Encodes `fld.l isrc1(isrc2),fdest`. */
constexpr std::uint32_t LoadSingle(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x20000002U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `fst.l fdest,isrc1(isrc2)`. */
constexpr std::uint32_t StoreSingle(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x28000002U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `pst.d fdest,0(isrc2)`, which stores the bytes of the pixels PSR.PM chooses. */
constexpr std::uint32_t StorePixels(std::uint32_t source2, std::uint32_t destination) { return 0x3c000000U | (source2 << 21) | (destination << 16); }

/** @brief Encodes `br lbroff`. */
constexpr std::uint32_t Branch(std::int32_t offset) { return 0x68000000U | (static_cast<std::uint32_t>(offset) & 0x03ffffffU); }

/** @brief An FP escape with its D bit set and an invalid extended opcode. */
constexpr std::uint32_t kIllegalDualFloating = 0x4800027fU;
/** @brief A reserved primary opcode that always takes an instruction trap. */
constexpr std::uint32_t kIllegalInstruction = 0x18000000U;
/** @brief An instruction that changes no register a test reads: `addu 0,r0,r0`. */
constexpr std::uint32_t kNoOperation = AddImmediate(0, 0, 0);

/** @brief A page's size: `4096` bytes. */
constexpr std::uint32_t kPageBytes = 4096;
/** @brief A directory or table entry's P bit: the page is present. */
constexpr std::uint32_t kEntryPresent = 1U << 0;
/** @brief Its W bit: the page may be written in user mode, and by the supervisor under EPSR.WP. */
constexpr std::uint32_t kEntryWritable = 1U << 1;
/** @brief Its U bit: the page may be reached in user mode. */
constexpr std::uint32_t kEntryUser = 1U << 2;
/** @brief Its A bit, which a walk sets. */
constexpr std::uint32_t kEntryAccessed = 1U << 5;
/** @brief A table entry's D bit, without which a store traps. */
constexpr std::uint32_t kEntryDirty = 1U << 6;
/** @brief A page every access is allowed on: present, writable, for user mode, and dirty. */
constexpr std::uint32_t kEntryOpen = kEntryPresent | kEntryWritable | kEntryUser | kEntryDirty;
/** @brief PSR.U: user mode. */
constexpr std::uint32_t kPsrUser = 1U << 6;
/** @brief PSR.DAT: a data access trapped. */
constexpr std::uint32_t kPsrDataTrap = 1U << 11;
/** @brief EPSR.WP: the supervisor cannot write read-only pages either. */
constexpr std::uint32_t kEpsrWriteProtect = 1U << 14;
/** @brief EPSR.BE: data is big-endian. */
constexpr std::uint32_t kEpsrBigEndian = 1U << 23;
/** @brief `dirbase`'s ITI bit, which also empties the instruction cache. */
constexpr std::uint32_t kDirbaseInvalidate = 1U << 5;
/** @brief The page directory's physical address in the paging tests. */
constexpr std::uint32_t kDirectory = 0x1000;
/** @brief The physical address of the page table for the low 4 MiB, where the data pages are. */
constexpr std::uint32_t kLowTable = 0x2000;
/** @brief The physical address of the page table for the top 4 MiB, where the ROM's code is. */
constexpr std::uint32_t kHighTable = 0x3000;
/** @brief The first physical page for data; the pages after it are data too. */
constexpr std::uint32_t kFirstFrame = 0x4000;
/** @brief The first virtual data page; the pages after it are data too. */
constexpr std::uint32_t kDataPage = 0x00010000;
/** @brief `dirbase` with the directory, translation on and CS8 off. */
constexpr std::uint32_t kPaging = kDirectory | 1U;

/** @brief Physical ROM and RAM, including the board's callback word order. */
class Memory final : public NdI860::Bus {
public:
  std::vector<std::uint8_t> rom = std::vector<std::uint8_t>(kRomBytes);  ///< CS8 bytes, `kRomBytes` of them, all `0` at the start. On the heap, as is the RAM, so that the many memories of the tests do not fill the stack.
  std::vector<std::uint8_t> ram = std::vector<std::uint8_t>(kRamBytes);  ///< Physical data bytes, `kRamBytes` of them, all `0` at the start.
  std::vector<std::string> calls;                  ///< The core's accesses, in callback order: `R32`, `W32`, `R64`, `W64`, `R128`, `W128` or `CS8`, a colon and the address in decimal.
  bool plain = false;                              ///< Whether the RAM's pages are offered as plain RAM (`PlainPage()`): `false` at the start, so every access is a call.

  /** @brief Reads a big-endian word from the RAM. @param physical Its first byte's index. @return The word, with `0` for every byte beyond the RAM. */
  std::uint32_t Word(std::uint32_t physical) const {
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
      const std::uint8_t byte = physical + index < ram.size() ? ram.at(physical + static_cast<std::uint32_t>(index)) : 0;
      value |= static_cast<std::uint32_t>(byte) << (24 - index * 8);
    }
    return value;
  }

  /** @brief Writes a big-endian word into the RAM. @param physical Its first byte's index; bytes beyond the RAM are dropped. @param value The word. */
  void SetWord(std::uint32_t physical, std::uint32_t value) {
    for (std::size_t index = 0; index < 4; ++index) {
      if (physical + index < ram.size()) {
        ram.at(physical + static_cast<std::uint32_t>(index)) = static_cast<std::uint8_t>(value >> (24 - index * 8));
      }
    }
  }

  /** @brief Reads a page table entry as the core reads it, in little-endian mode, without recording a call. @param address The entry's address. @return The entry. */
  std::uint32_t Entry(std::uint32_t address) const { return Word(address ^ 4); }

  /** @brief Writes a page table entry as the core writes it, in little-endian mode, without recording a call. @param address The entry's address. @param value The entry. */
  void SetEntry(std::uint32_t address, std::uint32_t value) { SetWord(address ^ 4, value); }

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
    calls.push_back("R32:" + std::to_string(address));
    return Word(big_endian ? address : address ^ 4);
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
      return {Word(address + 4), Word(address)};
    }
    return {Word(address), Word(address + 4)};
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
      return {Word(address + 4), Word(address), Word(address + 12), Word(address + 8)};
    }
    return {Word(address), Word(address + 4), Word(address + 8), Word(address + 12)};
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
    calls.push_back("W32:" + std::to_string(address));
    SetWord(big_endian ? address : address ^ 4, value);
  }

  void Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) override {
    calls.push_back("W64:" + std::to_string(address));
    if (big_endian) {
      SetWord(address + 4, value.at(0));
      SetWord(address, value.at(1));
    } else {
      SetWord(address, value.at(0));
      SetWord(address + 4, value.at(1));
    }
  }

  void Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) override {
    calls.push_back("W128:" + std::to_string(address));
    if (big_endian) {
      SetWord(address + 4, value.at(0));
      SetWord(address, value.at(1));
      SetWord(address + 12, value.at(2));
      SetWord(address + 8, value.at(3));
    } else {
      for (std::size_t index = 0; index < 4; ++index) {
        SetWord(address + static_cast<std::uint32_t>(index * 4), value.at(index));
      }
    }
  }

  std::uint8_t *PlainPage(std::uint32_t address) override {
    const std::uint32_t page = address & ~(kPlainPageBytes - 1);
    if (!plain || page > ram.size() - kPlainPageBytes) {
      // What a bus without plain RAM answers, which is the bus's own default.
      return NdI860::Bus::PlainPage(address);
    }
    return std::span{ram}.subspan(page, kPlainPageBytes).data();
  }

  std::uint32_t ReadCs8(std::uint32_t address) override {
    calls.push_back("CS8:" + std::to_string(address));
    const std::size_t offset = address - kRomBase;
    return static_cast<std::uint32_t>(rom.at(offset)) | (static_cast<std::uint32_t>(rom.at(offset + 1)) << 8) |
           (static_cast<std::uint32_t>(rom.at(offset + 2)) << 16) | (static_cast<std::uint32_t>(rom.at(offset + 3)) << 24);
  }
};

/** @brief The address of the directory's entry for a virtual address. @param address The virtual address. @return The entry's physical address. */
constexpr std::uint32_t DirectoryEntry(std::uint32_t address) { return kDirectory + ((address >> 22) << 2); }

/** @brief The address of a page table's entry for a virtual address. @param table The table's physical address. @param address The virtual address. @return The entry's physical address. */
constexpr std::uint32_t TableEntry(std::uint32_t table, std::uint32_t address) { return table + (((address >> 12) & 0x3ffU) << 2); }

/** @brief The address of a data page's entry in the low table. @param page The virtual page. @return The entry's physical address. */
constexpr std::uint32_t DataEntry(std::uint32_t page) { return TableEntry(kLowTable, page); }

/**
 * @brief Builds the directory with both tables, and maps the ROM's page of the reset PC onto itself for every mode.
 * @param memory The memory, whose RAM gets the entries.
 */
void BuildPageTables(Memory &memory) {
  memory.SetEntry(DirectoryEntry(kDataPage), kLowTable | kEntryPresent | kEntryWritable | kEntryUser);
  memory.SetEntry(DirectoryEntry(kResetPc), kHighTable | kEntryPresent | kEntryWritable | kEntryUser);
  memory.SetEntry(TableEntry(kHighTable, kResetPc), (kResetPc & ~(kPageBytes - 1)) | kEntryPresent | kEntryUser);
}

/** @brief How often the core read one page table entry. @param memory The memory. @param entry The entry's physical address. @return The count of its reads. */
std::ptrdiff_t Reads(const Memory &memory, std::uint32_t entry) { return std::ranges::count(memory.calls, "R32:" + std::to_string(entry)); }

/**
 * @brief The address of a step's pair.
 *
 * The paging tests run steps: one instruction and a no-operation, then `bri r1` and its delay slot, which lead to the
 * next step. The trap vector holds `bri r1` too, so a step that traps leads on the same way.
 *
 * @param step The step's number, from `0`.
 * @return Its first instruction's virtual and physical address in the ROM.
 */
constexpr std::uint32_t StepAddress(std::uint32_t step) { return kResetPc + 8 + (step * 16); }

/**
 * @brief Writes an instruction the core fetches without CS8.
 *
 * The bus gives such a pair as a big-endian 64-bit word, whose first instruction is the word at the higher address.
 * So the instruction for an address is the ROM's word at that address with bit 2 flipped.
 *
 * @param memory The memory.
 * @param address The instruction's virtual and physical address.
 * @param instruction The instruction.
 */
void PutPagedInstruction(Memory &memory, std::uint32_t address, std::uint32_t instruction) { memory.Instruction(address ^ 4U, instruction); }

/** @brief Writes `bri r1` and its delay slot. @param memory The memory. @param address The pair's address. */
void PutDispatch(Memory &memory, std::uint32_t address) {
  PutPagedInstruction(memory, address, BranchIndirect(1));
  PutPagedInstruction(memory, address + 4, kNoOperation);
}

/** @brief Writes a step. @param memory The memory. @param step The step's number. @param instruction Its instruction. */
void PutStep(Memory &memory, std::uint32_t step, std::uint32_t instruction) {
  PutPagedInstruction(memory, StepAddress(step), instruction);
  PutPagedInstruction(memory, StepAddress(step) + 4, kNoOperation);
  PutDispatch(memory, StepAddress(step) + 8);
}

/** @brief Runs a step from the `bri r1` the PC stands at. @param core The core. @param step The step's number. */
void RunStep(NdI860 &core, std::uint32_t step) {
  core.WriteInteger(1, StepAddress(step));
  core.RunCycle();
  core.RunCycle();
}

/**
 * @brief Prepares a core for the paging tests: big-endian data, the page tables of `BuildPageTables()` and the trap
 *        vector's `bri r1`.
 * @param memory The core's memory.
 * @param core The core.
 */
void StartPaging(Memory &memory, NdI860 &core) {
  BuildPageTables(memory);
  PutDispatch(memory, kResetPc);
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | kEpsrBigEndian);
  core.WriteControl(Control::Dirbase, kPaging);
}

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

/** @brief Checks that a walked page is answered without the page tables, and every way the cache is emptied. */
void TestTranslationCache() {
  constexpr std::uint32_t kSecondPage = kDataPage + kPageBytes;
  constexpr std::uint32_t kSecondFrame = kFirstFrame + kPageBytes;
  Memory memory;
  NdI860 core{memory};
  StartPaging(memory, core);
  memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
  memory.SetEntry(DataEntry(kSecondPage), kSecondFrame | kEntryOpen);
  memory.SetWord(kFirstFrame, 0x11223344);
  memory.SetWord(kFirstFrame + 8, 0x55667788);
  memory.SetWord(kSecondFrame, 0x99aabbcc);
  PutStep(memory, 0, LoadLong(0, 2, 3));
  PutStep(memory, 1, LoadLong(0, 6, 4));
  PutStep(memory, 2, LoadLong(0, 7, 5));
  PutStep(memory, 3, StoreControl(16, 2));
  PutStep(memory, 4, StoreControl(17, 2));
  core.WriteInteger(2, kDataPage);
  core.WriteInteger(6, kDataPage + 8);
  core.WriteInteger(7, kSecondPage);
  core.WriteInteger(16, kPaging);
  core.WriteInteger(17, kPaging | kDirbaseInvalidate);

  RunStep(core, 0);
  Check(core.ReadInteger(3) == 0x11223344 && Reads(memory, DataEntry(kDataPage)) == 1, kName, "the first load from a page walks the page tables");
  Check((memory.Entry(DirectoryEntry(kDataPage)) & kEntryAccessed) != 0 && (memory.Entry(DataEntry(kDataPage)) & kEntryAccessed) != 0, kName,
        "the walk sets the accessed bit of the directory's and of the table's entry");
  RunStep(core, 1);
  Check(core.ReadInteger(4) == 0x55667788 && Reads(memory, DataEntry(kDataPage)) == 1, kName,
        "a second load from a walked page reads no page table entry");
  RunStep(core, 2);
  Check(core.ReadInteger(5) == 0x99aabbcc && Reads(memory, DataEntry(kSecondPage)) == 1 && Reads(memory, DataEntry(kDataPage)) == 1, kName,
        "another page is walked on its own");
  RunStep(core, 3);
  RunStep(core, 0);
  Check(Reads(memory, DataEntry(kDataPage)) == 2, kName, "a store to dirbase without ITI empties the translation cache");
  core.WriteControl(Control::Dirbase, kPaging);
  RunStep(core, 0);
  Check(Reads(memory, DataEntry(kDataPage)) == 3, kName, "a write to dirbase from outside empties the translation cache");
  RunStep(core, 4);
  RunStep(core, 0);
  Check(Reads(memory, DataEntry(kDataPage)) == 4 && core.ReadControl(Control::Dirbase) == kPaging, kName,
        "a store to dirbase with ITI empties the translation cache and leaves ITI clear");
}

/** @brief Checks that a store to a page that was only read walks, takes the dirty-bit trap, and is answered from the cache once it went through. */
void TestTranslationOfStores() {
  constexpr std::uint32_t kBefore = 0x01020304;
  constexpr std::uint32_t kStored = 0xa1b2c3d4;
  Memory memory;
  NdI860 core{memory};
  StartPaging(memory, core);
  memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryPresent | kEntryWritable | kEntryUser);
  memory.SetWord(kFirstFrame, kBefore);
  PutStep(memory, 0, LoadLong(0, 2, 3));
  PutStep(memory, 1, StoreLong(5, 2));
  core.WriteInteger(2, kDataPage);
  core.WriteInteger(5, kStored);

  RunStep(core, 0);
  RunStep(core, 1);
  Check(core.ReadInteger(3) == kBefore && (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && core.Pc() == kResetPc &&
            core.ReadControl(Control::Fir) == StepAddress(1) && memory.Word(kFirstFrame) == kBefore,
        kName, "the first store to a page that was only read takes the trap for its clear dirty bit");
  memory.SetEntry(DataEntry(kDataPage), memory.Entry(DataEntry(kDataPage)) | kEntryDirty);
  RunStep(core, 1);
  Check((core.ReadControl(Control::Psr) & kPsrDataTrap) == 0 && memory.Word(kFirstFrame) == kStored, kName,
        "the store goes through once the dirty bit is set, without a write to dirbase");
  const std::ptrdiff_t walks = Reads(memory, DataEntry(kDataPage));
  core.WriteInteger(5, kBefore);
  RunStep(core, 1);
  Check(memory.Word(kFirstFrame) == kBefore && Reads(memory, DataEntry(kDataPage)) == walks, kName,
        "a second store to the page reads no page table entry");
}

/** @brief Checks the traps the cache must not hide: another mode, another protection, and a page that came, went or moved. */
void TestTranslationTraps() {
  constexpr std::uint32_t kValue = 0x11223344;
  constexpr std::uint32_t kOther = 0x55667788;
  constexpr std::uint32_t kUntouched = 0x5a5a5a5a;
  {
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryPresent | kEntryWritable | kEntryDirty);
    memory.SetWord(kFirstFrame, kValue);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    core.WriteInteger(2, kDataPage);
    RunStep(core, 0);
    const bool loaded = core.ReadInteger(3) == kValue;
    core.WriteInteger(3, kUntouched);
    core.WriteControl(Control::Psr, kPsrUser);
    RunStep(core, 0);
    Check(loaded && (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && core.ReadInteger(3) == kUntouched, kName,
          "a supervisor page the supervisor has read still traps in user mode");
  }
  {
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryPresent | kEntryUser | kEntryDirty);
    PutStep(memory, 0, StoreLong(5, 2));
    core.WriteInteger(2, kDataPage);
    core.WriteInteger(5, kValue);
    RunStep(core, 0);
    const bool stored = memory.Word(kFirstFrame) == kValue;
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | kEpsrWriteProtect);
    core.WriteInteger(5, kOther);
    RunStep(core, 0);
    Check(stored && (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && memory.Word(kFirstFrame) == kValue, kName,
          "a read-only page the supervisor has written still traps under EPSR.WP");
  }
  {
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | (kEntryOpen & ~kEntryPresent));
    memory.SetWord(kFirstFrame, kValue);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    core.WriteInteger(2, kDataPage);
    core.WriteInteger(3, kUntouched);
    RunStep(core, 0);
    const bool trapped = (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && core.ReadInteger(3) == kUntouched;
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
    RunStep(core, 0);
    Check(trapped && (core.ReadControl(Control::Psr) & kPsrDataTrap) == 0 && core.ReadInteger(3) == kValue, kName,
          "a page that was missing is walked again once it is present, without a write to dirbase");
  }
  {
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
    memory.SetWord(kFirstFrame, kValue);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    PutStep(memory, 1, StoreLong(5, 2));
    core.WriteInteger(2, kDataPage);
    core.WriteInteger(5, kOther);
    RunStep(core, 0);
    memory.SetEntry(DataEntry(kDataPage), 0);
    RunStep(core, 1);
    const bool store_trapped = (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && memory.Word(kFirstFrame) == kValue;
    core.WriteInteger(3, kUntouched);
    RunStep(core, 0);
    Check(store_trapped && (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && core.ReadInteger(3) == kUntouched, kName,
          "a walk that traps ends what the cache held for the page");
  }
  for (const bool plain : {false, true}) {
    constexpr std::uint32_t kSecondFrame = kFirstFrame + kPageBytes;
    Memory memory;
    memory.plain = plain;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
    memory.SetWord(kFirstFrame, kValue);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    PutStep(memory, 1, StoreLong(5, 2));
    core.WriteInteger(2, kDataPage);
    core.WriteInteger(5, kOther);
    RunStep(core, 0);
    memory.SetEntry(DataEntry(kDataPage), kSecondFrame | kEntryOpen);
    RunStep(core, 1);
    RunStep(core, 0);
    Check(memory.Word(kFirstFrame) == kValue && memory.Word(kSecondFrame) == kOther && core.ReadInteger(3) == kOther, kName,
          plain ? "a walk that finds the page elsewhere replaces the plain RAM the cache held for it"
                : "a walk that finds the page elsewhere replaces what the cache held for it");
  }
}

/** @brief A fixed sequence of numbers, for the comparison of two cores. */
class Sequence {
public:
  /** @brief Gives the next number. @return Its 32 bits, never all clear. */
  std::uint32_t Next() {
    m_State ^= m_State << 13;
    m_State ^= m_State >> 17;
    m_State ^= m_State << 5;
    return m_State;
  }

  /** @brief Gives a number below a bound. @param bound The bound, above `0`. @return A number from `0` to the bound less one. */
  std::uint32_t Below(std::uint32_t bound) { return Next() % bound; }

  /** @brief Decides with a chance. @param in One in how many, above `0`. @return `true` once in that many, on average. */
  bool OneIn(std::uint32_t in) { return Below(in) == 0; }

private:
  std::uint32_t m_State = 0x2545f491U;  ///< The xorshift state, never `0`; `0x2545f491` at the start.
};

/** @brief Whether two cores hold the same registers. @param first One core. @param second The other. @return `true` where the PC and every integer, floating-point and control register agree. */
bool SameRegisters(const NdI860 &first, const NdI860 &second) {
  bool same = first.Pc() == second.Pc();
  for (std::size_t index = 0; index < 32; ++index) {
    same = same && first.ReadInteger(index) == second.ReadInteger(index);
  }
  for (std::size_t index = 0; index < 32; index += 2) {
    same = same && first.ReadFloat64Bits(index) == second.ReadFloat64Bits(index);
  }
  for (const Control control : {Control::Fir, Control::Psr, Control::Dirbase, Control::Db, Control::Fsr, Control::Epsr}) {
    same = same && first.ReadControl(control) == second.ReadControl(control);
  }
  return same;
}

/**
 * @brief Runs random loads and stores of every width on two cores that reach their memory in different ways, and
 *        checks that both end every cycle with the same registers and the same memory.
 *
 * Both run one loop of a load and a store of each width through registers the test sets before every cycle: where to
 * load, where to store and what, in user or supervisor mode, with and without EPSR.WP, big-endian and little-endian.
 * The trap vector is the loop's start, so a trap starts the loop over. Every `kTableSteps` cycles the data pages'
 * entries get new physical pages and new bits, and `dirbase` is written, which the translation cache relies on.
 *
 * @param first_plain Whether the first core's memory offers its RAM as plain pages, which the core then reads and
 *        writes in place; the second core's never does.
 * @param second_walks Whether the second core's `dirbase` is written before every cycle, so that its translation
 *        cache is empty and each of its accesses walks the page tables.
 * @param alike What the check that both end every cycle alike expects, in words.
 * @param less What the check that the first core reaches the bus less often expects, in words.
 */
void CompareRandomAccesses(bool first_plain, bool second_walks, const char *alike, const char *less) {
  constexpr std::uint32_t kSteps = 20000;
  constexpr std::uint32_t kTableSteps = 64;
  constexpr std::uint32_t kMappedPages = 6;
  constexpr std::uint32_t kUnmappedOneIn = 16;
  constexpr std::uint32_t kFrames = 8;
  constexpr std::uint32_t kAlignedOffsets = 0xff0;
  constexpr std::uint32_t kPixelSizes = 3;
  constexpr unsigned kPsrPixelSizeShift = 22;
  constexpr std::uint32_t kPsrPixelMask = 0xff000000U;
  constexpr std::array<std::uint32_t, 16> kLoop{
      LoadByte(2, 3),       StoreByte(5, 4),        LoadShort(2, 6),       StoreShort(5, 4),       LoadLong(0, 2, 7),
      StoreLong(5, 4),      LoadSingle(0, 2, 8),    StoreSingle(0, 4, 8),  LoadDouble(0, 2, 10),   StoreDouble(0, 4, 10),
      LoadQuad(0, 2, 12),   StoreQuad(0, 4, 12),    LoadDouble(0, 2, 16),  StorePixels(4, 16),     Branch(-15),
      kNoOperation,
  };
  Sequence random;
  std::array<Memory, 2> memories;
  memories.at(0).plain = first_plain;
  for (std::uint32_t offset = 0; offset < kFrames * kPageBytes; offset += 4) {
    const std::uint32_t word = random.Next();
    for (Memory &memory : memories) {
      memory.SetWord(kFirstFrame + offset, word);
    }
  }
  for (Memory &memory : memories) {
    BuildPageTables(memory);
    for (std::size_t index = 0; index < kLoop.size(); ++index) {
      PutPagedInstruction(memory, kResetPc + static_cast<std::uint32_t>(index * 4), kLoop.at(index));
    }
  }
  NdI860 cached{memories.at(0)};
  NdI860 walked{memories.at(1)};
  const std::uint32_t reset_epsr = cached.ReadControl(Control::Epsr);
  // An address in a mapped data page, or once in `kUnmappedOneIn` in the page after them, which no entry maps.
  const auto address = [&random]() {
    const std::uint32_t page = random.OneIn(kUnmappedOneIn) ? kMappedPages : random.Below(kMappedPages);
    return kDataPage + (page * kPageBytes) + (random.Next() & kAlignedOffsets);
  };

  bool same = true;
  std::uint32_t trapped = 0;
  std::array<std::size_t, 2> calls{};
  for (std::uint32_t step = 0; step < kSteps && same; ++step) {
    if (step % kTableSteps == 0) {
      for (std::uint32_t page = 0; page < kMappedPages; ++page) {
        const std::uint32_t bits = random.OneIn(4) ? random.Next() & (kEntryOpen | kEntryAccessed) : kEntryOpen;
        const std::uint32_t entry = (kFirstFrame + (random.Below(kFrames) * kPageBytes)) | bits;
        for (Memory &memory : memories) {
          memory.SetEntry(DataEntry(kDataPage + (page * kPageBytes)), entry);
        }
      }
      const std::uint32_t table_bits = kEntryPresent | kEntryWritable | kEntryUser;
      const std::uint32_t directory = kLowTable | (random.OneIn(8) ? random.Next() & (table_bits | kEntryAccessed) : table_bits);
      for (Memory &memory : memories) {
        memory.SetEntry(DirectoryEntry(kDataPage), directory);
      }
      cached.WriteControl(Control::Dirbase, kPaging);
      walked.WriteControl(Control::Dirbase, kPaging);
    }
    // User or supervisor mode, with a pixel size of 8, 16 or 32 bits and any pixel mask for the pixel store.
    const std::uint32_t psr = (random.OneIn(4) ? kPsrUser : 0) | (random.Below(kPixelSizes) << kPsrPixelSizeShift) | (random.Next() & kPsrPixelMask);
    const std::uint32_t epsr = reset_epsr | (random.OneIn(2) ? kEpsrBigEndian : 0) | (random.OneIn(4) ? kEpsrWriteProtect : 0);
    const std::uint32_t load = address();
    const std::uint32_t store = address();
    const std::uint32_t value = random.Next();
    for (NdI860 *core : {&cached, &walked}) {
      core->WriteControl(Control::Psr, psr);
      core->WriteControl(Control::Epsr, epsr);
      core->WriteInteger(2, load);
      core->WriteInteger(4, store);
      core->WriteInteger(5, value);
    }
    if (second_walks) {
      walked.WriteControl(Control::Dirbase, kPaging);
    }
    cached.RunCycle();
    walked.RunCycle();
    same = SameRegisters(cached, walked) && memories.at(0).ram == memories.at(1).ram;
    if (!same) {
      std::printf("the cores differ after step %u\n", step);
    }
    trapped += (cached.ReadControl(Control::Psr) & kPsrDataTrap) != 0 ? 1U : 0U;
    for (std::size_t index = 0; index < memories.size(); ++index) {
      calls.at(index) += memories.at(index).calls.size();
      memories.at(index).calls.clear();
    }
  }
  Check(same, kName, alike);
  Check(trapped > kSteps / 10 && trapped < kSteps - (kSteps / 10), kName, "the random accesses both trap and go through, each in a tenth of the cycles or more");
  Check(calls.at(0) < calls.at(1), kName, less);
}

/** @brief Checks the translation cache against a core that walks the page tables for every access. */
void TestTranslationAgainstWalks() {
  CompareRandomAccesses(false, true, "random loads and stores end every cycle alike with the cache and with a walk for every access",
                        "the core with the cache reaches the bus less often than the one that walks");
}

/** @brief Checks loads and stores in place in plain RAM against a core whose every access is a call of the bus. */
void TestPlainPagesAgainstCalls() {
  CompareRandomAccesses(true, false, "random loads and stores end every cycle alike in plain RAM and through the calls of the bus",
                        "the core with plain RAM reaches the bus less often than the one without");
}

/** @brief Checks that loads and stores of a page the bus offers as plain RAM make no call for their data, and that an access across its size still does. */
void TestPlainPages() {
  constexpr std::uint32_t kValue = 0x11223344;
  constexpr std::uint32_t kStored = 0xa1b2c3d4;
  constexpr std::uint32_t kStoreOffset = 8;
  constexpr std::uint32_t kAcrossOffset = 18;
  Memory memory;
  memory.plain = true;
  NdI860 core{memory};
  StartPaging(memory, core);
  memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
  memory.SetWord(kFirstFrame, kValue);
  PutStep(memory, 0, LoadLong(0, 2, 3));
  PutStep(memory, 1, StoreLong(5, 6));
  PutStep(memory, 2, StoreLong(5, 7));
  core.WriteInteger(2, kDataPage);
  core.WriteInteger(5, kStored);
  core.WriteInteger(6, kDataPage + kStoreOffset);
  core.WriteInteger(7, kDataPage + kAcrossOffset);
  RunStep(core, 0);
  Check(core.ReadInteger(3) == kValue && std::ranges::count(memory.calls, "R32:" + std::to_string(kFirstFrame)) == 0, kName,
        "a load from a page of plain RAM reads it without a call");
  RunStep(core, 1);
  Check(memory.Word(kFirstFrame + kStoreOffset) == kStored && std::ranges::count(memory.calls, "W32:" + std::to_string(kFirstFrame + kStoreOffset)) == 0,
        kName, "a store to a page of plain RAM writes it without a call");
  RunStep(core, 2);
  Check(memory.Word(kFirstFrame + kAcrossOffset) == kStored && std::ranges::count(memory.calls, "W32:" + std::to_string(kFirstFrame + kAcrossOffset)) == 1,
        kName, "a store that lies across its size goes through the bus");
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

/** @brief Checks exact 32-, 64- and 128-bit floating-point values through the board's callback order. */
void TestWideFloatingPointLayout() {
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 8> bytes{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    constexpr std::uint32_t kCopy = 8;
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadSingle(0, 2, 6));
    memory.Instruction(kResetPc + 4, StoreSingle(0, 3, 6));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.WriteInteger(3, kCopy);
    core.RunCycle();
    const std::span<const std::uint8_t> ram{memory.ram};
    Check(core.ReadFloat32Bits(6) == 0x89ABCDEFU, kName, "a little-endian 32-bit floating-point load takes the word of its byte lanes, as an integer load does");
    Check(std::ranges::equal(std::span{bytes}.subspan(4, 4), ram.subspan(kCopy + 4, 4)) && memory.Word(kCopy) == 0, kName,
          "a little-endian 32-bit floating-point store preserves physical bytes");
  }
  {
    Memory memory;
    constexpr std::array<std::uint8_t, 8> bytes{0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF};
    constexpr std::uint32_t kCopy = 8;
    std::ranges::copy(bytes, memory.ram.begin());
    memory.Instruction(kResetPc, LoadSingle(0, 2, 6));
    memory.Instruction(kResetPc + 4, StoreSingle(0, 3, 6));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.WriteInteger(3, kCopy);
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | kEpsrBigEndian);
    core.RunCycle();
    const std::span<const std::uint8_t> ram{memory.ram};
    Check(core.ReadFloat32Bits(6) == 0x01234567U, kName, "a big-endian 32-bit floating-point load preserves every bit");
    Check(std::ranges::equal(std::span{bytes}.first(4), ram.subspan(kCopy, 4)) && memory.Word(kCopy + 4) == 0, kName,
          "a big-endian 32-bit floating-point store preserves physical bytes");
  }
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
  TestTranslationCache();
  TestTranslationOfStores();
  TestTranslationTraps();
  TestTranslationAgainstWalks();
  TestPlainPagesAgainstCalls();
  TestPlainPages();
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
