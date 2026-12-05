/**
 * @file i860_test.cpp
 * @brief Executes the standalone i860 core against a synthetic CS8 ROM and memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860.hpp"

#include "core/testing/check.hpp"
#include "emulator/dimension/i860_faults.hpp"
#include "emulator/dimension/i860_runner.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::dimension::Control;
using prvsly::dimension::FaultAt;
using prvsly::dimension::FaultIndex;
using prvsly::dimension::FaultName;
using prvsly::dimension::I860Fault;
using prvsly::dimension::I860Faults;
using prvsly::dimension::I860Fingerprint;
using prvsly::dimension::I860Runner;
using prvsly::dimension::I860Snapshot;
using prvsly::dimension::kI860FaultKinds;
using prvsly::dimension::kI860PairHistory;
using prvsly::dimension::NdI860;
using prvsly::test::Check;

constexpr const char *kName = "dimension i860";
constexpr std::uint32_t kResetPc = 0xffffff00;
constexpr std::uint32_t kRomBase = 0xfffe0000;
constexpr std::size_t kRomBytes = std::size_t{128} * 1024;
/** @brief The physical RAM's size: `65536` bytes from address `0`, sixteen pages for page tables and data. */
constexpr std::size_t kRamBytes = std::size_t{64} * 1024;
/** @brief The size of a page the memory offers in place, as plain RAM or as video memory: `4096` bytes. */
constexpr std::uint32_t kPlainPageBytes = 4096;
/** @brief The physical address of the video memory: `0x00200000`, above the RAM and above the frame no memory answers for in the tests of effects. */
constexpr std::uint32_t kVideoBase = 0x00200000;
/** @brief The video memory's size: `16384` bytes, four pages. */
constexpr std::size_t kVideoBytes = std::size_t{16} * 1024;
/** @brief The bit of an even offset in the video memory that the place of its byte flips: bit 1, so the bytes at a word's offsets 0 and 2 swap, as `ND_VRAM` in Previous's `nd_mem.cpp` keeps them. */
constexpr std::uint32_t kVideoSwappedBit = 1U << 1;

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

/** @brief Splits a 16-bit offset or displacement into the two fields a store and a short branch keep it in. @param offset The offset. @return Its high five bits at bit 16 and its low eleven at bit 0. */
constexpr std::uint32_t SplitOffset(std::int32_t offset) {
  const std::uint32_t bits = static_cast<std::uint32_t>(offset) & 0xffffU;
  return ((bits >> 11) << 16) | (bits & 0x7ffU);
}

/** @brief Encodes `orh #immediate,isrc2,idest`. */
constexpr std::uint32_t OrHigh(std::uint16_t immediate, std::uint32_t source2, std::uint32_t destination) {
  return 0xec000000U | (source2 << 21) | (destination << 16) | immediate;
}

/** @brief Encodes `or #immediate,isrc2,idest`. */
constexpr std::uint32_t OrImmediate(std::uint16_t immediate, std::uint32_t source2, std::uint32_t destination) {
  return 0xe4000000U | (source2 << 21) | (destination << 16) | immediate;
}

/** @brief Encodes `or isrc1,isrc2,idest`. */
constexpr std::uint32_t Or(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0xe0000000U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `andnot #immediate,isrc2,idest`. */
constexpr std::uint32_t AndNotImmediate(std::uint16_t immediate, std::uint32_t source2, std::uint32_t destination) {
  return 0xd4000000U | (source2 << 21) | (destination << 16) | immediate;
}

/** @brief The word of `shl isrc1,isrc2,idest` without its registers: primary opcode `0x28`. */
constexpr std::uint32_t kShiftLeft = 0xa0000000U;
/** @brief The word of `shr isrc1,isrc2,idest` without its registers: primary opcode `0x2a`. */
constexpr std::uint32_t kShiftRight = 0xa8000000U;
/** @brief The word of `shra isrc1,isrc2,idest` without its registers: primary opcode `0x2e`. */
constexpr std::uint32_t kShiftRightArithmetic = 0xb8000000U;
/** @brief The bit that turns a shift's register form into its constant form, `#const,isrc2,idest`: bit 26, the lowest of the primary opcode. */
constexpr std::uint32_t kShiftConstantForm = 1U << 26;

/**
 * @brief Encodes a shift by a register, `isrc1,isrc2,idest`.
 * @param shift The shift: `kShiftLeft`, `kShiftRight` or `kShiftRightArithmetic`.
 * @param source1 The register that holds the count.
 * @param source2 The register that holds the value to shift.
 * @param destination The register that gets the result.
 * @return The instruction word.
 */
constexpr std::uint32_t ShiftByRegister(std::uint32_t shift, std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return shift | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/**
 * @brief Encodes a shift by a constant, `#const,isrc2,idest`.
 * @param shift The shift: `kShiftLeft`, `kShiftRight` or `kShiftRightArithmetic`, whose constant form this encodes.
 * @param count The 16-bit constant, which the decoder sign-extends.
 * @param source2 The register that holds the value to shift.
 * @param destination The register that gets the result.
 * @return The instruction word.
 */
constexpr std::uint32_t ShiftByConstant(std::uint32_t shift, std::uint16_t count, std::uint32_t source2, std::uint32_t destination) {
  return shift | kShiftConstantForm | (source2 << 21) | (destination << 16) | count;
}

/** @brief Encodes `adds isrc1,isrc2,idest`, a signed add. */
constexpr std::uint32_t AddSigned(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x90000000U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `bla isrc1ni,isrc2,sbroff`, the offset in instructions from the one after the branch. */
constexpr std::uint32_t BranchOnLoopAdd(std::uint32_t source1, std::uint32_t source2, std::int32_t offset) {
  return 0xb4000000U | (source2 << 21) | (source1 << 11) | SplitOffset(offset);
}

/** @brief Encodes `fmlow.dd fsrc1,fsrc2,fdest`, extended opcode `0x21` with both precision bits set. */
constexpr std::uint32_t MultiplyLow(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x480001a1U | (source1 << 11) | (source2 << 21) | (destination << 16);
}

/** @brief Encodes `ftrunc fsrc1,fdest`, extended opcode `0x3a`, with a double-precision result: `.dd` for a double source, `.sd` for a single one, and `pftrunc` where `pipelined` is set. */
constexpr std::uint32_t Truncate(std::uint32_t source1, std::uint32_t destination, bool source_double, bool pipelined) {
  return 0x480000baU | (source1 << 11) | (destination << 16) | (source_double ? 0x100U : 0U) | (pipelined ? 0x400U : 0U);
}

/** @brief Encodes `ld.l #displacement(isrc2),idest`, the displacement a multiple of four. */
constexpr std::uint32_t LoadLongAt(std::uint16_t displacement, std::uint32_t source2, std::uint32_t destination) {
  return 0x14000001U | (source2 << 21) | (destination << 16) | displacement;
}

/** @brief Encodes `st.l isrc1,#displacement(isrc2)`, the displacement a multiple of four. */
constexpr std::uint32_t StoreLongAt(std::uint32_t source1, std::int32_t displacement, std::uint32_t source2) {
  return 0x1c000001U | (source2 << 21) | (source1 << 11) | SplitOffset(displacement);
}

/** @brief Encodes `bte isrc1,isrc2,sbroff`, the offset in instructions from the one after the branch. */
constexpr std::uint32_t BranchIfEqual(std::uint32_t source1, std::uint32_t source2, std::int32_t offset) {
  return 0x58000000U | (source2 << 21) | (source1 << 11) | SplitOffset(offset);
}

/** @brief Encodes `btne isrc1,isrc2,sbroff`, the offset in instructions from the one after the branch. */
constexpr std::uint32_t BranchIfNotEqual(std::uint32_t source1, std::uint32_t source2, std::int32_t offset) {
  return 0x50000000U | (source2 << 21) | (source1 << 11) | SplitOffset(offset);
}

/** @brief Encodes `ld.c csrc2,idest`. */
constexpr std::uint32_t LoadControl(Control control, std::uint32_t destination) {
  return 0x30000000U | (static_cast<std::uint32_t>(control) << 21) | (destination << 16);
}

/** @brief Encodes `ixfr isrc1,fdest`. */
constexpr std::uint32_t IntegerToFloat(std::uint32_t source1, std::uint32_t destination) { return 0x08000000U | (destination << 16) | (source1 << 11); }

/** @brief Encodes `pfld.d isrc1(isrc2),fdest`, the load through the load pipeline. */
constexpr std::uint32_t PipedLoadDouble(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x60000000U | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/** @brief Encodes `faddp fsrc1,fsrc2,fdest`, a graphics instruction that adds pixels and shifts MERGE. */
constexpr std::uint32_t AddPixels(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x480001d0U | (source1 << 11) | (source2 << 21) | (destination << 16);
}

/** @brief Encodes `fadd.sd fsrc1,fsrc2,fdest`, which adds two singles and writes the sum as a double. */
constexpr std::uint32_t AddToDouble(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x480000b0U | (source1 << 11) | (source2 << 21) | (destination << 16);
}

/** @brief An FP add without the D bit: `fadd.ss f0,f0,f0`, which `DualFloatingAdd()` is with it. */
constexpr std::uint32_t kFloatingAdd = 0x48000030U;

/** @brief Encodes `fadd.ss fsrc1,fsrc2,fdest`, `kFloatingAdd` with its registers. */
constexpr std::uint32_t FloatingAdd(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return kFloatingAdd | (source1 << 11) | (source2 << 21) | (destination << 16);
}

/** @brief The D bit of a floating-point instruction, which asks for the dual-instruction mode: bit 9, `0x200`. */
constexpr std::uint32_t kDualBit = 1U << 9;

/** @brief Sets the D bit (`kDualBit`) of a floating-point instruction, so `fadd` becomes `d.fadd`. @param insn The instruction. @return The instruction with its D bit set. */
constexpr std::uint32_t Dual(std::uint32_t insn) { return insn | kDualBit; }

/** @brief `d.fnop`, the dual-instruction mode's no-op: `0xb0000200`, which keeps the mode on where it is on. */
constexpr std::uint32_t kDualFloatingNop = 0xb0000200U;

/** @brief `trap r0,r0,r0`, which always takes the instruction trap. */
constexpr std::uint32_t kTrap = 0x44000000U;
/** @brief `lock`, which this decoder does not know, so it takes the instruction trap. */
constexpr std::uint32_t kLock = 0x4c000001U;
/** @brief `unlock`, which this decoder does not know either. */
constexpr std::uint32_t kUnlock = 0x4c000007U;

// The words of the loop the NeXTdimension's kernel waits in, as its profile on the Pi logged them (issue #207).
static_assert(OrHigh(0xf80c, 0, 31) == 0xec1ff80cU, "orh 0xF80C,r0,r31");
static_assert(LoadLongAt(0x3ef0, 31, 16) == 0x17f03ef1U, "ld.l 0x3EF0(r31),r16");
static_assert(BranchIfEqual(16, 0, -3) == 0x581f87fdU, "bte r16,r0,-3");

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

/** @brief Physical ROM, RAM and video memory, including the board's callback word order and the video memory's byte order. */
class Memory final : public NdI860::Bus {
public:
  std::vector<std::uint8_t> rom = std::vector<std::uint8_t>(kRomBytes);  ///< CS8 bytes, `kRomBytes` of them, all `0` at the start. On the heap, as is the RAM, so that the many memories of the tests do not fill the stack.
  std::vector<std::uint8_t> ram = std::vector<std::uint8_t>(kRamBytes);  ///< Physical data bytes, `kRamBytes` of them, all `0` at the start.
  std::vector<std::uint8_t> video = std::vector<std::uint8_t>(kVideoBytes);  ///< The video memory's bytes from `kVideoBase` on, `kVideoBytes` of them, each where `VideoIndex()` keeps it; all `0` at the start.
  std::vector<std::string> calls;                  ///< The core's accesses, in callback order: `R32`, `W32`, `R64`, `W64`, `R128`, `W128` or `CS8`, a colon and the address in decimal.
  bool plain = false;                              ///< Whether the RAM's pages are offered as plain RAM (`PlainPage()`): `false` at the start, so every access is a call.
  bool video_in_place = false;                     ///< Whether the video memory's pages are offered in place (`VideoPage()`): `false` at the start, so every access is a call.
  /// The physical addresses of the bytes of video memory marked as stored into since a test last cleared it, as a big-endian access of one byte reaches each: every byte a call stored there, as the board's video bank marks what its put functions store, and every byte of a store the core made in place and named (`VideoStored()`). Empty at the start; an address may be in it more than once.
  std::vector<std::uint32_t> video_marks;

  /** @brief Whether a physical address is in the video memory. @param physical The address. @return `true` from `kVideoBase` for `kVideoBytes`. */
  static bool InVideo(std::uint32_t physical) { return physical >= kVideoBase && physical - kVideoBase < kVideoBytes; }

  /**
   * @brief Where the video memory keeps the byte a big-endian access of one byte reaches: at the byte's own offset
   *        where that is odd, and at the offset with `kVideoSwappedBit` flipped where it is even.
   * @param physical The byte's physical address, in the video memory.
   * @return Its index in `video`.
   */
  static std::size_t VideoIndex(std::uint32_t physical) {
    const std::uint32_t offset = physical - kVideoBase;
    return (offset & 1U) != 0 ? offset : offset ^ kVideoSwappedBit;
  }

  /** @brief Reads the byte a big-endian access of one byte reaches. @param physical Its physical address. @return The byte of the RAM or of the video memory, or `0` where neither is. */
  std::uint8_t Byte(std::uint32_t physical) const {
    if (physical < ram.size()) {
      return ram.at(physical);
    }
    return InVideo(physical) ? video.at(VideoIndex(physical)) : 0;
  }

  /** @brief Writes the byte a big-endian access of one byte reaches, and notes a byte of video memory in `video_marks`. @param physical Its physical address; a byte in neither the RAM nor the video memory is dropped. @param value The byte. */
  void SetByte(std::uint32_t physical, std::uint8_t value) {
    if (physical < ram.size()) {
      ram.at(physical) = value;
    } else if (InVideo(physical)) {
      video.at(VideoIndex(physical)) = value;
      video_marks.push_back(physical);
    }
  }

  /** @brief Reads a big-endian word. @param physical Its first byte's physical address. @return The word, with `0` for every byte in neither the RAM nor the video memory. */
  std::uint32_t Word(std::uint32_t physical) const {
    std::uint32_t value = 0;
    for (std::uint32_t index = 0; index < 4; ++index) {
      value |= static_cast<std::uint32_t>(Byte(physical + index)) << (24 - index * 8);
    }
    return value;
  }

  /** @brief Writes a big-endian word. @param physical Its first byte's physical address; bytes in neither the RAM nor the video memory are dropped. @param value The word. */
  void SetWord(std::uint32_t physical, std::uint32_t value) {
    for (std::uint32_t index = 0; index < 4; ++index) {
      SetByte(physical + index, static_cast<std::uint8_t>(value >> (24 - index * 8)));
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

  std::uint8_t Read8(std::uint32_t address, bool big_endian) override { return Byte(big_endian ? address : address ^ 7); }

  std::uint16_t Read16(std::uint32_t address, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 6;
    return static_cast<std::uint16_t>((Byte(physical) << 8) | Byte(physical + 1));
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

  void Write8(std::uint32_t address, std::uint8_t value, bool big_endian) override { SetByte(big_endian ? address : address ^ 7, value); }

  void Write16(std::uint32_t address, std::uint16_t value, bool big_endian) override {
    const std::uint32_t physical = big_endian ? address : address ^ 6;
    SetByte(physical, static_cast<std::uint8_t>(value >> 8));
    SetByte(physical + 1, static_cast<std::uint8_t>(value));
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

  std::uint8_t *VideoPage(std::uint32_t address) override {
    const std::uint32_t page = address & ~(kPlainPageBytes - 1);
    if (!video_in_place || !InVideo(page)) {
      // What a bus without video memory in place answers, which is the bus's own default.
      return NdI860::Bus::VideoPage(address);
    }
    return std::span{video}.subspan(page - kVideoBase, kPlainPageBytes).data();
  }

  void VideoStored(std::uint32_t address, std::uint32_t bytes) override {
    for (std::uint32_t index = 0; index < bytes; ++index) {
      video_marks.push_back(address + index);
    }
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

/** @brief How `CompareRandomAccesses()` runs its two cores, and what its checks expect, in words. */
struct Comparison {
  bool first_plain = false;   ///< Whether the first core's memory offers its RAM as plain pages, which the core then reads and writes in place; `false` by default. The second core's never does.
  bool first_video = false;   ///< Whether the first core's memory offers its video memory in place; `false` by default. The second core's never does.
  bool second_walks = false;  ///< Whether the second core's `dirbase` is written before every cycle, so that its translation cache is empty and each of its accesses walks the page tables; `false` by default.
  const char *alike = "";     ///< What the check that both end every cycle with the same registers and the same memory expects.
  const char *marked = "";    ///< What the check that the first core's memory has marked every byte of video memory the second core stored expects.
  const char *less = "";      ///< What the check that the first core reaches the bus less often expects.
};

/**
 * @brief Runs random loads and stores of every width on two cores that reach their memory in different ways, and
 *        checks that both end every cycle with the same registers and the same memory, and that every byte of video
 *        memory the second core stored is marked in the first core's memory too.
 *
 * Both run one loop of a load and a store of each width through registers the test sets before every cycle: where to
 * load, where to store and what, in user or supervisor mode, with and without EPSR.WP, big-endian and little-endian.
 * Each address is aligned to the size of the pair that runs next, at any offset that size allows. The trap vector is
 * the loop's start, so a trap starts the loop over. Every `kTableSteps` cycles the data pages' entries get new
 * physical pages of the RAM or the video memory and new bits, and `dirbase` is written, which the translation cache
 * relies on.
 *
 * @param comparison How the cores run, and what the checks expect.
 */
void CompareRandomAccesses(const Comparison &comparison) {
  constexpr std::uint32_t kSteps = 20000;
  constexpr std::uint32_t kTableSteps = 64;
  constexpr std::uint32_t kMappedPages = 6;
  constexpr std::uint32_t kUnmappedOneIn = 16;
  constexpr std::uint32_t kFrames = 8;
  constexpr auto kVideoFrames = static_cast<std::uint32_t>(kVideoBytes / kPageBytes);
  constexpr std::uint32_t kPageOffsets = kPageBytes - 1;
  constexpr std::uint32_t kPairBytes = 8;
  constexpr std::uint32_t kPixelSizes = 3;
  constexpr unsigned kPsrPixelSizeShift = 22;
  constexpr std::uint32_t kPsrPixelMask = 0xff000000U;
  constexpr std::array<std::uint32_t, 16> kLoop{
      LoadByte(2, 3),       StoreByte(5, 4),        LoadShort(2, 6),       StoreShort(5, 4),       LoadLong(0, 2, 7),
      StoreLong(5, 4),      LoadSingle(0, 2, 8),    StoreSingle(0, 4, 8),  LoadDouble(0, 2, 10),   StoreDouble(0, 4, 10),
      LoadQuad(0, 2, 12),   StoreQuad(0, 4, 12),    LoadDouble(0, 2, 16),  StorePixels(4, 16),     Branch(-15),
      kNoOperation,
  };
  // The bytes each pair of the loop loads and stores, by its place: `1` for the branch, which reaches no memory.
  constexpr std::array<std::uint32_t, kLoop.size() / 2> kAccessBytes{1, 2, 4, 4, 8, 16, 8, 1};
  Sequence random;
  std::array<Memory, 2> memories;
  memories.at(0).plain = comparison.first_plain;
  memories.at(0).video_in_place = comparison.first_video;
  for (std::uint32_t offset = 0; offset < kFrames * kPageBytes; offset += 4) {
    const std::uint32_t word = random.Next();
    for (Memory &memory : memories) {
      memory.SetWord(kFirstFrame + offset, word);
    }
  }
  for (std::uint32_t offset = 0; offset < kVideoBytes; offset += 4) {
    const std::uint32_t word = random.Next();
    for (Memory &memory : memories) {
      memory.SetWord(kVideoBase + offset, word);
    }
  }
  for (Memory &memory : memories) {
    // The test's own words are no store of a core.
    memory.video_marks.clear();
    BuildPageTables(memory);
    for (std::size_t index = 0; index < kLoop.size(); ++index) {
      PutPagedInstruction(memory, kResetPc + static_cast<std::uint32_t>(index * 4), kLoop.at(index));
    }
  }
  NdI860 cached{memories.at(0)};
  NdI860 walked{memories.at(1)};
  const std::uint32_t reset_epsr = cached.ReadControl(Control::Epsr);
  // An address in a mapped data page, or once in `kUnmappedOneIn` in the page after them, which no entry maps, at any offset aligned to `alignment` bytes.
  const auto address = [&random](std::uint32_t alignment) {
    const std::uint32_t page = random.OneIn(kUnmappedOneIn) ? kMappedPages : random.Below(kMappedPages);
    return kDataPage + (page * kPageBytes) + (random.Next() & kPageOffsets & ~(alignment - 1));
  };
  // One of the `kFrames` pages of the RAM from `kFirstFrame`, or one of the video memory's.
  const auto frame = [&random]() {
    const std::uint32_t index = random.Below(kFrames + kVideoFrames);
    return index < kFrames ? kFirstFrame + (index * kPageBytes) : kVideoBase + ((index - kFrames) * kPageBytes);
  };
  // Every byte in `stored` is in `marks` too. Both are sorted on the way.
  const auto covers = [](std::vector<std::uint32_t> &marks, std::vector<std::uint32_t> &stored) {
    std::ranges::sort(marks);
    std::ranges::sort(stored);
    return std::ranges::includes(marks, stored);
  };

  bool same = true;
  bool marked = true;
  std::uint32_t trapped = 0;
  std::array<std::size_t, 2> calls{};
  for (std::uint32_t step = 0; step < kSteps && same && marked; ++step) {
    if (step % kTableSteps == 0) {
      for (std::uint32_t page = 0; page < kMappedPages; ++page) {
        const std::uint32_t bits = random.OneIn(4) ? random.Next() & (kEntryOpen | kEntryAccessed) : kEntryOpen;
        const std::uint32_t entry = frame() | bits;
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
    // Both cores are at the same pair, as the last step ended with the same program counter.
    const std::uint32_t access_bytes = kAccessBytes.at(((cached.Pc() - kResetPc) / kPairBytes) % kAccessBytes.size());
    const std::uint32_t load = address(access_bytes);
    const std::uint32_t store = address(access_bytes);
    const std::uint32_t value = random.Next();
    for (NdI860 *core : {&cached, &walked}) {
      core->WriteControl(Control::Psr, psr);
      core->WriteControl(Control::Epsr, epsr);
      core->WriteInteger(2, load);
      core->WriteInteger(4, store);
      core->WriteInteger(5, value);
    }
    if (comparison.second_walks) {
      walked.WriteControl(Control::Dirbase, kPaging);
    }
    cached.RunCycle();
    walked.RunCycle();
    same = SameRegisters(cached, walked) && memories.at(0).ram == memories.at(1).ram && memories.at(0).video == memories.at(1).video;
    marked = covers(memories.at(0).video_marks, memories.at(1).video_marks);
    if (!same || !marked) {
      std::printf("the cores differ after step %u\n", step);
    }
    trapped += (cached.ReadControl(Control::Psr) & kPsrDataTrap) != 0 ? 1U : 0U;
    for (std::size_t index = 0; index < memories.size(); ++index) {
      calls.at(index) += memories.at(index).calls.size();
      memories.at(index).calls.clear();
      memories.at(index).video_marks.clear();
    }
  }
  Check(same, kName, comparison.alike);
  Check(marked, kName, comparison.marked);
  Check(trapped > kSteps / 10 && trapped < kSteps - (kSteps / 10), kName, "the random accesses both trap and go through, each in a tenth of the cycles or more");
  Check(calls.at(0) < calls.at(1), kName, comparison.less);
}

/** @brief Checks the translation cache against a core that walks the page tables for every access. */
void TestTranslationAgainstWalks() {
  CompareRandomAccesses({.second_walks = true,
                         .alike = "random loads and stores end every cycle alike with the cache and with a walk for every access",
                         .marked = "with the cache, every byte of video memory is marked that a walk for every access stores",
                         .less = "the core with the cache reaches the bus less often than the one that walks"});
}

/** @brief Checks loads and stores in place in plain RAM against a core whose every access is a call of the bus. */
void TestPlainPagesAgainstCalls() {
  CompareRandomAccesses({.first_plain = true,
                         .alike = "random loads and stores end every cycle alike in plain RAM and through the calls of the bus",
                         .marked = "with plain RAM, every byte of video memory is marked that the calls of the bus store",
                         .less = "the core with plain RAM reaches the bus less often than the one without"});
}

/** @brief Checks loads and stores in place in video memory against a core whose every access is a call of the bus. */
void TestVideoPagesAgainstCalls() {
  CompareRandomAccesses({.first_video = true,
                         .alike = "random loads and stores end every cycle alike in video memory in place and through the calls of the bus",
                         .marked = "every byte of video memory the calls of the bus store is marked by a store in place",
                         .less = "the core with video memory in place reaches the bus less often than the one without"});
}

/** @brief Checks loads and stores in place in plain RAM and video memory at once, whose pages trade places, against a core whose every access is a call of the bus. */
void TestInPlaceAgainstCalls() {
  CompareRandomAccesses({.first_plain = true,
                         .first_video = true,
                         .alike = "random loads and stores end every cycle alike in plain RAM and video memory in place and through the calls of the bus",
                         .marked = "with plain RAM and video memory in place, every byte of video memory the calls store is marked",
                         .less = "the core with both in place reaches the bus less often than the one without"});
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

/**
 * @brief The physical addresses of a run of bytes.
 * @param first The first byte's address.
 * @param bytes How many there are.
 * @return The addresses from `first` on, in order.
 */
std::vector<std::uint32_t> Bytes(std::uint32_t first, std::uint32_t bytes) {
  std::vector<std::uint32_t> addresses(bytes);
  std::iota(addresses.begin(), addresses.end(), first);
  return addresses;
}

/**
 * @brief Checks that, with translation off, loads and stores of plain RAM and video memory the bus offers in place make
 *        no call for their data, and end alike with a core whose every access is a call of the bus.
 */
void TestPhysicalPagesWithoutTranslation() {
  constexpr std::uint32_t kValue = 0x11223344;
  constexpr std::uint32_t kStored = 0xa1b2c3d4;
  constexpr std::uint64_t kDouble = 0x0102030405060708ULL;
  constexpr std::uint32_t kStoreOffset = 8;
  constexpr std::uint32_t kDoubleOffset = 16;
  constexpr std::uint32_t kVideoOffset = 8;
  constexpr std::uint32_t kWordBytes = 4;
  constexpr std::uint32_t kLoaded = 3;
  struct Outcome {
    std::uint32_t loaded = 0;                ///< What the load put into `r3`.
    std::array<std::uint32_t, 3> words{};    ///< The stored word and the two words of the stored double.
    std::vector<std::string> calls;          ///< Every call the core made of the bus.
    std::vector<std::uint32_t> video_marks;  ///< The bytes of video memory the bus was told of.
  };
  const auto run = [&](bool in_place) {
    Memory memory;
    memory.plain = in_place;
    memory.video_in_place = in_place;
    memory.SetEntry(kFirstFrame, kValue);
    memory.Instruction(kResetPc, LoadLong(0, 2, kLoaded));
    memory.Instruction(kResetPc + kWordBytes, StoreLong(5, 6));
    memory.Instruction(kResetPc + (2 * kWordBytes), StoreDouble(0, 7, 8));
    memory.Instruction(kResetPc + (3 * kWordBytes), StoreLong(5, 10));
    NdI860 core{memory};
    // Clears CS8 as well, so that each cycle runs a pair of instructions fetched in one 64-bit read.
    core.WriteControl(Control::Dirbase, 0);
    core.WriteInteger(2, kFirstFrame);
    core.WriteInteger(5, kStored);
    core.WriteInteger(6, kFirstFrame + kStoreOffset);
    core.WriteInteger(7, kFirstFrame + kDoubleOffset);
    core.WriteInteger(10, kVideoBase + kVideoOffset);
    core.WriteFloat64Bits(8, kDouble);
    memory.calls.clear();
    core.RunCycle();
    core.RunCycle();
    return Outcome{.loaded = core.ReadInteger(kLoaded),
                   .words = {memory.Entry(kFirstFrame + kStoreOffset), memory.Entry(kFirstFrame + kDoubleOffset),
                             memory.Entry(kFirstFrame + kDoubleOffset + kWordBytes)},
                   .calls = memory.calls,
                   .video_marks = memory.video_marks};
  };
  const Outcome in_place = run(true);
  const Outcome calls = run(false);
  Check(in_place.loaded == kValue && calls.loaded == kValue, kName, "without translation, a load from RAM reads the same in place and through the calls");
  Check(in_place.words == calls.words && in_place.words.at(0) == kStored, kName,
        "without translation, stores to RAM write the same in place and through the calls");
  const auto made = [](const Outcome &outcome, const std::string &call) { return std::ranges::count(outcome.calls, call) != 0; };
  Check(!made(in_place, "R32:" + std::to_string(kFirstFrame)) && made(calls, "R32:" + std::to_string(kFirstFrame)), kName,
        "without translation, a load from plain RAM makes no call");
  Check(!made(in_place, "W32:" + std::to_string(kFirstFrame + kStoreOffset)) && !made(in_place, "W64:" + std::to_string(kFirstFrame + kDoubleOffset)),
        kName, "without translation, stores to plain RAM make no call");
  Check(!made(in_place, "W32:" + std::to_string(kVideoBase + kVideoOffset)) && !in_place.video_marks.empty() &&
            in_place.video_marks == calls.video_marks,
        kName, "without translation, a store to video memory in place makes no call and names the bytes the calls name");
}

/**
 * @brief Checks that loads and stores of a page the bus offers as video memory make no call for their data, find and
 *        put each byte where video memory keeps it, and name exactly the bytes a store wrote, and that a store across its
 *        size still goes through the bus.
 */
void TestVideoPages() {
  constexpr std::uint32_t kValue = 0x11223344;
  constexpr std::uint32_t kStored = 0xa1b2c3d4;
  constexpr std::uint32_t kStoreOffset = 8;
  constexpr std::uint32_t kAcrossOffset = 26;
  constexpr std::uint32_t kLittleOffset = 16;
  constexpr std::uint32_t kWordBytes = 4;
  // The bit a little-endian 32-bit access flips in its address: bit 2.
  constexpr std::uint32_t kLittleEndianWordFlip = 1U << 2;
  // `kValue` and `kStored` as video memory keeps them: the bytes at a word's offsets 0 and 2 swapped.
  constexpr std::array<std::uint8_t, kWordBytes> kValueKept{0x33, 0x22, 0x11, 0x44};
  constexpr std::array<std::uint8_t, kWordBytes> kStoredKept{0xc3, 0xb2, 0xa1, 0xd4};
  Memory memory;
  memory.video_in_place = true;
  NdI860 core{memory};
  StartPaging(memory, core);
  memory.SetEntry(DataEntry(kDataPage), kVideoBase | kEntryOpen);
  std::ranges::copy(kValueKept, memory.video.begin());
  PutStep(memory, 0, LoadLong(0, 2, 3));
  PutStep(memory, 1, StoreLong(5, 6));
  PutStep(memory, 2, StoreLong(5, 7));
  PutStep(memory, 3, StoreLong(5, 8));
  core.WriteInteger(2, kDataPage);
  core.WriteInteger(5, kStored);
  core.WriteInteger(6, kDataPage + kStoreOffset);
  core.WriteInteger(7, kDataPage + kAcrossOffset);
  core.WriteInteger(8, kDataPage + kLittleOffset);
  const std::span<const std::uint8_t> video{memory.video};

  RunStep(core, 0);
  Check(core.ReadInteger(3) == kValue && std::ranges::count(memory.calls, "R32:" + std::to_string(kVideoBase)) == 0, kName,
        "a load from a page of video memory reads its bytes where video memory keeps them, without a call");
  memory.video_marks.clear();
  RunStep(core, 1);
  Check(std::ranges::equal(kStoredKept, video.subspan(kStoreOffset, kWordBytes)) &&
            std::ranges::count(memory.calls, "W32:" + std::to_string(kVideoBase + kStoreOffset)) == 0,
        kName, "a store to a page of video memory puts its bytes where video memory keeps them, without a call");
  Check(memory.video_marks == Bytes(kVideoBase + kStoreOffset, kWordBytes), kName, "a big-endian store to video memory names the four bytes at its address");
  RunStep(core, 2);
  Check(memory.Word(kVideoBase + kAcrossOffset) == kStored && std::ranges::count(memory.calls, "W32:" + std::to_string(kVideoBase + kAcrossOffset)) == 1, kName,
        "a store to video memory that lies across its size goes through the bus");
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) & ~kEpsrBigEndian);
  memory.video_marks.clear();
  RunStep(core, 3);
  Check(memory.Word(kVideoBase + (kLittleOffset ^ kLittleEndianWordFlip)) == kStored &&
            memory.video_marks == Bytes(kVideoBase + (kLittleOffset ^ kLittleEndianWordFlip), kWordBytes) &&
            std::ranges::count(memory.calls, "W32:" + std::to_string(kVideoBase + kLittleOffset)) == 0,
        kName, "a little-endian store to video memory writes and names the four bytes the bus's call would, at its address with bit 2 flipped");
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

/** @brief Checks that a batch of cycles executes and counts as many single cycles would, and nothing on a paused core. */
void TestBatchedCycles() {
  /// How many pairs the program holds before the illegal instruction that ends it: `3`.
  constexpr int kPairs = 3;
  /// The bytes of one pair: `8`.
  constexpr std::uint32_t kPairBytes = 8;
  Memory memory;
  for (std::uint32_t slot = 0; slot < 2 * kPairs; ++slot) {
    memory.Instruction(kResetPc + (slot * 4), AddImmediate(1, 1, 1));
  }
  memory.Instruction(kResetPc + (kPairs * kPairBytes), kIllegalInstruction);
  NdI860 single{memory};
  NdI860 batched{memory};
  single.WriteInteger(1, 0);
  batched.WriteInteger(1, 0);
  for (int cycle = 0; cycle < kPairs; ++cycle) {
    single.RunCycle();
  }
  batched.RunCycles(kPairs);
  Check(batched.CyclesRun() == kPairs && batched.Pc() == single.Pc() && batched.Pc() == kResetPc + (kPairs * kPairBytes) &&
            batched.ReadInteger(1) == single.ReadInteger(1) && batched.ReadInteger(1) == 2 * kPairs,
        kName, "a batch executes and counts each pair as single cycles do");
  batched.RunCycles(0);
  Check(batched.CyclesRun() == kPairs, kName, "an empty batch executes nothing");
  batched.Pause(true);
  batched.RunCycles(kPairs);
  Check(batched.CyclesRun() == kPairs && batched.Pc() == kResetPc + (kPairs * kPairBytes), kName, "a paused core executes no pair of a batch");
  batched.Pause(false);
  single.RunCycle();
  batched.RunCycles(1);
  Check(batched.CyclesRun() == kPairs + 1 && batched.Pc() == single.Pc() && batched.Pc() == kResetPc, kName,
        "a batch takes a trap where a single cycle does");
}

/** @brief The physical address of the program `TestDecodedPairs()` runs from RAM: `0x8000`. */
constexpr std::uint32_t kRamCode = 0x8000;
/** @brief The physical address of the words that program stores and loads: `0x9000`. */
constexpr std::uint32_t kRamData = 0x9000;
/** @brief The offset in that program of the instruction it overwrites: `0x20`. */
constexpr std::uint32_t kPatchedOffset = 0x20;

/**
 * @brief Writes an instruction into RAM where a fetch with CS8 off finds it, which is where a little-endian `st.l` to
 *        its address puts it: the word at the address with bit 2 flipped.
 * @param memory The memory.
 * @param address The instruction's address.
 * @param instruction The instruction word.
 */
void PutRamInstruction(Memory &memory, std::uint32_t address, std::uint32_t instruction) { memory.SetWord(address ^ 4U, instruction); }

/**
 * @brief Builds the program `TestDecodedPairs()` runs and a core to run it, with plain pairs from their decoded form or
 *        without.
 *
 * The reset vector branches to `kRamCode`, and so does every trap. Each round counts in `r5`, stores and loads the
 * count, passes a pair with a floating-point add, and overwrites the instruction at
 * `kPatchedOffset`, which adds to `r11`, with a load of the count into `r12`. The two have different primary opcodes, so
 * a decoded pair that outlives its refetch runs the wrong handler. Once `r5` reaches the limit in `r6` it empties the instruction
 * cache with ITI, raises the limit by three and starts again; at `r5` equal to `r13` it takes the instruction trap.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param decoded Whether plain pairs take their decoded form (`NdI860::UseDecodedPairs()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> DecodedPairsProgram(Memory &memory, bool decoded) {
  /// `dirbase` with ITI set and translation and CS8 off: `0x20`.
  constexpr std::uint32_t kInvalidate = kDirbaseInvalidate;
  /// The `r5` at which the program takes the instruction trap: `9`.
  constexpr std::uint32_t kTrapCount = 9;
  /// The displacement `-4` as `ld.l` encodes it, which reaches the count the round stored before advancing `r4`.
  constexpr std::uint16_t kPreviousWord = 0xfffc;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 19> program{
      AddImmediate(1, 5, 5),                                   // 0x00
      StoreLong(5, 4),                                         // 0x04
      LoadLong(0, 4, 10),                                      // 0x08
      AddImmediate(4, 4, 4),                                   // 0x0c
      kFloatingAdd,                                            // 0x10
      kNoOperation,                                            // 0x14
      kNoOperation,                                            // 0x18
      kNoOperation,                                            // 0x1c
      AddImmediate(1, 11, 11),                                 // 0x20, kPatchedOffset
      StoreLong(7, 8),                                         // 0x24, overwrites the instruction at 0x20 after its fetch
      BranchIfNotEqual(5, 6, -11),                             // 0x28, to 0x00
      kNoOperation,                                            // 0x2c
      StoreControl(9, static_cast<std::uint32_t>(Control::Dirbase)),  // 0x30
      BranchIfEqual(5, 13, 4),                                 // 0x34, to 0x48
      AddImmediate(3, 6, 6),                                   // 0x38
      Branch(-16),                                             // 0x3c, to 0x00
      kNoOperation,                                            // 0x40, the delay slot
      kNoOperation,                                            // 0x44
      kIllegalInstruction,                                     // 0x48
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseDecodedPairs(decoded);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(4, kRamData);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, 3);
  core->WriteInteger(7, LoadLongAt(kPreviousWord, 4, 12));
  core->WriteInteger(8, kRamCode + kPatchedOffset);
  core->WriteInteger(9, kInvalidate);
  core->WriteInteger(11, 0);
  core->WriteInteger(12, 0);
  core->WriteInteger(13, kTrapCount);
  return core;
}

/**
 * @brief Whether two cores and their memories are where each other is: the program counter, every integer register,
 *        the control registers, the counts of cycles, effects and faults, the memory and every call on it.
 */
bool SameRun(const NdI860 &reference, const Memory &reference_memory, const NdI860 &decoded, const Memory &decoded_memory) {
  bool same = reference.Pc() == decoded.Pc() && reference.CyclesRun() == decoded.CyclesRun() && reference.Effects() == decoded.Effects() &&
              reference.Faults().counts == decoded.Faults().counts && reference_memory.ram == decoded_memory.ram &&
              reference_memory.calls == decoded_memory.calls;
  for (std::size_t index = 0; index < 32; ++index) {
    same = same && reference.ReadInteger(index) == decoded.ReadInteger(index);
  }
  for (const Control control : {Control::Psr, Control::Epsr, Control::Fir, Control::Dirbase, Control::Fsr}) {
    same = same && reference.ReadControl(control) == decoded.ReadControl(control);
  }
  return same;
}

/** @brief Checks that pairs from their decoded form execute as the general way does, pair by pair and in batches, with self-modifying code and traps. */
void TestDecodedPairs() {
  /// How many pairs each run executes: `600`, enough for several rounds of ITI and traps.
  constexpr int kPairs = 600;
  /// The size of each batch in the batched run: `7`, which no round of the program divides.
  constexpr int kBatch = 7;
  {
    Memory reference_memory;
    Memory decoded_memory;
    const auto reference = DecodedPairsProgram(reference_memory, false);
    const auto decoded = DecodedPairsProgram(decoded_memory, true);
    bool same = true;
    for (int pair = 0; pair < kPairs && same; ++pair) {
      reference->RunCycle();
      decoded->RunCycle();
      same = SameRun(*reference, reference_memory, *decoded, decoded_memory);
    }
    Check(same, kName, "every pair from its decoded form leaves the core and the memory as the general way does");
    Check(decoded->ReadInteger(11) > 0 && decoded->ReadInteger(12) > 0 && decoded->Faults().counts != I860Faults{}.counts, kName,
          "the overwritten instruction runs as fetched until ITI, the new one after it, and the program traps");
  }
  {
    Memory reference_memory;
    Memory decoded_memory;
    const auto reference = DecodedPairsProgram(reference_memory, false);
    const auto decoded = DecodedPairsProgram(decoded_memory, true);
    bool same = true;
    for (int batch = 0; batch < kPairs / kBatch && same; ++batch) {
      for (int pair = 0; pair < kBatch; ++pair) {
        reference->RunCycle();
      }
      decoded->RunCycles(kBatch);
      same = SameRun(*reference, reference_memory, *decoded, decoded_memory);
    }
    Check(same, kName, "a batch of decoded pairs leaves the core and the memory as single pairs the general way do");
  }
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

/** @brief The value the shift tests shift: `0x80000003`, whose sign bit tells `shra` from `shr` and whose low bits move under `shl`. */
constexpr std::uint32_t kShiftedValue = 0x80000003U;
/** @brief A count of `32`, the width of the operand, which the i860 takes as `0`. */
constexpr std::uint32_t kCountOfWidth = 32;
/** @brief A count of `33`, which the i860 takes as `1`. */
constexpr std::uint32_t kCountPastWidth = 33;
/** @brief The constant `0xffff`, which is `-1` once sign-extended and which the i860 takes as a count of `31`. */
constexpr std::uint16_t kConstantMinusOne = 0xffff;
/** @brief The lowest bit of PSR.SC, the shift count `shr` keeps for `shrd`: bit 17. */
constexpr unsigned kPsrShiftCountShift = 17;
/** @brief PSR.SC's five bits once shifted down by `kPsrShiftCountShift`: `0x1f`. */
constexpr std::uint32_t kPsrShiftCountBits = 0x1fU;

/**
 * @brief Checks that `shl`, `shr` and `shra` take their count modulo 32, by a register and by a constant, as section
 *        7.8 of Intel's i860 Programmer's Reference Manual says, and that `shr` keeps the count it used in PSR.SC.
 *
 * Every case shifts `r2`, which holds `kShiftedValue`, into `r4`, by `r3` in the register form.
 */
void TestShiftCounts() {
  struct Case {
    std::uint32_t instruction;                 ///< The shift.
    std::uint32_t count;                       ///< What `r3` holds.
    std::uint32_t result;                      ///< What `r4` holds afterwards.
    std::optional<std::uint32_t> shift_count;  ///< What PSR.SC holds afterwards, for `shr`; none for `shl` and `shra`, which leave it.
    const char *what;                          ///< What the check expects, in words.
  };
  const std::array cases{
      Case{ShiftByRegister(kShiftLeft, 3, 2, 4), kCountOfWidth, 0x80000003U, std::nullopt, "shl by a register of 32 shifts by 0"},
      Case{ShiftByRegister(kShiftLeft, 3, 2, 4), kCountPastWidth, 0x00000006U, std::nullopt, "shl by a register of 33 shifts by 1"},
      Case{ShiftByConstant(kShiftLeft, kCountOfWidth, 2, 4), 0, 0x80000003U, std::nullopt, "shl by the constant 32 shifts by 0"},
      Case{ShiftByConstant(kShiftLeft, kConstantMinusOne, 2, 4), 0, 0x80000000U, std::nullopt, "shl by the constant -1 shifts by 31"},
      Case{ShiftByRegister(kShiftRight, 3, 2, 4), kCountOfWidth, 0x80000003U, 0, "shr by a register of 32 shifts by 0 and keeps 0 in PSR.SC"},
      Case{ShiftByRegister(kShiftRight, 3, 2, 4), kCountPastWidth, 0x40000001U, 1, "shr by a register of 33 shifts by 1 and keeps 1 in PSR.SC"},
      Case{ShiftByConstant(kShiftRight, kCountPastWidth, 2, 4), 0, 0x40000001U, 1, "shr by the constant 33 shifts by 1 and keeps 1 in PSR.SC"},
      Case{ShiftByConstant(kShiftRight, kConstantMinusOne, 2, 4), 0, 0x00000001U, 31, "shr by the constant -1 shifts by 31 and keeps 31 in PSR.SC"},
      Case{ShiftByRegister(kShiftRightArithmetic, 3, 2, 4), kCountOfWidth, 0x80000003U, std::nullopt, "shra by a register of 32 shifts by 0"},
      Case{ShiftByRegister(kShiftRightArithmetic, 3, 2, 4), kCountPastWidth, 0xc0000001U, std::nullopt, "shra by a register of 33 shifts by 1"},
      Case{ShiftByConstant(kShiftRightArithmetic, kCountOfWidth, 2, 4), 0, 0x80000003U, std::nullopt, "shra by the constant 32 shifts by 0"},
      Case{ShiftByConstant(kShiftRightArithmetic, kConstantMinusOne, 2, 4), 0, 0xffffffffU, std::nullopt, "shra by the constant -1 shifts by 31"},
  };
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, one.instruction);
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteInteger(2, kShiftedValue);
    core.WriteInteger(3, one.count);
    core.RunCycle();
    const std::uint32_t shift_count = (core.ReadControl(Control::Psr) >> kPsrShiftCountShift) & kPsrShiftCountBits;
    Check(core.ReadInteger(4) == one.result && (!one.shift_count || shift_count == *one.shift_count), kName, one.what);
  }
}

/** @brief The most negative 32-bit integer's bits: `0x80000000`, whose negation does not fit 32 bits. */
constexpr std::uint32_t kMostNegative = 0x80000000U;
/** @brief The most positive 32-bit integer: `0x7fffffff`. */
constexpr std::uint32_t kMostPositive = 0x7fffffffU;
/** @brief PSR.CC, the condition code: bit 2. */
constexpr std::uint32_t kPsrConditionCode = 1U << 2;
/** @brief PSR.LCC, the loop condition code `bla` reads and writes: bit 3. */
constexpr std::uint32_t kPsrLoopConditionCode = 1U << 3;
/** @brief `shl r0,r0,r0`, which changes no register and, unlike `kNoOperation`, an `addu` that writes PSR.CC, leaves PSR.CC as it is. */
constexpr std::uint32_t kConditionKeepingNoOperation = ShiftByRegister(kShiftLeft, 0, 0, 0);

/**
 * @brief Checks that `adds` and `bla` decide CC and LCC by the true sum of their operands, as pages 7-9 and 7-16 of
 *        Intel's i860 Programmer's Reference Manual say, the most negative operand included.
 */
void TestSignedSums() {
  struct Case {
    std::uint32_t source1;  ///< What `r3`, the instruction's `isrc1`, holds.
    std::uint32_t source2;  ///< What `r2`, its `isrc2`, holds.
    bool negative;          ///< Whether their true sum is below `0`.
    const char *what;       ///< What the check of `adds` expects, in words.
  };
  const std::array cases{
      Case{kMostNegative, 0, true, "adds of the most negative integer and 0 sets CC"},
      Case{kMostNegative, kMostPositive, true, "adds of the most negative and the most positive integer sets CC, as their sum is -1"},
      Case{kMostPositive, 1, false, "adds whose true sum is 2^31 clears CC, though its 32-bit result is negative"},
  };
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, AddSigned(3, 2, 4));
    memory.Instruction(kResetPc + 4, kConditionKeepingNoOperation);
    NdI860 core{memory};
    core.WriteInteger(2, one.source2);
    core.WriteInteger(3, one.source1);
    // CC starts as the opposite of what the sum gives, so the check sees `adds` write it.
    core.WriteControl(Control::Psr, one.negative ? 0 : kPsrConditionCode);
    core.RunCycle();
    const bool condition = (core.ReadControl(Control::Psr) & kPsrConditionCode) != 0;
    Check(condition == one.negative && core.ReadInteger(4) == one.source1 + one.source2, kName, one.what);
  }
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, BranchOnLoopAdd(3, 2, 1));
    memory.Instruction(kResetPc + 4, kNoOperation);
    memory.Instruction(kResetPc + 8, kNoOperation);
    NdI860 core{memory};
    core.WriteInteger(2, one.source2);
    core.WriteInteger(3, one.source1);
    core.WriteControl(Control::Psr, one.negative ? kPsrLoopConditionCode : 0);
    core.RunCycle();
    const bool loop_condition = (core.ReadControl(Control::Psr) & kPsrLoopConditionCode) != 0;
    Check(loop_condition == !one.negative && core.ReadInteger(2) == one.source1 + one.source2, kName,
          one.negative ? "bla clears LCC where the true sum of its operands is negative, the most negative operand included"
                       : "bla sets LCC where the true sum of its operands is 0 or more, though its 32-bit result is negative");
  }
}

/** @brief Bits 0 to 53 of `fmlow`'s result, the ones section 8.2.2 of Intel's 240875-001 defines; the 10 above are undefined. */
constexpr std::uint64_t kMultiplyLowDefinedBits = (std::uint64_t{1} << 54U) - 1U;

/**
 * @brief Checks that `fmlow` gives bits 0 to 52 of its operands' 106-bit mantissa product in bits 0 to 52, and bit 105
 *        in bit 53, taking the implicit 1 where an exponent field is not zero and the integer product where both are.
 */
void TestMultiplyLow() {
  struct Case {
    std::uint64_t source1;  ///< The bits of `f2`.
    std::uint64_t source2;  ///< The bits of `f4`.
    std::uint64_t result;   ///< The bits `f6` holds afterwards.
    const char *what;       ///< What the check expects, in words.
  };
  const std::array cases{
      Case{6, 7, 42, "fmlow of 6 and 7, whose exponent fields are zero, gives their integer product"},
      Case{0xffffffffULL, 0x200000ULL, 0x001fffffffe00000ULL, "fmlow of two integers whose product reaches bit 52 gives the integer product's low 53 bits"},
      Case{0x4000000000000001ULL, 0x4000000000000002ULL, 0x0010000000000002ULL,
           "fmlow of two doubles with an even exponent field takes their implicit 1s: (2^52 + 1)(2^52 + 2) gives 2^52 + 2"},
      Case{0xc000000000000001ULL, 0x4000000000000002ULL, 0x0010000000000002ULL, "fmlow of a negative double gives the same bits, as the sign is no part of a mantissa"},
      Case{0x3ff8000000000000ULL, 0x3ff8000000000000ULL, 0x0020000000000000ULL, "fmlow of 1.5 and 1.5 puts the product's bit 105 into bit 53"},
      Case{0x3fffffffffffffffULL, 0x3fffffffffffffffULL, 0x0020000000000001ULL, "fmlow of the largest mantissa with itself gives (2^53 - 1)^2's bit 105 and its low 53 bits"},
  };
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, MultiplyLow(2, 4, 6));
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteFloat64Bits(2, one.source1);
    core.WriteFloat64Bits(4, one.source2);
    core.RunCycle();
    Check((core.ReadFloat64Bits(6) & kMultiplyLowDefinedBits) == one.result, kName, one.what);
  }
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

/** @brief `intovr`, the core escape instruction with code 4, which takes the instruction trap where EPSR.OF is set. */
constexpr std::uint32_t kTrapOnOverflow = 0x4c000004U;
/** @brief A core escape word with code 6, which names no instruction. */
constexpr std::uint32_t kUnknownEscape = 0x4c000006U;
/** @brief EPSR.OF: the last integer addition overflowed. */
constexpr std::uint32_t kEpsrOverflow = 1U << 24;
/** @brief PSR.IT: an instruction took the trap. */
constexpr std::uint32_t kPsrInstructionTrap = 1U << 8;

/**
 * @brief Runs one core escape word at the reset PC, before a no-operation, and tells whether it took the instruction trap.
 * @param instruction The word.
 * @param epsr The bits set in EPSR before it runs.
 * @return `true` where the core is at the trap vector with PSR.IT set and `fir` at the word, `false` where it ran on
 *         to the next pair with PSR.IT clear, and none for anything else.
 */
std::optional<bool> EscapeTraps(std::uint32_t instruction, std::uint32_t epsr) {
  Memory memory;
  memory.Instruction(kResetPc, instruction);
  memory.Instruction(kResetPc + 4, kNoOperation);
  NdI860 core{memory};
  core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | epsr);
  core.RunCycle();
  const bool trap_bit = (core.ReadControl(Control::Psr) & kPsrInstructionTrap) != 0;
  if (core.Pc() == kResetPc && trap_bit && core.ReadControl(Control::Fir) == kResetPc) {
    return true;
  }
  if (core.Pc() == kResetPc + 8 && !trap_bit) {
    return false;
  }
  return std::nullopt;
}

/** @brief Checks that each core escape code reaches its own instruction: `intovr` by EPSR.OF, and a code without one by the trap. */
void TestCoreEscapes() {
  Check(EscapeTraps(kTrapOnOverflow, 0) == false, kName, "intovr with EPSR.OF clear runs on");
  Check(EscapeTraps(kTrapOnOverflow, kEpsrOverflow) == true, kName, "intovr with EPSR.OF set takes the instruction trap at its own address");
  Check(EscapeTraps(kUnknownEscape, 0) == true, kName, "a core escape code without an instruction takes the instruction trap");
}

/** @brief PSR.IM: external interrupts are taken. */
constexpr std::uint32_t kPsrInterruptMode = 1U << 4;
/** @brief PSR.PIM: what PSR.IM was before the trap, which `bri` puts back. */
constexpr std::uint16_t kPsrPreviousInterruptMode = 1U << 5;
/** @brief A virtual page mapped to no RAM, as a device's is: the page after the paging tests' eight data pages. */
constexpr std::uint32_t kDevicePage = kDataPage + (8 * kPageBytes);
/** @brief The physical page `kDevicePage` is mapped to: `0x00100000`, beyond the memory's RAM and below its video memory, so the bus offers it in place as neither. */
constexpr std::uint32_t kDeviceFrame = 0x00100000;
/** @brief A virtual page mapped to the video memory's first page: the third of the paging tests' data pages. */
constexpr std::uint32_t kVideoDataPage = kDataPage + (2 * kPageBytes);

/**
 * @brief Whether a step counts an effect once nothing but its instruction can.
 *
 * The step runs twice first, so that its pair, the pair that leads to it and the pages it reaches are in the core's
 * caches, whose filling counts.
 *
 * @param core The core, at a `bri r1`.
 * @param step The step's number.
 * @return Whether `NdI860::Effects()` moved while the step ran a third time.
 */
bool StepCounts(NdI860 &core, std::uint32_t step) {
  RunStep(core, step);
  RunStep(core, step);
  const std::uint64_t before = core.Effects();
  RunStep(core, step);
  return core.Effects() != before;
}

/**
 * @brief Prepares a core for the tests of its effects: the paging tests' setup with plain RAM and video memory in
 *        place, two data pages, a page of video memory, a page that is no memory, and the registers the tests'
 *        instructions reach them through.
 * @param memory The core's memory.
 * @param core The core: `r2` gets the first data page's address, `r5` a value to store, `r6` the address of the page
 *        that is no memory, `r7` the second data page's and `r10` the page of video memory's.
 */
void StartEffects(Memory &memory, NdI860 &core) {
  memory.plain = true;
  memory.video_in_place = true;
  StartPaging(memory, core);
  memory.SetEntry(DataEntry(kDataPage), kFirstFrame | kEntryOpen);
  memory.SetEntry(DataEntry(kDataPage + kPageBytes), (kFirstFrame + kPageBytes) | kEntryOpen);
  memory.SetEntry(DataEntry(kVideoDataPage), kVideoBase | kEntryOpen);
  memory.SetEntry(DataEntry(kDevicePage), kDeviceFrame | kEntryOpen);
  core.WriteInteger(2, kDataPage);
  core.WriteInteger(5, 0x01020304);
  core.WriteInteger(6, kDevicePage);
  core.WriteInteger(7, kDataPage + kPageBytes);
  core.WriteInteger(10, kVideoDataPage);
}

/** @brief Checks each kind of effect the core counts, and what it does not count. */
void TestEffects() {
  struct Case {
    std::uint32_t instruction;  ///< The step's instruction.
    bool counts;                ///< Whether it is an effect.
    const char *what;           ///< What the check expects, in words.
  };
  const std::array cases{
      Case{AddImmediate(1, 3, 3), false, "integer arithmetic is no effect"},
      Case{LoadLong(0, 2, 3), false, "a 32-bit load from plain RAM is no effect"},
      Case{LoadShort(2, 3), false, "a 16-bit load from plain RAM is no effect"},
      Case{LoadByte(2, 3), false, "an 8-bit load from plain RAM is no effect"},
      Case{LoadLong(0, 10, 3), false, "a 32-bit load from video memory in place is no effect"},
      Case{LoadShort(10, 3), false, "a 16-bit load from video memory in place is no effect"},
      Case{LoadByte(10, 3), false, "an 8-bit load from video memory in place is no effect"},
      Case{StoreLong(5, 10), true, "a 32-bit store to video memory in place is an effect"},
      Case{StoreDouble(0, 10, 8), true, "a 64-bit floating-point store to video memory in place is an effect"},
      Case{LoadControl(Control::Psr, 4), false, "a load of a control register is no effect"},
      Case{BranchIfEqual(0, 0, 0), false, "a branch is no effect"},
      Case{StoreLong(5, 2), true, "a 32-bit store is an effect"},
      Case{StoreShort(5, 2), true, "a 16-bit store is an effect"},
      Case{StoreByte(5, 2), true, "an 8-bit store is an effect"},
      Case{StoreSingle(0, 2, 8), true, "a 32-bit floating-point store is an effect"},
      Case{StoreDouble(0, 2, 8), true, "a 64-bit floating-point store is an effect"},
      Case{StoreQuad(0, 2, 8), true, "a 128-bit floating-point store is an effect"},
      Case{StorePixels(2, 8), true, "a pixel store is an effect"},
      Case{LoadLong(0, 6, 3), true, "a load from a page that is no plain RAM is an effect"},
      Case{StoreControl(0, static_cast<std::uint32_t>(Control::Db)), true, "a write of a control register is an effect"},
      Case{Fix(2, 4, false, true, false), true, "a floating-point instruction is an effect"},
      Case{AddPixels(8, 10, 12), true, "a graphics instruction is an effect"},
      Case{LoadSingle(0, 2, 8), true, "a 32-bit floating-point load is an effect"},
      Case{LoadDouble(0, 2, 8), true, "a 64-bit floating-point load is an effect"},
      Case{PipedLoadDouble(0, 2, 8), true, "a load through the load pipeline is an effect"},
      Case{IntegerToFloat(5, 8), true, "a transfer into a floating-point register is an effect"},
      Case{kTrap, true, "a trap instruction is an effect"},
      Case{kIllegalInstruction, true, "an instruction the decoder does not know is an effect"},
      Case{kLock, true, "lock is an effect"},
      Case{kUnlock, true, "unlock is an effect"},
  };
  // Each case has a core of its own, as a step's pair stays in the core's cache once it has run.
  for (const Case &one : cases) {
    Memory memory;
    NdI860 core{memory};
    StartEffects(memory, core);
    PutStep(memory, 0, one.instruction);
    Check(StepCounts(core, 0) == one.counts, kName, one.what);
  }

  Memory memory;
  NdI860 core{memory};
  Check(core.Effects() == 1, kName, "a new core has counted its reset as its one effect");
  StartEffects(memory, core);
  PutStep(memory, 0, LoadLong(0, 7, 3));
  PutStep(memory, 1, AddImmediate(1, 3, 3));
  core.WriteInteger(7, kDataPage);
  // Twice, so that the first step, the pair that leads away from it and its page are in the core's caches.
  RunStep(core, 0);
  RunStep(core, 0);
  const std::uint64_t before_fetch = core.Effects();
  RunStep(core, 1);
  Check(core.Effects() != before_fetch, kName, "a pair fetched through the bus is an effect, whatever its instructions are");
  RunStep(core, 1);
  const std::uint64_t after_fetch = core.Effects();
  RunStep(core, 1);
  Check(core.Effects() == after_fetch, kName, "and the same pair from the core's cache is none");
  const std::uint64_t before_walk = core.Effects();
  core.WriteInteger(7, kDataPage + kPageBytes);
  RunStep(core, 0);
  Check(core.Effects() != before_walk, kName, "a first load from a page is an effect, as it walks the page tables");
  const std::uint64_t after_walk = core.Effects();
  RunStep(core, 0);
  Check(core.Effects() == after_walk, kName, "and a second load from it is none");

  const std::uint64_t before_calls = core.Effects();
  core.WriteInteger(9, 1);
  core.SetExternalInterrupt(true);
  core.SetExternalInterrupt(false);
  core.Pause(true);
  core.Pause(false);
  Check(core.Effects() == before_calls, kName, "a write of an integer register, the interrupt line and a pause are no effects");
  core.WriteControl(Control::Db, 0);
  const std::uint64_t after_control = core.Effects();
  core.WriteFloat32Bits(8, 1);
  const std::uint64_t after_single = core.Effects();
  core.WriteFloat64Bits(8, 1);
  const std::uint64_t after_double = core.Effects();
  core.Reset();
  Check(after_control > before_calls && after_single > after_control && after_double > after_single && core.Effects() > after_double, kName,
        "a write of a control or a floating-point register from outside and a reset are effects");
}

/** @brief Checks the effects of loads without address translation, and of an external interrupt. */
void TestEffectsWithoutTranslation() {
  constexpr std::uint32_t kBeyondRam = 0x00100000;
  for (const bool in_place : {true, false}) {
    Memory memory;
    memory.plain = in_place;
    memory.video_in_place = in_place;
    memory.Instruction(kResetPc, LoadLong(0, 2, 3));
    memory.Instruction(kResetPc + 4, BranchIfEqual(0, 0, -2));
    NdI860 core{memory};
    core.WriteInteger(2, 0);
    core.RunCycle();
    const std::uint64_t before = core.Effects();
    core.RunCycle();
    Check((core.Effects() != before) == !in_place, kName,
          in_place ? "without translation, a load from RAM the bus offers as plain is no effect" : "without translation, a load from RAM the bus offers as no plain page is an effect");
    core.WriteInteger(2, kVideoBase);
    const std::uint64_t before_video = core.Effects();
    core.RunCycle();
    Check((core.Effects() != before_video) == !in_place, kName,
          in_place ? "without translation, a load from video memory the bus offers in place is no effect"
                   : "without translation, a load from video memory the bus offers as no page is an effect");
    core.WriteInteger(2, kBeyondRam);
    const std::uint64_t before_beyond = core.Effects();
    core.RunCycle();
    Check(core.Effects() != before_beyond, kName, "without translation, a load from beyond the RAM is an effect");
  }
  Memory memory;
  memory.Instruction(kResetPc, kNoOperation);
  memory.Instruction(kResetPc + 4, BranchIfEqual(0, 0, -2));
  NdI860 core{memory};
  core.WriteControl(Control::Psr, kPsrInterruptMode);
  core.RunCycle();
  const std::uint64_t before = core.Effects();
  core.RunCycle();
  const bool loop_counts = core.Effects() != before;
  core.SetExternalInterrupt(true);
  core.RunCycle();
  Check(!loop_counts && core.Effects() != before && (core.ReadControl(Control::Psr) & kPsrInterruptMode) == 0, kName, "an external interrupt taken is an effect");
}

/** @brief FSR.FTE: the floating-point trap is enabled. */
constexpr std::uint32_t kFsrTrapEnable = 1U << 5;
/** @brief Positive infinity as a single's bits: `0x7f800000`, which `fix` cannot convert. */
constexpr std::uint32_t kSingleInfinity = 0x7f800000U;

/**
 * @brief Whether a core has taken one fault and no other.
 * @param core The core.
 * @param fault The fault's kind.
 * @param address Where it happened.
 * @return `true` where the kind's count is `1`, every other count `0`, and the last fault that kind at that address.
 */
bool OnlyFault(const NdI860 &core, I860Fault fault, std::uint32_t address) {
  I860Faults expected;
  expected.counts.at(FaultIndex(fault)) = 1;
  expected.last = fault;
  expected.last_address = address;
  return core.Faults() == expected;
}

/** @brief Checks that each kind of fault has a name of its own for the admin's run state, and that its index leads back to it. */
void TestFaultNames() {
  std::vector<std::string_view> names;
  bool leads_back = true;
  for (std::size_t index = 0; index < kI860FaultKinds; ++index) {
    const I860Fault fault = FaultAt(index);
    leads_back = leads_back && fault != I860Fault::kNone && FaultIndex(fault) == index;
    names.push_back(FaultName(fault));
  }
  std::ranges::sort(names);
  Check(leads_back && std::ranges::adjacent_find(names) == names.end() && std::ranges::none_of(names, &std::string_view::empty), kName,
        "each kind of fault has a name of its own, and its index leads back to it");
  Check(FaultName(I860Fault::kNone).empty(), kName, "no fault has no name, since the run state writes null for it");
}

/** @brief Checks that the core counts each kind of fault it traps for, where it happened, and no fault for the external interrupt. */
void TestFaults() {
  {
    Memory memory;
    const NdI860 core{memory};
    Check(core.Faults() == I860Faults{}, kName, "a new core has taken no fault");
  }
  struct Case {
    std::uint32_t instruction;  ///< The instruction at the reset PC.
    std::uint32_t epsr;         ///< The bits set in EPSR before it runs.
    std::uint32_t fsr;          ///< FSR before it runs.
    I860Fault fault;            ///< The fault it takes.
    const char *what;           ///< What the check expects, in words.
  };
  const std::array cases{
      Case{kIllegalInstruction, 0, 0, I860Fault::kUnknownInstruction, "an opcode the decoder lacks counts as an unknown instruction at its address"},
      Case{kLock, 0, 0, I860Fault::kUnknownInstruction, "lock counts as an unknown instruction"},
      Case{kTrap, 0, 0, I860Fault::kTrapInstruction, "trap counts as a trap instruction"},
      Case{kTrapOnOverflow, kEpsrOverflow, 0, I860Fault::kOverflow, "intovr with EPSR.OF set counts as an overflow"},
      Case{Fix(2, 4, false, true, false), 0, kFsrTrapEnable, I860Fault::kFloatingPoint, "fix of infinity with FSR.FTE set counts as a floating-point fault"},
  };
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, one.instruction);
    NdI860 core{memory};
    core.WriteControl(Control::Epsr, core.ReadControl(Control::Epsr) | one.epsr);
    core.WriteControl(Control::Fsr, one.fsr);
    core.WriteFloat32Bits(2, kSingleInfinity);
    core.RunCycle();
    Check(core.Pc() == kResetPc && OnlyFault(core, one.fault, kResetPc), kName, one.what);
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, kTrapOnOverflow);
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.RunCycle();
    Check(core.Pc() == kResetPc + 8 && core.Faults() == I860Faults{}, kName, "intovr with EPSR.OF clear takes no fault");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, Call(2));
    memory.Instruction(kResetPc + 4, kIllegalInstruction);
    NdI860 core{memory};
    core.RunCycle();
    Check(OnlyFault(core, I860Fault::kUnknownInstruction, kResetPc + 4), kName, "a fault in a delay slot counts at the delay slot's address");
  }
  {
    constexpr std::uint32_t kMissingPage = kDataPage + kPageBytes;
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    core.WriteInteger(2, kDataPage);
    RunStep(core, 0);
    Check((core.ReadControl(Control::Psr) & kPsrDataTrap) != 0 && OnlyFault(core, I860Fault::kDataAccess, StepAddress(0)), kName,
          "a load from a missing page counts as a data access fault at the load's address");
    // The trap vector's `bri r1` leads to a page no entry maps, whose fetch traps.
    core.WriteInteger(1, kMissingPage);
    core.RunCycle();
    core.RunCycle();
    I860Faults expected;
    expected.counts.at(FaultIndex(I860Fault::kDataAccess)) = 1;
    expected.counts.at(FaultIndex(I860Fault::kInstructionAccess)) = 1;
    expected.last = I860Fault::kInstructionAccess;
    expected.last_address = kMissingPage;
    Check(core.Pc() == kResetPc && core.Faults() == expected, kName,
          "a fetch from a missing page counts as an instruction access fault at its address, and the earlier fault stays counted");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, kTrap);
    NdI860 core{memory};
    core.RunCycle();
    core.RunCycle();
    core.Reset();
    I860Faults expected;
    expected.counts.at(FaultIndex(I860Fault::kTrapInstruction)) = 2;
    expected.last = I860Fault::kTrapInstruction;
    expected.last_address = kResetPc;
    Check(core.Faults() == expected, kName, "every trap counts once, and a reset keeps the counts");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, kNoOperation);
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteControl(Control::Psr, kPsrInterruptMode);
    core.SetExternalInterrupt(true);
    core.RunCycle();
    Check(core.Pc() == kResetPc && (core.ReadControl(Control::Psr) & kPsrInterruptMode) == 0 && core.Faults() == I860Faults{}, kName,
          "a trap the external interrupt alone raises counts no fault");
  }
}

/** @brief FSR.SE, the source exception: bit 8, which a conversion sets for a source that is not finite. */
constexpr std::uint32_t kFsrSourceException = 1U << 8;
/** @brief FSR.AO, the adder's overflow: bit 14, which a conversion sets for a finite source whose integer does not fit 32 bits. */
constexpr std::uint32_t kFsrAdderOverflow = 1U << 14;
/** @brief The two FSR bits by which a conversion reports a source it cannot convert: `kFsrSourceException` and `kFsrAdderOverflow`. */
constexpr std::uint32_t kFsrConversionExceptions = kFsrSourceException | kFsrAdderOverflow;

/**
 * @brief Checks how `fix`, `pfix`, `ftrunc` and `pftrunc` report a source they cannot convert: a finite one whose
 *        integer does not fit 32 bits in FSR.AO, one that is not finite in FSR.SE, both with the most negative integer,
 *        and with FSR.FTE set the trap. A source that converts clears both bits. Every case starts with both bits set,
 *        so a bit it expects clear is one the conversion cleared.
 */
void TestConversionExceptions() {
  struct Case {
    std::uint32_t instruction;  ///< The conversion, from `f2` into `f4`, rounding to nearest where it is `fix`.
    std::uint64_t source;       ///< The bits of `f2`: a double's, or for `.sd` a single's in the low 32 bits.
    std::uint32_t result;       ///< The bits `f4` holds afterwards.
    std::uint32_t exceptions;   ///< The bits of `kFsrConversionExceptions` that FSR holds afterwards.
    const char *what;           ///< What the check expects, in words.
  };
  const std::array cases{
      Case{Truncate(2, 4, true, false), std::bit_cast<std::uint64_t>(-2.75), static_cast<std::uint32_t>(-2), 0,
           "ftrunc.dd of -2.75 gives -2 and clears FSR.SE and FSR.AO"},
      Case{Truncate(2, 4, true, false), std::bit_cast<std::uint64_t>(-2147483648.5), kMostNegative, 0,
           "ftrunc.dd of -2147483648.5 gives the most negative integer, which fits"},
      Case{Truncate(2, 4, true, false), std::bit_cast<std::uint64_t>(2147483648.0), kMostNegative, kFsrAdderOverflow,
           "ftrunc.dd of 2147483648, one past the most positive integer, sets FSR.AO"},
      Case{Truncate(2, 4, false, false), std::bit_cast<std::uint32_t>(3.0e9F), kMostNegative, kFsrAdderOverflow, "ftrunc.sd of 3e9 sets FSR.AO"},
      Case{Truncate(2, 4, true, false), std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN()), kMostNegative, kFsrSourceException,
           "ftrunc.dd of a NaN sets FSR.SE and not FSR.AO"},
      Case{Fix(2, 4, true, true, false), std::bit_cast<std::uint64_t>(2147483647.25), kMostPositive, 0,
           "fix.dd of 2147483647.25 rounds to the most positive integer, which fits"},
      Case{Fix(2, 4, true, true, false), std::bit_cast<std::uint64_t>(2147483647.5), kMostNegative, kFsrAdderOverflow,
           "fix.dd of 2147483647.5 rounds past the most positive integer and sets FSR.AO"},
      Case{Fix(2, 4, false, true, false), std::bit_cast<std::uint32_t>(-std::numeric_limits<float>::infinity()), kMostNegative, kFsrSourceException,
           "fix.sd of minus infinity sets FSR.SE and not FSR.AO"},
      Case{Fix(2, 4, true, true, true), std::bit_cast<std::uint64_t>(-1.0e10), kMostNegative, kFsrAdderOverflow, "pfix.dd of -1e10 sets FSR.AO"},
  };
  for (const Case &one : cases) {
    Memory memory;
    memory.Instruction(kResetPc, one.instruction);
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteControl(Control::Fsr, kFsrConversionExceptions);
    core.WriteFloat64Bits(2, one.source);
    core.RunCycle();
    Check(core.ReadFloat32Bits(4) == one.result && (core.ReadControl(Control::Fsr) & kFsrConversionExceptions) == one.exceptions, kName, one.what);
  }
  {
    // What `pftrunc` writes to `fdest` is not the pipeline's (`insn_ftrunc()`), so only FSR is checked.
    Memory memory;
    memory.Instruction(kResetPc, Truncate(2, 4, true, true));
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteControl(Control::Fsr, kFsrConversionExceptions);
    core.WriteFloat64Bits(2, std::bit_cast<std::uint64_t>(1.0e10));
    core.RunCycle();
    Check((core.ReadControl(Control::Fsr) & kFsrConversionExceptions) == kFsrAdderOverflow, kName, "pftrunc.dd of 1e10 sets FSR.AO");
  }
  Memory memory;
  memory.Instruction(kResetPc, Truncate(2, 4, true, false));
  NdI860 core{memory};
  core.WriteFloat64Bits(2, std::bit_cast<std::uint64_t>(1.0e10));
  core.WriteControl(Control::Fsr, kFsrTrapEnable);
  core.RunCycle();
  Check(core.Pc() == kResetPc && OnlyFault(core, I860Fault::kFloatingPoint, kResetPc) &&
            (core.ReadControl(Control::Fsr) & kFsrConversionExceptions) == kFsrAdderOverflow,
        kName, "ftrunc of 1e10 with FSR.FTE set sets FSR.AO and takes the floating-point trap");
}

/**
 * @brief Checks the snapshot of a trap for an instruction access fault and an unknown instruction: the cycles that led
 *        there with their words, the registers, one snapshot until it is taken, and none for a data access fault.
 */
void TestSnapshot() {
  constexpr std::uint32_t kMissingPage = kDataPage + kPageBytes;
  constexpr std::uint32_t kOtherMissingPage = kDataPage + (2 * kPageBytes);
  constexpr std::uint32_t kMarker = 0x5a5a1234U;
  // The word the core reads in place of a pair whose fetch traps.
  constexpr std::uint32_t kRefusedFetch = 0xffeeffeeU;
  constexpr std::size_t kTrapCycle = kI860PairHistory - 1;
  constexpr std::size_t kBranchCycle = kI860PairHistory - 2;
  {
    Memory memory;
    NdI860 core{memory};
    StartPaging(memory, core);
    PutStep(memory, 0, LoadLong(0, 2, 3));
    core.WriteInteger(2, kDataPage);
    RunStep(core, 0);
    const bool none_for_data = !core.TakeSnapshot() && (core.ReadControl(Control::Psr) & kPsrDataTrap) != 0;
    // The trap vector's `bri r1` leads to a page no entry maps.
    core.WriteInteger(1, kMissingPage);
    core.WriteInteger(7, kMarker);
    core.RunCycle();
    core.RunCycle();
    const std::optional<I860Snapshot> snapshot = core.TakeSnapshot();
    Check(none_for_data, kName, "a data access fault takes no snapshot");
    Check(snapshot && snapshot->fault == I860Fault::kInstructionAccess && snapshot->fir == kMissingPage && snapshot->registers.at(1) == kMissingPage &&
              snapshot->registers.at(7) == kMarker && snapshot->dirbase == kPaging,
          kName, "a fetch from a missing page takes a snapshot of the fault, its address, the registers and dirbase");
    Check(snapshot && snapshot->pairs.at(kTrapCycle).address == kMissingPage && snapshot->pairs.at(kTrapCycle).low == kRefusedFetch &&
              snapshot->pairs.at(kBranchCycle).address == kResetPc && snapshot->pairs.at(kBranchCycle).low == BranchIndirect(1) &&
              snapshot->pairs.at(kBranchCycle).high == kNoOperation,
          kName, "its last cycle is the trap's, after the cycle whose bri led there, with both of that pair's words");
    Check(!core.TakeSnapshot(), kName, "a snapshot is taken once");
    core.WriteInteger(1, kOtherMissingPage);
    core.RunCycle();
    core.RunCycle();
    core.WriteInteger(1, kMissingPage);
    core.RunCycle();
    core.RunCycle();
    const std::optional<I860Snapshot> first = core.TakeSnapshot();
    Check(first && first->fir == kOtherMissingPage && core.Faults().last_address == kMissingPage, kName,
          "while a snapshot waits, the next fault counts but keeps the snapshot that waits");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, kIllegalInstruction);
    NdI860 core{memory};
    core.RunCycle();
    const std::optional<I860Snapshot> snapshot = core.TakeSnapshot();
    Check(snapshot && snapshot->fault == I860Fault::kUnknownInstruction && snapshot->fir == kResetPc && snapshot->pairs.at(kTrapCycle).address == kResetPc &&
              snapshot->pairs.at(kTrapCycle).low == kIllegalInstruction && snapshot->pairs.at(0).address == 0,
          kName, "an unknown instruction takes a snapshot whose last cycle holds it, and whose cycles before the first are empty");
  }
}

/**
 * @brief Checks that a scalar quad load into `f0` writes `f2` and `f3` as one into `f4` writes `f6` and `f7`, and leaves
 *        `f0` and `f1` at `0`. The NeXTdimension kernel's return from a trap restores `f2` and `f3` that way, after it
 *        has used them for the pipelines (issue #239).
 */
void TestQuadLoadIntoZero() {
  constexpr std::uint32_t kQuadData = 0x8010U;
  constexpr std::array<std::uint32_t, 4> kWords{0x11223344U, 0x55667788U, 0x99aabbccU, 0xddeeff01U};
  // `1.0f`, the working value the kernel's trap return leaves in `f2` before it restores it.
  constexpr std::uint32_t kWorkingValue = 0x3f800000U;
  constexpr std::size_t kQuadRegisters = 4;
  const auto load = [&kWords](std::uint32_t destination) {
    Memory memory;
    for (std::uint32_t index = 0; index < kWords.size(); ++index) {
      memory.SetWord(kQuadData + (index * 4), kWords.at(index));
    }
    memory.Instruction(kResetPc, LoadQuad(0, 8, destination));
    memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 core{memory};
    core.WriteInteger(8, kQuadData);
    core.WriteFloat32Bits(destination + 2, kWorkingValue);
    core.WriteFloat32Bits(destination + 3, kWorkingValue);
    core.RunCycle();
    std::array<std::uint32_t, kQuadRegisters> registers{};
    for (std::size_t index = 0; index < kQuadRegisters; ++index) {
      registers.at(index) = core.ReadFloat32Bits(destination + index);
    }
    return registers;
  };
  const std::array<std::uint32_t, kQuadRegisters> into_zero = load(0);
  const std::array<std::uint32_t, kQuadRegisters> into_four = load(4);
  Check(into_zero.at(2) == into_four.at(2) && into_zero.at(3) == into_four.at(3) && into_zero.at(2) != kWorkingValue && into_zero.at(3) != kWorkingValue,
        kName, "a quad load into f0 writes f2 and f3 as one into f4 writes f6 and f7");
  Check(into_zero.at(0) == 0 && into_zero.at(1) == 0, kName, "a quad load into f0 leaves f0 and f1 at 0");
}

/**
 * @brief Checks that a snapshot names each floating-point register's bits and what last wrote it: `ixfr` in either half
 *        of a pair, a double result, and the scalar loads of a double and a quad, with the cycles since.
 */
void TestFloatWriters() {
  // The bits of `1.0f`.
  constexpr std::uint32_t kOne = 0x3f800000U;
  constexpr std::uint32_t kOther = 0x40000000U;
  constexpr std::uint32_t kDoubleData = 0x8000U;
  constexpr std::uint32_t kQuadData = 0x8010U;
  constexpr std::uint64_t kCyclesToTrap = 4;
  Memory memory;
  memory.Instruction(kResetPc, IntegerToFloat(5, 2));
  memory.Instruction(kResetPc + 4, IntegerToFloat(6, 3));
  memory.Instruction(kResetPc + 8, LoadDouble(0, 7, 10));
  memory.Instruction(kResetPc + 12, LoadQuad(0, 8, 12));
  memory.Instruction(kResetPc + 16, AddToDouble(2, 0, 8));
  memory.Instruction(kResetPc + 20, kNoOperation);
  memory.Instruction(kResetPc + 24, kIllegalInstruction);
  NdI860 core{memory};
  core.WriteInteger(5, kOne);
  core.WriteInteger(6, kOther);
  core.WriteInteger(7, kDoubleData);
  core.WriteInteger(8, kQuadData);
  for (std::uint64_t cycle = 0; cycle < kCyclesToTrap; ++cycle) {
    core.RunCycle();
  }
  const std::optional<I860Snapshot> snapshot = core.TakeSnapshot();
  const auto written = [&snapshot](std::size_t first, std::size_t count, std::uint32_t address, std::uint64_t cycle) {
    return std::ranges::all_of(std::span{snapshot->float_writes}.subspan(first, count),
                               [address, cycle](const auto &write) { return write.address == address && write.cycle == cycle; });
  };
  // `Reset()` clears `f2` to `f31` before the first pair, so a register no pair wrote names that cycle, `0`.
  const auto before_first_pair = [&snapshot](std::size_t first, std::size_t count) {
    return std::ranges::all_of(std::span{snapshot->float_writes}.subspan(first, count), [](const auto &write) { return write.cycle == 0; });
  };
  Check(snapshot && snapshot->cycle == kCyclesToTrap && snapshot->float_registers.at(2) == kOne && snapshot->float_registers.at(3) == kOther, kName,
        "a snapshot names the trap's cycle and the floating-point registers' bits");
  Check(snapshot && written(2, 1, kResetPc, 1) && written(3, 1, kResetPc + 4, 1), kName,
        "it names the ixfr that wrote a register, in the low and in the high half of a pair, and its cycle");
  Check(snapshot && written(10, 2, kResetPc + 8, 2) && written(12, 4, kResetPc + 12, 2) && written(8, 2, kResetPc + 16, 3), kName,
        "a scalar load of a double and of a quad and a double result name every register they wrote");
  Check(snapshot && written(0, 2, 0, 0) && before_first_pair(4, 4) && before_first_pair(16, 16), kName,
        "f0 and f1 name no writer, and a register no pair wrote names none after the reset");
}

/** @brief Checks the fingerprint of the kernel's waiting loop, of a loop that counts, and of each value it covers. */
void TestFingerprint() {
  {
    // The loop the NeXTdimension's kernel waits in, at the same place in its pairs and with the word 0x3EF0 above the address in r31.
    constexpr std::uint32_t kLoop = kResetPc - 0x40;
    constexpr std::uint16_t kWordOffset = 0x3ef0;
    constexpr std::uint32_t kWordPage = kDataPage + (3 * kPageBytes);
    constexpr std::uint32_t kWordFrame = kFirstFrame + (3 * kPageBytes);
    constexpr std::uint32_t kWord = kWordFrame + (kWordOffset & (kPageBytes - 1));
    Memory memory;
    memory.plain = true;
    NdI860 core{memory};
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kWordPage), kWordFrame | kEntryOpen);
    PutPagedInstruction(memory, kLoop, kNoOperation);
    PutPagedInstruction(memory, kLoop + 4, OrHigh(kDataPage >> 16, 0, 31));
    PutPagedInstruction(memory, kLoop + 8, LoadLongAt(kWordOffset, 31, 16));
    PutPagedInstruction(memory, kLoop + 12, BranchIfEqual(16, 0, -3));
    PutPagedInstruction(memory, kLoop + 16, Branch(-1));
    PutPagedInstruction(memory, kLoop + 20, kNoOperation);
    core.WriteInteger(1, kLoop + 4);
    // The way in, and two rounds that fill the core's caches.
    for (int cycle = 0; cycle < 5; ++cycle) {
      core.RunCycle();
    }
    const std::uint64_t effects = core.Effects();
    const I860Fingerprint at_orh = core.Fingerprint();
    const bool starts_at_orh = core.Pc() == kLoop + 4;
    core.RunCycle();
    const I860Fingerprint at_load = core.Fingerprint();
    bool comes_round = starts_at_orh && core.Pc() == kLoop + 8 && !(at_orh == at_load);
    for (int round = 0; round < 8; ++round) {
      core.RunCycle();
      comes_round = comes_round && core.Fingerprint() == at_orh && core.Pc() == kLoop + 4;
      core.RunCycle();
      comes_round = comes_round && core.Fingerprint() == at_load && core.Pc() == kLoop + 8;
    }
    Check(comes_round && core.Effects() == effects && core.ReadInteger(31) == kDataPage, kName,
          "the kernel's waiting loop has no effect, and its fingerprint comes round every second cycle");
    memory.SetWord(kWord, 1);
    core.RunCycle();
    Check(core.Pc() == kLoop + 16 && !(core.Fingerprint() == at_orh) && !(core.Fingerprint() == at_load) && core.Effects() == effects, kName,
          "once its word is nonzero the loop is left, with another fingerprint and still no effect");
  }
  {
    Memory memory;
    memory.Instruction(kResetPc, AddImmediate(1, 5, 5));
    memory.Instruction(kResetPc + 4, BranchIfEqual(0, 0, -2));
    NdI860 core{memory};
    core.RunCycle();
    const std::uint64_t effects = core.Effects();
    std::vector<I860Fingerprint> seen{core.Fingerprint()};
    bool every_one_new = true;
    for (int cycle = 0; cycle < 64; ++cycle) {
      core.RunCycle();
      const I860Fingerprint now = core.Fingerprint();
      every_one_new = every_one_new && std::ranges::find(seen, now) == seen.end();
      seen.push_back(now);
    }
    Check(every_one_new && core.Effects() == effects && core.Pc() == kResetPc, kName,
          "a loop that counts in one register has no effect and comes back to its place, and its fingerprint is another each time");
  }
  {
    Memory memory;
    NdI860 core{memory};
    const I860Fingerprint untouched = core.Fingerprint();
    std::vector<I860Fingerprint> seen{untouched};
    bool every_one_new = true;
    bool every_one_back = true;
    const auto note = [&](const I860Fingerprint &changed) {
      every_one_new = every_one_new && std::ranges::find(seen, changed) == seen.end();
      seen.push_back(changed);
      every_one_back = every_one_back && core.Fingerprint() == untouched;
    };
    for (std::size_t index = 1; index < 32; ++index) {
      const std::uint32_t value = core.ReadInteger(index);
      core.WriteInteger(index, value ^ 1U);
      const I860Fingerprint changed = core.Fingerprint();
      core.WriteInteger(index, value);
      note(changed);
    }
    Check(every_one_new && every_one_back, kName, "each integer register changes the fingerprint in its own way, and the fingerprint comes back with its value");
    every_one_new = true;
    every_one_back = true;
    for (const Control control : {Control::Fir, Control::Psr, Control::Dirbase, Control::Epsr}) {
      const std::uint32_t value = core.ReadControl(control);
      // Bit 12 is DTB's lowest in `dirbase`, a pixel-size-free bit of `psr` and no bit of `epsr` the core reads.
      core.WriteControl(control, value ^ (1U << 12));
      const I860Fingerprint changed = core.Fingerprint();
      core.WriteControl(control, value);
      note(changed);
    }
    Check(every_one_new && every_one_back, kName, "fir, psr, dirbase and epsr each change it in their own way");
    core.SetExternalInterrupt(true);
    const I860Fingerprint raised = core.Fingerprint();
    core.SetExternalInterrupt(false);
    Check(std::ranges::find(seen, raised) == seen.end() && core.Fingerprint() == untouched, kName, "the interrupt line changes it");
    core.WriteInteger(0, 1);
    core.WriteFloat64Bits(8, 0x4000000000000000ULL);
    core.WriteControl(Control::Db, 0x1000);
    core.WriteControl(Control::Fsr, 1);
    core.Pause(true);
    Check(core.Fingerprint() == untouched, kName, "r0, a floating-point register, db, fsr and a pause leave it as it is");
  }
  {
    // Two cores alike in every register, one of which has been asked for the dual-instruction mode.
    Memory dual_memory;
    dual_memory.Instruction(kResetPc, DualFloatingAdd());
    dual_memory.Instruction(kResetPc + 4, kNoOperation);
    Memory single_memory;
    single_memory.Instruction(kResetPc, kFloatingAdd);
    single_memory.Instruction(kResetPc + 4, kNoOperation);
    NdI860 dual{dual_memory};
    NdI860 single{single_memory};
    dual.RunCycle();
    single.RunCycle();
    Check(SameRegisters(dual, single) && !(dual.Fingerprint() == single.Fingerprint()), kName, "the dual-instruction mode changes it where every register is alike");
  }
  {
    // A trap, then a loop of `ld.c fir,r0`: the first gives the trap's address and leaves fir, the second writes its own address into it, and from the third on nothing changes.
    Memory memory;
    memory.Instruction(kResetPc, LoadControl(Control::Fir, 0));
    memory.Instruction(kResetPc + 4, BranchIfEqual(1, 0, -2));
    memory.Instruction(kResetPc + 8, kIllegalInstruction);
    NdI860 core{memory};
    core.WriteInteger(1, 1);
    core.RunCycle();
    core.RunCycle();
    core.WriteInteger(1, 0);
    const std::uint64_t effects = core.Effects();
    const I860Fingerprint trapped = core.Fingerprint();
    const std::uint32_t trap_fir = core.ReadControl(Control::Fir);
    core.RunCycle();
    const I860Fingerprint first_load = core.Fingerprint();
    const bool fir_kept = core.ReadControl(Control::Fir) == trap_fir && core.Pc() == kResetPc;
    core.RunCycle();
    const I860Fingerprint second_load = core.Fingerprint();
    core.RunCycle();
    Check(trap_fir == kResetPc + 8 && fir_kept && !(trapped == first_load), kName, "whether the next load of fir gives a trap's address changes it where every register is alike");
    Check(!(first_load == second_load) && core.Fingerprint() == second_load && core.ReadControl(Control::Fir) == kResetPc && core.Effects() == effects, kName,
          "a loop that loads fir has no effect, and its fingerprint comes round once fir holds the load's own address");
  }
}

/** @brief Where the end-to-end tests' program starts: `0x100` below the trap vector, in the page of the ROM the paging tests map. */
constexpr std::uint32_t kWaiterMain = kResetPc - 0x100;
/** @brief The program's last loop, a branch to itself. */
constexpr std::uint32_t kWaiterEnd = kWaiterMain + 40;
/** @brief The address of the word the program waits for, in RAM. */
constexpr std::uint32_t kWaiterWord = kFirstFrame;
/** @brief The address the program copies the word to once it is nonzero. */
constexpr std::uint32_t kWaiterCopy = kWaiterWord + 8;
/** @brief The high half of what the trap handler, or the test in the m68k's place, writes into the word. */
constexpr std::uint16_t kWaiterValueHigh = 0x1234;
/** @brief The low half of it. */
constexpr std::uint16_t kWaiterValueLow = 0x5678;
/** @brief The whole of it: `0x12345678`. */
constexpr std::uint32_t kWaiterValue = (std::uint32_t{kWaiterValueHigh} << 16) | kWaiterValueLow;
/** @brief The cycles of each grant: `100`, about what a slice of the m68k grants, and no multiple of a batch. */
constexpr int kWaiterGrantCycles = 100;
/** @brief The grants of a run: `600`. */
constexpr int kWaiterGrants = 600;
/** @brief The grant before which the word's cause comes: the `300`th, in the middle of a rest. */
constexpr int kWaiterCauseGrant = 300;

/**
 * @brief An i860 with a program that waits for a word of its RAM to become nonzero, as the NeXTdimension's kernel does.
 *
 * The program sets `r31` to the word's page and goes round a loop of three cycles that loads the word and branches
 * back while it is zero. Once it is nonzero, the program writes its own address into `fir`, copies the word to
 * `kWaiterCopy`, and branches to itself for good at `kWaiterEnd`. The trap handler writes `kWaiterValue` into the
 * word, keeps interrupts masked after its return by clearing PSR.PIM, and returns with `bri`. What depends on where
 * in its loop the interrupt found the program is gone at the end: the handler clears the register it returns
 * through, and the program's own load of `fir` replaces the trap's address.
 */
struct Waiter {
  Memory memory;         ///< The memory, its RAM offered as plain pages.
  NdI860 core{memory};   ///< The core.

  /** @brief Builds the page tables, the program and the handler, and lets the core take external interrupts. */
  Waiter() {
    memory.plain = true;
    StartPaging(memory, core);
    memory.SetEntry(DataEntry(kDataPage), kWaiterWord | kEntryOpen);
    const std::array program{
        OrHigh(kDataPage >> 16, 0, 31), kNoOperation,                 // r31 = the word's page
        LoadLong(0, 31, 16),            kNoOperation,                 // the loop: the word
        kNoOperation,                   kNoOperation,                 // a cycle that makes the loop three long
        BranchIfEqual(16, 0, -5),       kNoOperation,                 // back while it is zero
        LoadControl(Control::Fir, 0),   StoreLongAt(16, 8, 31),       // fir = here, and the copy
        Branch(-1),                     kNoOperation,                 // the end
    };
    const std::array handler{
        BranchIfNotEqual(1, 0, 9),                         LoadControl(Control::Fir, 5),                          // at the start r1 leads to the program
        OrHigh(kWaiterValueHigh, 0, 6),                    OrImmediate(kWaiterValueLow, 6, 6),                    // the value
        StoreLongAt(6, 0, 31),                             LoadControl(Control::Psr, 7),                          // into the word
        AndNotImmediate(kPsrPreviousInterruptMode, 7, 7),  StoreControl(7, static_cast<std::uint32_t>(Control::Psr)),  // interrupts stay masked
        BranchIndirect(5),                                 Or(0, 0, 5),                                           // back, and r5 cleared
        BranchIndirect(1),                                 Or(0, 0, 1),                                           // the start: to the program, r1 cleared
    };
    for (std::size_t index = 0; index < program.size(); ++index) {
      PutPagedInstruction(memory, kWaiterMain + static_cast<std::uint32_t>(index * 4), program.at(index));
    }
    for (std::size_t index = 0; index < handler.size(); ++index) {
      PutPagedInstruction(memory, kResetPc + static_cast<std::uint32_t>(index * 4), handler.at(index));
    }
    core.WriteControl(Control::Psr, kPsrInterruptMode);
    core.WriteInteger(1, kWaiterMain);
  }

  /** @brief Whether the program has ended. @return `true` once the word is copied and the program is at its last loop. */
  [[nodiscard]] bool Ended() const { return memory.Word(kWaiterCopy) == kWaiterValue && core.Pc() == kWaiterEnd; }
};

/** @brief A core as a runner's board, with one message: the interrupt line raised. */
class WaiterBoard final : public I860Runner::Board {
public:
  /** @brief The board of a core. @param core The core, which outlives this. */
  explicit WaiterBoard(NdI860 &core) : m_pCore(&core) {}

  /// Whether the message that raises the interrupt line waits; `false` by default, and taking the messages clears it.
  bool interrupt_waits = false;

  void TakeMessages() override {
    if (interrupt_waits) {
      interrupt_waits = false;
      m_pCore->SetExternalInterrupt(true);
    }
  }
  [[nodiscard]] bool MessageWaits() override { return interrupt_waits; }
  [[nodiscard]] bool Halted() override { return m_pCore->IsHalted(); }
  void RunCycles(int cycles) override {
    for (int cycle = 0; cycle < cycles; ++cycle) {
      m_pCore->RunCycle();
    }
  }
  [[nodiscard]] std::uint64_t Effects() override { return m_pCore->Effects(); }
  [[nodiscard]] I860Fingerprint Fingerprint() override { return m_pCore->Fingerprint(); }

private:
  NdI860 *m_pCore;  ///< The core; never null.
};

/** @brief No core for a loop: the runner of these tests runs its rounds on the test's thread. */
class NoCore final : public I860Runner::Core {
public:
  [[nodiscard]] bool Start(void (*run)(void *context), void *context) override {
    static_cast<void>(run);
    static_cast<void>(context);
    return false;
  }
  void Wait() override {}
  void Wake() override {}
  void Join() override {}
  void EmulatorWait() override {}
  void EmulatorWake() override {}
};

/**
 * @brief Runs the waiting program twice, once with an i860 that rests while it only waits and once with one that
 *        runs every cycle, and checks that both end alike.
 *
 * Both get the same grants. Before the grant `kWaiterCauseGrant` the word's cause comes to both: the interrupt line
 * raised by a message, for the trap handler to write the word, or the word written into the RAM with no message, as
 * the m68k writes into the board's memory.
 *
 * @param by_interrupt Whether the cause is the interrupt; otherwise the word is written.
 * @param longest_rest The longest rest of the i860 that rests, in cycles.
 * @param grants_to_notice Within how many grants after the cause the resting i860 has to have ended its program.
 * @param ends_alike What the check that both end alike expects, in words.
 * @param notices What the check of `grants_to_notice` expects, in words.
 */
void CompareRestedAndRun(bool by_interrupt, int longest_rest, int grants_to_notice, const char *ends_alike, const char *notices) {
  Waiter rested;
  Waiter ran;
  WaiterBoard rested_board{rested.core};
  WaiterBoard ran_board{ran.core};
  NoCore no_core;
  I860Runner runner{rested_board, no_core, {.most_ahead = std::numeric_limits<int>::max(), .longest_rest = longest_rest}};
  bool ended_before_cause = false;
  bool noticed = false;
  for (int grant = 0; grant < kWaiterGrants; ++grant) {
    if (grant == kWaiterCauseGrant) {
      ended_before_cause = rested.Ended() || ran.Ended();
      if (by_interrupt) {
        rested_board.interrupt_waits = true;
        ran_board.interrupt_waits = true;
      } else {
        rested.memory.SetWord(kWaiterWord, kWaiterValue);
        ran.memory.SetWord(kWaiterWord, kWaiterValue);
      }
    }
    runner.RunHere(kWaiterGrantCycles);
    ran_board.TakeMessages();
    for (int cycle = 0; cycle < kWaiterGrantCycles; ++cycle) {
      ran.core.RunCycle();
    }
    if (grant == kWaiterCauseGrant + grants_to_notice) {
      noticed = rested.Ended();
    }
  }
  Check(!ended_before_cause && ran.Ended() && rested.Ended(), kName, "the program waits until its word is nonzero and then ends, rested or not");
  Check(SameRegisters(rested.core, ran.core) && rested.memory.ram == ran.memory.ram, kName, ends_alike);
  Check(noticed, kName, notices);
  Check(rested.core.CyclesRun() + runner.Rested() == ran.core.CyclesRun() && rested.core.CyclesRun() < ran.core.CyclesRun() / 8, kName,
        "the i860 that rests runs less than an eighth of the cycles, and its cycles run and rested are the other's cycles run");
}

/** @brief Checks, with the real core, that an i860 that rests while it only waits ends where one that runs every cycle ends. */
void TestRestEndToEnd() {
  /// A longest rest the runs never reach, so that only the message can end the rest the interrupt comes into: `2^20` cycles.
  constexpr int kNeverReached = 1 << 20;
  /// The grants after the interrupt's message within which the program has to have ended: `2`, the one that ends the rest and the one that runs the handler.
  constexpr int kGrantsToTakeInterrupt = 2;
  /// The longest rest of the run whose word is written with no message: `2048` cycles.
  constexpr int kShortRest = 2048;
  /// The grants after the write within which that program has to have ended: the grants of one longest rest, and two more to run.
  constexpr int kGrantsToSeeWord = (kShortRest / kWaiterGrantCycles) + 3;
  CompareRestedAndRun(true, kNeverReached, kGrantsToTakeInterrupt, "waiting for a word its trap handler writes on an interrupt, both end with the same registers and memory",
                      "a message ends the rest at once: the handler has run and the program ended two grants after it");
  CompareRestedAndRun(false, kShortRest, kGrantsToSeeWord, "waiting for a word that is written into its RAM with no message, both end with the same registers and memory",
                      "the rest's span ends it: the program has seen the word and ended within one longest rest");
}

/// The primary opcode of `addu isrc1,isrc2,idest`: `0x20`; the constant form of each of these opcodes is the one above it.
constexpr std::uint32_t kOpcodeAddUnsigned = 0x20;
/// The primary opcode of `subu isrc1,isrc2,idest`: `0x22`.
constexpr std::uint32_t kOpcodeSubtractUnsigned = 0x22;
/// The primary opcode of `subs isrc1,isrc2,idest`: `0x26`.
constexpr std::uint32_t kOpcodeSubtractSigned = 0x26;
/// The primary opcode of `shl isrc1,isrc2,idest`: `0x28`.
constexpr std::uint32_t kOpcodeShiftLeft = 0x28;
/// The primary opcode of `and isrc1,isrc2,idest`: `0x30`.
constexpr std::uint32_t kOpcodeAnd = 0x30;
/// The primary opcode of `or isrc1,isrc2,idest`: `0x38`.
constexpr std::uint32_t kOpcodeOr = 0x38;
/// The bit position of the primary opcode in an instruction word: `26`.
constexpr std::uint32_t kOpcodeShift = 26;

/**
 * @brief Encodes an integer instruction on two registers, `isrc1,isrc2,idest`.
 * @param opcode Its primary opcode, such as `kOpcodeSubtractSigned`.
 * @param source1 The first source register.
 * @param source2 The second source register.
 * @param destination The register that gets the result.
 * @return The instruction word.
 */
constexpr std::uint32_t Integer(std::uint32_t opcode, std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return (opcode << kOpcodeShift) | (source2 << 21) | (destination << 16) | (source1 << 11);
}

/**
 * @brief Encodes the constant form of an integer instruction, `#const,isrc2,idest`.
 * @param opcode The primary opcode of its register form, such as `kOpcodeAnd`; the constant form is the one above.
 * @param constant The 16-bit constant, which `addu`, `subu`, `subs` and `shl` sign-extend and `and` and `or` do not.
 * @param source2 The source register.
 * @param destination The register that gets the result.
 * @return The instruction word.
 */
constexpr std::uint32_t IntegerConstant(std::uint32_t opcode, std::uint16_t constant, std::uint32_t source2, std::uint32_t destination) {
  return ((opcode + 1) << kOpcodeShift) | (source2 << 21) | (destination << 16) | constant;
}

/** @brief Encodes `bnc lbroff`. */
constexpr std::uint32_t BranchIfNoCondition(std::int32_t offset) { return 0x78000000U | (static_cast<std::uint32_t>(offset) & 0x03ffffffU); }

/** @brief Encodes `bte #const5,isrc2,sbroff`, the offset in instructions from the one after the branch. */
constexpr std::uint32_t BranchIfEqualConstant(std::uint32_t constant, std::uint32_t source2, std::int32_t offset) {
  return 0x5c000000U | (source2 << 21) | (constant << 11) | SplitOffset(offset);
}

/** @brief Encodes `btne #const5,isrc2,sbroff`, the offset in instructions from the one after the branch. */
constexpr std::uint32_t BranchIfNotEqualConstant(std::uint32_t constant, std::uint32_t source2, std::int32_t offset) {
  return 0x54000000U | (source2 << 21) | (constant << 11) | SplitOffset(offset);
}

/// The offset in the program of `TranslatedProgram()` of the instruction it overwrites: `0x54`.
constexpr std::uint32_t kTranslatedPatchedOffset = 0x54;

/**
 * @brief Builds the program `TestTranslatedBlocks()` runs and a core to run it, with translated blocks or without.
 *
 * The reset vector branches to `kRamCode`, and so does every trap. Each round counts in `r5` and runs every
 * instruction the translator writes inline, each with registers and constants that change from round to round:
 * `addu`, `subu`, `subs`, `shl`, `and`, `or` and `orh`, with and without a constant, a result into `r0`, and shifts by
 * `r5`, which passes `31`. Its branches take both ways as the values change: `bc` and `bnc` from the low slot into the
 * high slot of a later pair, `bte` and `btne` with a register and with a constant, from both slots. It stores and loads
 * its count, which calls the handlers, and overwrites the instruction at `kTranslatedPatchedOffset`, which adds to
 * `r11`, with a load into `r12`. Once `r5` reaches the limit in `r6` it empties the instruction cache with ITI, raises
 * the limit by three and starts again; at `r5` equal to `r13` it takes the instruction trap.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> TranslatedProgram(Memory &memory, bool translated) {
  /// The `r5` at which the program takes the instruction trap: `39`, a limit `r6` reaches in steps of three, after many rounds have run as blocks.
  constexpr std::uint32_t kTrapCount = 39;
  /// The displacement `-4` as `ld.l` encodes it, which reaches the count the round stored before advancing `r4`.
  constexpr std::uint16_t kPreviousWord = 0xfffc;
  /// The value `r20` starts from: `0x9e3779b9`, whose bits make the sums carry in some rounds and not in others.
  constexpr std::uint32_t kSeed = 0x9e3779b9U;
  /// The value `r22` starts from: `0x12345678`.
  constexpr std::uint32_t kSecondSeed = 0x12345678U;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 33> program{
      AddImmediate(1, 5, 5),                                           // 0x00
      Integer(kOpcodeSubtractSigned, 5, 6, 0),                         // 0x04, only CC
      Integer(kOpcodeShiftLeft, 5, 20, 21),                            // 0x08, by r5, past 31
      Integer(kOpcodeAddUnsigned, 21, 20, 20),                         // 0x0c, CC is the carry
      BranchIfCondition(2),                                            // 0x10, to the high slot at 0x1c
      Integer(kOpcodeOr, 20, 22, 22),                                  // 0x14
      Integer(kOpcodeSubtractUnsigned, 20, 22, 24),                    // 0x18
      IntegerConstant(kOpcodeAnd, 0x10, 20, 23),                       // 0x1c, CC where the bit is clear
      BranchIfNoCondition(2),                                          // 0x20, to the high slot at 0x2c
      OrHigh(0x1234, 24, 24),                                          // 0x24
      IntegerConstant(kOpcodeSubtractUnsigned, 7, 25, 26),             // 0x28
      IntegerConstant(kOpcodeSubtractSigned, 0xfffb, 24, 25),          // 0x2c, the constant -5
      AddImmediate(0xffff, 26, 27),                                    // 0x30, the constant -1
      Integer(kOpcodeAnd, 27, 20, 28),                                 // 0x34
      OrImmediate(0x5a5a, 28, 29),                                     // 0x38
      IntegerConstant(kOpcodeShiftLeft, 3, 29, 30),                    // 0x3c
      StoreLong(5, 4),                                                 // 0x40
      LoadLong(0, 4, 10),                                              // 0x44
      AddImmediate(4, 4, 4),                                           // 0x48
      IntegerConstant(kOpcodeAnd, 3, 5, 14),                           // 0x4c
      BranchIfNotEqualConstant(1, 14, 2),                              // 0x50, to 0x5c
      AddImmediate(1, 11, 11),                                         // 0x54, kTranslatedPatchedOffset
      BranchIfEqualConstant(2, 14, 1),                                 // 0x58, to 0x60
      StoreLong(7, 8),                                                 // 0x5c, overwrites the instruction at 0x54
      BranchIfNotEqual(5, 6, -25),                                     // 0x60, to 0x00
      kNoOperation,                                                    // 0x64
      StoreControl(9, static_cast<std::uint32_t>(Control::Dirbase)),   // 0x68
      BranchIfEqual(5, 13, 4),                                         // 0x6c, to 0x80
      AddImmediate(3, 6, 6),                                           // 0x70
      Branch(-30),                                                     // 0x74, to 0x00
      kNoOperation,                                                    // 0x78, the delay slot
      kNoOperation,                                                    // 0x7c
      kIllegalInstruction,                                             // 0x80
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(4, kRamData);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, 3);
  core->WriteInteger(7, LoadLongAt(kPreviousWord, 4, 12));
  core->WriteInteger(8, kRamCode + kTranslatedPatchedOffset);
  core->WriteInteger(9, kDirbaseInvalidate);
  core->WriteInteger(11, 0);
  core->WriteInteger(12, 0);
  core->WriteInteger(13, kTrapCount);
  core->WriteInteger(20, kSeed);
  core->WriteInteger(22, kSecondSeed);
  return core;
}

/**
 * @brief Whether two snapshots, each taken after the same step, are alike: both absent, or both there with the same
 *        fault, integer and floating-point registers, writers of the floating-point registers and history of cycles.
 */
bool SameSnapshot(const std::optional<I860Snapshot> &reference, const std::optional<I860Snapshot> &translated) {
  if (reference.has_value() != translated.has_value()) {
    return false;
  }
  if (!reference.has_value()) {
    return true;
  }
  bool same = reference->fault == translated->fault && reference->fir == translated->fir && reference->psr == translated->psr &&
              reference->cycle == translated->cycle && reference->registers == translated->registers &&
              reference->float_registers == translated->float_registers;
  for (std::size_t index = 0; index < reference->float_writes.size(); ++index) {
    const auto &one = reference->float_writes.at(index);
    const auto &other = translated->float_writes.at(index);
    same = same && one.address == other.address && one.cycle == other.cycle;
  }
  for (std::size_t index = 0; index < kI860PairHistory; ++index) {
    const auto &one = reference->pairs.at(index);
    const auto &other = translated->pairs.at(index);
    same = same && one.address == other.address && one.low == other.low && one.high == other.high;
  }
  return same;
}

/**
 * @brief Checks that translated blocks leave the core and its memory as the decoded pairs do, after every batch of
 *        1, 7, 16 and 64 cycles, with plain RAM in place and without, and with one interrupt between blocks.
 */
void TestTranslatedBlocks() {
  /// How many cycles each run executes: `4000`, enough for many rounds as blocks, several ITIs, the trap and the interrupt.
  constexpr int kCycles = 4000;
  /// The cycle in whose batch the interrupt line is high, the one batch where it is: `1500`, after blocks have run.
  constexpr int kInterruptCycle = 1500;
  for (const bool plain : {false, true}) {
    for (const int batch : {1, 7, 16, 64}) {
      Memory reference_memory;
      Memory translated_memory;
      reference_memory.plain = plain;
      translated_memory.plain = plain;
      const auto reference = TranslatedProgram(reference_memory, false);
      const auto translated = TranslatedProgram(translated_memory, true);
      reference->WriteControl(Control::Psr, kPsrInterruptMode);
      translated->WriteControl(Control::Psr, kPsrInterruptMode);
      bool same = true;
      int failed_at = -1;
      for (int number = 0; number * batch < kCycles && same; ++number) {
        const bool interrupt = number == kInterruptCycle / batch;
        reference->SetExternalInterrupt(interrupt);
        translated->SetExternalInterrupt(interrupt);
        reference->RunCycles(batch);
        translated->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *translated, translated_memory) && reference->Fingerprint() == translated->Fingerprint() &&
               SameSnapshot(reference->TakeSnapshot(), translated->TakeSnapshot());
        if (!same) {
          failed_at = number * batch;
        }
      }
      const std::string where = std::string(plain ? "with plain RAM in place, " : "with every access a call, ") + "in batches of " + std::to_string(batch) +
                                (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      const std::string alike = "translated blocks leave the core and the memory as the decoded pairs do, " + where;
      Check(same, kName, alike.c_str());
      const std::string ran = "blocks were translated and ran the overwritten instruction until ITI, the new one after it, and the trap, " + where;
      Check(translated->TranslatedBlocks() > 0 && reference->TranslatedBlocks() == 0 && translated->ReadInteger(11) > 0 && translated->ReadInteger(12) > 0 &&
                translated->Faults().counts != I860Faults{}.counts,
            kName, ran.c_str());
    }
  }
}

/// The bytes after which the instruction cache's entries repeat: `4096`, its 512 entries of one pair each, so code
/// this far apart fills the same entry.
constexpr std::uint32_t kInstructionCacheBytes = 4096;
/// The address of the code `RefilledProgram()` runs to refill the entries of its loop: `kRamCode` plus two caches.
constexpr std::uint32_t kAliasCode = kRamCode + (2 * kInstructionCacheBytes);
/// The offset in the loop of `RefilledProgram()` of the instruction it overwrites: `0x08`, the second entry it fills.
constexpr std::uint32_t kRefilledOffset = 0x08;

/**
 * @brief Builds the program `TestTranslatedBlocksAfterRefill()` runs and a core to run it, with translated blocks or
 *        without.
 *
 * The reset vector branches to `kRamCode`, where a loop counts in `r5` and adds to `r11` at `kRefilledOffset` until
 * `r5` equals the limit in `r6`, often enough for the loop to run as a block. It then overwrites that instruction with
 * one that adds to `r12`, which the cache keeps from the fetch, and branches to `kAliasCode`, whose pairs fill the
 * loop's entries anew. From its second pair on it is a loop of its own that counts in `r13` as often, so it runs as a
 * block too, which begins at another entry than the first loop's block and covers entries of it. Back in the loop, which
 * runs from then on as `r5` passes the limit, the fetch finds the new instruction, so only a block dropped on the refill
 * or on the translation over its entries adds to `r12` as the interpreter does.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> RefilledProgram(Memory &memory, bool translated) {
  /// The rounds of the loop before the refill: `20`, more than `kTranslateAfterCycles`.
  constexpr std::uint32_t kRoundsBeforeRefill = 20;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 9> loop{
      AddImmediate(1, 5, 5),           // 0x00
      kNoOperation,                    // 0x04
      AddImmediate(1, 11, 11),         // 0x08, kRefilledOffset
      kNoOperation,                    // 0x0c
      BranchIfNotEqual(5, 6, -5),      // 0x10, to 0x00
      kNoOperation,                    // 0x14
      StoreLong(7, 8),                 // 0x18, overwrites the instruction at 0x08 after its fetch
      BranchIndirect(3),               // 0x1c, to kAliasCode
      kNoOperation,                    // 0x20, the delay slot
  };
  for (std::size_t index = 0; index < loop.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), loop.at(index));
  }
  const std::array<std::uint32_t, 8> alias{
      kNoOperation,                    // 0x00
      kNoOperation,                    // 0x04
      AddImmediate(1, 13, 13),         // 0x08
      kNoOperation,                    // 0x0c
      BranchIfNotEqual(13, 14, -3),    // 0x10, to 0x08
      kNoOperation,                    // 0x14
      BranchIndirect(2),               // 0x18, back to kRamCode
      kNoOperation,                    // 0x1c, the delay slot
  };
  for (std::size_t index = 0; index < alias.size(); ++index) {
    PutRamInstruction(memory, kAliasCode + static_cast<std::uint32_t>(index * 4), alias.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(3, kAliasCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, kRoundsBeforeRefill);
  core->WriteInteger(13, 0);
  core->WriteInteger(14, kRoundsBeforeRefill);
  core->WriteInteger(7, AddImmediate(1, 12, 12));
  core->WriteInteger(8, kRamCode + kRefilledOffset);
  core->WriteInteger(11, 0);
  core->WriteInteger(12, 0);
  return core;
}

/**
 * @brief Checks that a refill of an instruction cache entry a block covers drops the block, so the loop runs the new
 *        instruction as the decoded pairs do, after every batch of 1, 7 and 32 cycles.
 */
void TestTranslatedBlocksAfterRefill() {
  /// How many cycles each run executes: `600`, the rounds before the refill and many after it.
  constexpr int kCycles = 600;
  for (const int batch : {1, 7, 32}) {
    Memory reference_memory;
    Memory translated_memory;
    const auto reference = RefilledProgram(reference_memory, false);
    const auto translated = RefilledProgram(translated_memory, true);
    bool same = true;
    for (int number = 0; number * batch < kCycles && same; ++number) {
      reference->RunCycles(batch);
      translated->RunCycles(batch);
      same = SameRun(*reference, reference_memory, *translated, translated_memory);
    }
    const std::string where = "in batches of " + std::to_string(batch);
    Check(same && translated->ReadInteger(12) > 0 && translated->TranslatedBlocks() > 1, kName,
          ("a block is dropped when the entries it covers are filled anew, and the loop runs the new instruction, " + where).c_str());
  }
}

/// The address of the loop of `ThreeLoopsProgram()` whose entries nothing fills anew: `kRamCode` plus `0x800`, the
/// instruction cache's entries from 256 on, apart from the entries the other two loops share.
constexpr std::uint32_t kKeptLoopCode = kRamCode + 0x800;
/// The bytes of a loop of `ThreeLoopsProgram()` before its exit: `0x10`.
constexpr std::uint32_t kLoopBytes = 0x10;
/// How many times `ThreeLoopsProgram()` runs its three loops: `4`, fewer than `kTranslateAfterCycles`, so no block begins
/// in the code after a loop; a loop's block grows into it at the next visit (`TestCutBlockGrows()`).
constexpr std::uint32_t kLoopVisits = 4;
/// How many visits `TestSharedEntriesKeepBlocks()` compares with `kLoopVisits`: `7`, still fewer than
/// `kTranslateAfterCycles`, so only the loops and the spin after the last visit become blocks.
constexpr std::uint32_t kMoreLoopVisits = 7;

/**
 * @brief Builds the program `TestRefillDropsOnlyCoveringBlocks()` runs and a core to run it, with translated blocks or
 *        without.
 *
 * Three loops each count to a limit, often enough to run as a block, raise the limit for their next visit and go on to
 * the next loop: the one at `kKeptLoopCode`, then the one at `kRamCode`, then the one at `kAliasCode`, which counts the
 * visits in `r9` and goes back to the first until there have been `kLoopVisits`, and then spins. The loops at `kRamCode`
 * and `kAliasCode` fill the same instruction cache entries, so each visit of one refills the entries the other's blocks
 * cover, while nothing refills the entries of the loop at `kKeptLoopCode`.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> ThreeLoopsProgram(Memory &memory, bool translated) {
  /// The rounds of each loop at each visit: `20`, more than `kTranslateAfterCycles`.
  constexpr std::uint16_t kRounds = 20;
  memory.Instruction(kResetPc, BranchIndirect(4));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const auto put = [&memory](std::uint32_t address, const auto &words) {
    for (std::size_t index = 0; index < words.size(); ++index) {
      PutRamInstruction(memory, address + static_cast<std::uint32_t>(index * 4), words.at(index));
    }
  };
  // Counts in `counter` to `limit`, raises the limit and branches to the address in `next`.
  const auto loop = [](std::uint32_t counter, std::uint32_t limit, std::uint32_t next) {
    return std::array<std::uint32_t, 6>{
        AddImmediate(1, counter, counter),      // 0x00
        kNoOperation,                           // 0x04
        BranchIfNotEqual(counter, limit, -3),   // 0x08, to 0x00
        AddImmediate(kRounds, limit, limit),    // 0x0c
        BranchIndirect(next),                   // 0x10
        kNoOperation,                           // 0x14, the delay slot
    };
  };
  put(kKeptLoopCode, loop(7, 8, 2));
  put(kRamCode, loop(5, 6, 3));
  const std::array<std::uint32_t, 9> alias{
      AddImmediate(1, 12, 12),           // 0x00
      kNoOperation,                      // 0x04
      BranchIfNotEqual(12, 13, -3),      // 0x08, to 0x00
      AddImmediate(kRounds, 13, 13),     // 0x0c
      AddImmediate(1, 9, 9),             // 0x10, one more visit
      kNoOperation,                      // 0x14
      BranchIfEqual(9, 10, -1),          // 0x18, spins after the last visit
      BranchIndirect(4),                 // 0x1c, to kKeptLoopCode
      kNoOperation,                      // 0x20, the delay slot
  };
  put(kAliasCode, alias);
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(3, kAliasCode);
  core->WriteInteger(4, kKeptLoopCode);
  for (const std::uint32_t counter_register : {5U, 7U, 9U, 12U}) {
    core->WriteInteger(counter_register, 0);
  }
  for (const std::uint32_t limit_register : {6U, 8U, 13U}) {
    core->WriteInteger(limit_register, kRounds);
  }
  core->WriteInteger(10, kLoopVisits);
  return core;
}

/**
 * @brief Checks that a refill of instruction cache entries drops only the blocks that cover them: the loop whose entries
 *        nothing refills is translated at its first visit and only once more, as its block grows past the loop at the
 *        second (`TestCutBlockGrows()`), while the two loops that refill each other's
 *        entries run as the decoded pairs do, after every batch of 1, 7 and 32 cycles.
 */
void TestRefillDropsOnlyCoveringBlocks() {
  /// How many cycles each run executes: `2000`, every visit of the three loops and the spin after them.
  constexpr int kCycles = 2000;
  for (const int batch : {1, 7, 32}) {
    Memory reference_memory;
    Memory translated_memory;
    const auto reference = ThreeLoopsProgram(reference_memory, false);
    const auto translated = ThreeLoopsProgram(translated_memory, true);
    bool same = true;
    bool left_kept_loop = false;
    std::uint64_t translated_first = 0;
    std::uint64_t translated_again = 0;
    for (int number = 0; number * batch < kCycles && same; ++number) {
      const std::uint32_t pc = translated->Pc();
      const std::uint64_t blocks = translated->TranslatedBlocks();
      reference->RunCycles(batch);
      translated->RunCycles(batch);
      same = SameRun(*reference, reference_memory, *translated, translated_memory);
      // With one cycle a call, a block translated in the call begins at the PC it began at.
      const bool in_kept_loop = pc >= kKeptLoopCode && pc < kKeptLoopCode + kLoopBytes;
      left_kept_loop = left_kept_loop || (pc >= kRamCode && pc < kRamCode + kLoopBytes);
      if (batch == 1 && in_kept_loop) {
        (left_kept_loop ? translated_again : translated_first) += translated->TranslatedBlocks() - blocks;
      }
    }
    const std::string where = "in batches of " + std::to_string(batch);
    Check(same && translated->ReadInteger(9) == kLoopVisits && translated->TranslatedBlocks() > 0, kName,
          ("loops that refill each other's instruction cache entries run as the decoded pairs do, " + where).c_str());
    if (batch == 1) {
      // Each block of the loop, cut short before the code after the loop at its first visit, grows once at its second.
      Check(left_kept_loop && translated_first > 0 && translated_again <= translated_first, kName,
            ("a refill drops only the blocks that cover the entry, so the blocks of a loop elsewhere are translated once and grow once: " +
             std::to_string(translated_first) + " translated, " + std::to_string(translated_again) + " again")
                .c_str());
    }
  }
}

/**
 * @brief Checks that the blocks of code at addresses that share instruction cache entries live side by side: the loops
 *        of `ThreeLoopsProgram()` run as the decoded pairs do, and the visits from `kLoopVisits` to `kMoreLoopVisits`
 *        translate fewer blocks than there are of them, after every batch of 1, 7 and 32 cycles. Where a visit of one
 *        loop cost the other its blocks, each visit would translate both loops again. A block may still be added where a
 *        block leaves itself before an entry the other loop holds, once a cycle has begun there often enough.
 */
void TestSharedEntriesKeepBlocks() {
  /// How many cycles each run executes: `8000`, every one of `kMoreLoopVisits` visits and the spin after them.
  constexpr int kCycles = 8000;
  for (const int batch : {1, 7, 32}) {
    const std::array<std::uint32_t, 2> visits{kLoopVisits, kMoreLoopVisits};
    std::array<std::uint64_t, 2> blocks{};
    bool same = true;
    for (std::size_t run = 0; run < visits.size(); ++run) {
      Memory reference_memory;
      Memory translated_memory;
      const auto reference = ThreeLoopsProgram(reference_memory, false);
      const auto translated = ThreeLoopsProgram(translated_memory, true);
      reference->WriteInteger(10, visits.at(run));
      translated->WriteInteger(10, visits.at(run));
      for (int number = 0; number * batch < kCycles && same; ++number) {
        reference->RunCycles(batch);
        translated->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *translated, translated_memory);
      }
      same = same && translated->ReadInteger(9) == visits.at(run);
      blocks.at(run) = translated->TranslatedBlocks();
    }
    const std::string where = "in batches of " + std::to_string(batch) + ": " + std::to_string(blocks.at(0)) + " and " + std::to_string(blocks.at(1)) + " translated";
    Check(same && blocks.at(0) > 0 && blocks.at(1) - blocks.at(0) < kMoreLoopVisits - kLoopVisits, kName,
          ("the blocks of loops that share instruction cache entries live side by side, so the further visits translate fewer blocks than there are visits, " +
           where)
              .c_str());
  }
}

/**
 * @brief Builds the program `TestRefillBackToEarlierPair()` runs and a core to run it, with translated blocks or
 *        without.
 *
 * The reset vector branches to `kRamCode`, where each round counts in `r5` up to the limit in `r6` through a loop of
 * three pairs, the second of which adds to `r11`, raises the limit by twelve, counts the round in `r9` and empties the
 * instruction cache with ITI before it branches back. The loop runs as a block from its first round on. After the
 * second round the program overwrites both instructions of the loop's first pair's high slot and second pair's low
 * slot, the latter with one that adds to `r12`, so the refill of the first pair drops the block while the second's
 * entry is filled without a block that covers it. After the third round it writes the instruction that adds to `r11`
 * back, so a refill brings again the pair the second entry held in the second round, while a block translated in the
 * third round holds the one that adds to `r12`.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> PatchedBackProgram(Memory &memory, bool translated) {
  /// The limit of the first round: `9`, more than `kTranslateAfterCycles`, so the loop's block is translated in it.
  constexpr std::uint32_t kFirstLimit = 9;
  /// The round after which the program overwrites the loop: `2`.
  constexpr std::uint32_t kPatchRound = 2;
  /// The round after which it writes the first instruction back: `3`.
  constexpr std::uint32_t kPatchBackRound = 3;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 21> program{
      AddImmediate(1, 5, 5),                                           // 0x00
      kNoOperation,                                                    // 0x04, overwritten after the second round
      AddImmediate(1, 11, 11),                                         // 0x08, overwritten after the second round, written back after the third
      kNoOperation,                                                    // 0x0c
      BranchIfNotEqual(5, 6, -5),                                      // 0x10, to 0x00
      kNoOperation,                                                    // 0x14
      AddImmediate(12, 6, 6),                                          // 0x18
      AddImmediate(1, 9, 9),                                           // 0x1c, one more round
      OrImmediate(kDirbaseInvalidate, 0, 14),                          // 0x20, ITI anew, as st.c clears it in r14
      BranchIfEqual(9, 15, 4),                                         // 0x24, to the stores at 0x38
      BranchIfEqual(9, 16, 7),                                         // 0x28, to the store at 0x48
      StoreControl(14, static_cast<std::uint32_t>(Control::Dirbase)),  // 0x2c, ITI
      Branch(-13),                                                     // 0x30, to 0x00
      kNoOperation,                                                    // 0x34, the delay slot
      StoreLong(17, 18),                                               // 0x38, overwrites the instruction at 0x04
      StoreLong(19, 20),                                               // 0x3c, overwrites the instruction at 0x08
      Branch(-6),                                                      // 0x40, to 0x2c
      kNoOperation,                                                    // 0x44, the delay slot
      StoreLong(21, 20),                                               // 0x48, writes the instruction at 0x08 back
      Branch(-9),                                                      // 0x4c, to 0x2c
      kNoOperation,                                                    // 0x50, the delay slot
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, kFirstLimit);
  core->WriteInteger(9, 0);
  core->WriteInteger(11, 0);
  core->WriteInteger(12, 0);
  core->WriteInteger(15, kPatchRound);
  core->WriteInteger(16, kPatchBackRound);
  core->WriteInteger(17, OrImmediate(0, 0, 0));
  core->WriteInteger(18, kRamCode + 0x04);
  core->WriteInteger(19, AddImmediate(1, 12, 12));
  core->WriteInteger(20, kRamCode + 0x08);
  core->WriteInteger(21, AddImmediate(1, 11, 11));
  return core;
}

/**
 * @brief Checks that a refill with a pair the entry held before drops a block translated from the pair in between:
 *        the rounds of `PatchedBackProgram()` run as the decoded pairs do after every batch of 1, 7 and 32 cycles,
 *        with plain RAM in place and without, the third round adding to `r12` and the rounds after it to `r11` again.
 */
void TestRefillBackToEarlierPair() {
  /// How many cycles each run executes: `1500`, the four rounds and more.
  constexpr int kCycles = 1500;
  /// The rounds the program has run at least by the end: `5`, past the round that writes the instruction back.
  constexpr std::uint32_t kLeastRounds = 5;
  for (const bool plain : {false, true}) {
    for (const int batch : {1, 7, 32}) {
      Memory reference_memory;
      Memory translated_memory;
      reference_memory.plain = plain;
      translated_memory.plain = plain;
      const auto reference = PatchedBackProgram(reference_memory, false);
      const auto translated = PatchedBackProgram(translated_memory, true);
      bool same = true;
      int failed_at = -1;
      for (int number = 0; number * batch < kCycles && same; ++number) {
        reference->RunCycles(batch);
        translated->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *translated, translated_memory);
        if (!same) {
          failed_at = number * batch;
        }
      }
      const std::string where = std::string(plain ? "with plain RAM in place, " : "with every access a call, ") + "in batches of " + std::to_string(batch) +
                                (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      Check(same && translated->ReadInteger(9) >= kLeastRounds && translated->ReadInteger(12) > 0 && translated->TranslatedBlocks() > 1, kName,
            ("a refill with a pair the entry held before drops a block of the pair in between, " + where).c_str());
    }
  }
}

/// How many rounds of `CutLoopProgram()` `TestCutBlockGrows()` runs: `5`, fewer than `kTranslateAfterCycles`, so no
/// block begins after the loop unless the loop's block grows.
constexpr std::uint32_t kCutLoopRounds = 5;

/**
 * @brief Builds the program `TestCutBlockGrows()` runs and a core to run it, with translated blocks or without.
 *
 * The reset vector branches to `kRamCode`, where each round counts in `r5` up to the limit in `r6` through a loop of one
 * pair, then raises the limit by twelve, counts the round in `r9` and branches back. The loop's block is translated in
 * the first round, before the pairs after the loop were ever fetched, so it ends where they begin.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> CutLoopProgram(Memory &memory, bool translated) {
  /// The limit of the first round: `9`, more than `kTranslateAfterCycles`, so the loop's block is translated in it.
  constexpr std::uint32_t kFirstLimit = 9;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 8> program{
      AddImmediate(1, 5, 5),           // 0x00
      BranchIfNotEqual(5, 6, -2),      // 0x04, to 0x00
      AddImmediate(12, 6, 6),          // 0x08
      AddImmediate(1, 9, 9),           // 0x0c, one more round
      kNoOperation,                    // 0x10
      kNoOperation,                    // 0x14
      Branch(-7),                      // 0x18, to 0x00
      kNoOperation,                    // 0x1c, the delay slot
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, kFirstLimit);
  core->WriteInteger(9, 0);
  return core;
}

/**
 * @brief Checks that a block cut short before a pair the cache did not hold grows once the cache holds it: the rounds
 *        of `CutLoopProgram()` run as the decoded pairs do after every batch of 1, 7 and 32 cycles, and the loop's block
 *        is translated twice, in the first round and again, past the loop, in the second. A block that kept ending at
 *        the loop would leave the pairs after it to the interpreter in every round.
 */
void TestCutBlockGrows() {
  for (const int batch : {1, 7, 32}) {
    Memory reference_memory;
    Memory translated_memory;
    const auto reference = CutLoopProgram(reference_memory, false);
    const auto translated = CutLoopProgram(translated_memory, true);
    bool same = true;
    while (same && reference->ReadInteger(9) < kCutLoopRounds) {
      reference->RunCycles(batch);
      translated->RunCycles(batch);
      same = SameRun(*reference, reference_memory, *translated, translated_memory);
    }
    const std::string where = "in batches of " + std::to_string(batch) + ": " + std::to_string(translated->TranslatedBlocks()) + " translated";
    Check(same && translated->TranslatedBlocks() == 2, kName, ("a block cut short before a pair the cache did not hold grows once it holds it, " + where).c_str());
  }
}

/// The offset in the program of `ItiRoundsProgram()` of the instruction it overwrites once: `0x14`, after its loop.
constexpr std::uint32_t kItiPatchedOffset = 0x14;
/// How many rounds `ItiRoundsProgram()` runs before it overwrites that instruction: `5`.
constexpr std::uint32_t kRoundsBeforePatch = 5;
/// How many rounds of `ItiRoundsProgram()` `TestBlocksKeptAcrossIti()` runs at least: `12`, each with an ITI.
constexpr std::uint32_t kItiRounds = 12;

/**
 * @brief Builds the program `TestBlocksKeptAcrossIti()` runs and a core to run it, with translated blocks or without.
 *
 * The reset vector branches to `kRamCode`, where each round counts in `r5` up to the limit in `r6`, often enough for
 * the loop to run as a block, adds to `r11` at `kItiPatchedOffset`, raises the limit by twelve, counts the round in `r9`
 * and, from the second round on, empties the instruction cache with ITI before it branches back. The loop's block is
 * translated in the second round and reaches past the loop to the ITI, so after each ITI it covers entries the loop has
 * fetched again and entries after the loop it has not. The loop leaves by a branch into a pair's high slot, past the
 * cycle of that pair's low slot, so the block reaches that entry in a cycle after one in the entry before. After
 * `kRoundsBeforePatch` rounds it overwrites the instruction at `kItiPatchedOffset` with one that adds to `r12`, which
 * the refill after that round's ITI brings.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param translated Whether plain pairs run as translated blocks (`NdI860::UseTranslation()`).
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> ItiRoundsProgram(Memory &memory, bool translated) {
  /// The limit of the first round: `5`, fewer than `kTranslateAfterCycles`, so the loop's block is translated in the
  /// second round, while the cache still holds every pair the first round fetched.
  constexpr std::uint32_t kFirstLimit = 5;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 17> program{
      AddImmediate(1, 5, 5),                                           // 0x00
      kNoOperation,                                                    // 0x04
      BranchIfEqual(5, 6, 2),                                          // 0x08, out of the loop to the high slot at 0x14
      BranchIfEqual(0, 0, -4),                                         // 0x0c, to 0x00
      BranchIfEqual(0, 0, 0),                                          // 0x10, never run, a cycle of its own before 0x14
      AddImmediate(1, 11, 11),                                         // 0x14, kItiPatchedOffset
      AddImmediate(12, 6, 6),                                          // 0x18
      AddImmediate(1, 9, 9),                                           // 0x1c, one more round
      OrImmediate(kDirbaseInvalidate, 0, 14),                          // 0x20, ITI anew, as st.c clears it in r14
      BranchIfEqual(9, 10, 4),                                         // 0x24, to the store at 0x38
      BranchIfEqual(9, 15, 1),                                         // 0x28, past ITI to 0x30 in the first round
      StoreControl(14, static_cast<std::uint32_t>(Control::Dirbase)),  // 0x2c, ITI
      Branch(-13),                                                     // 0x30, to 0x00
      kNoOperation,                                                    // 0x34, the delay slot
      StoreLong(7, 8),                                                 // 0x38, overwrites the instruction at 0x14
      Branch(-6),                                                      // 0x3c, to 0x28
      kNoOperation,                                                    // 0x40, the delay slot
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseTranslation(translated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, kFirstLimit);
  core->WriteInteger(7, AddImmediate(1, 12, 12));
  core->WriteInteger(8, kRamCode + kItiPatchedOffset);
  core->WriteInteger(9, 0);
  core->WriteInteger(10, kRoundsBeforePatch);
  core->WriteInteger(11, 0);
  core->WriteInteger(12, 0);
  core->WriteInteger(15, 1);
  return core;
}

/**
 * @brief Checks that blocks outlive ITI: the rounds of `ItiRoundsProgram()` run as the decoded pairs do after every
 *        batch of 1, 7 and 32 cycles, with plain RAM in place and without, so a block leaves itself before each entry
 *        the cache does not hold again yet and the interpreter fetches it, and the refill with the overwritten
 *        instruction drops its block. Fewer blocks are translated than there are rounds, each of which empties the
 *        cache, so a refill with the words a block was translated from keeps it.
 */
void TestBlocksKeptAcrossIti() {
  /// How many cycles each run executes: `3000`, more than `kItiRounds` rounds.
  constexpr int kCycles = 3000;
  for (const bool plain : {false, true}) {
    for (const int batch : {1, 7, 32}) {
      Memory reference_memory;
      Memory translated_memory;
      reference_memory.plain = plain;
      translated_memory.plain = plain;
      const auto reference = ItiRoundsProgram(reference_memory, false);
      const auto translated = ItiRoundsProgram(translated_memory, true);
      bool same = true;
      int failed_at = -1;
      for (int number = 0; number * batch < kCycles && same; ++number) {
        reference->RunCycles(batch);
        translated->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *translated, translated_memory) && reference->Fingerprint() == translated->Fingerprint() &&
               SameSnapshot(reference->TakeSnapshot(), translated->TakeSnapshot());
        if (!same) {
          failed_at = number * batch;
        }
      }
      const std::string where = std::string(plain ? "with plain RAM in place, " : "with every access a call, ") + "in batches of " + std::to_string(batch) +
                                (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      Check(same && translated->ReadInteger(9) >= kItiRounds && translated->ReadInteger(12) > 0, kName,
            ("blocks run across ITI as the decoded pairs do, and the overwritten instruction after its refill, " + where).c_str());
      Check(translated->TranslatedBlocks() > 0 && translated->TranslatedBlocks() < kItiRounds, kName,
            ("a refill with the words a block was translated from keeps the block, so fewer blocks are translated than rounds empty the cache, " + where +
             ": " + std::to_string(translated->TranslatedBlocks()) + " translated")
                .c_str());
    }
  }
}

/**
 * @brief Checks that `NdI860::RunBatches()` runs batches as `RunCycles()` runs them one at a time, going on after a
 *        batch with an effect, with translated blocks that cross such a batch end and with the decoded pairs alone, for
 *        calls of 1, 3 and 8 batches of the runner's cycles (`kRunnerBatchCycles`).
 *
 * `TranslatedProgram()` stores in every round, so a call of it goes on after each batch. `RefilledProgram()` counts in
 * a loop without an effect, so a call of it stops after the first batch, except around its one store and refill.
 */
void TestBatchesInOneCall() {
  /// How many cycles each run executes: `4000`, as in `TestTranslatedBlocks()`.
  constexpr int kCycles = 4000;
  /// The cycles of a batch: the runner's, `kRunnerBatchCycles`.
  constexpr int kBatchCycles = prvsly::dimension::kRunnerBatchCycles;
  /// A program and its core, as `TranslatedProgram()` and `RefilledProgram()` build them.
  using Program = std::unique_ptr<NdI860> (*)(Memory &, bool);
  const std::array<std::pair<Program, const char *>, 2> programs{{
      {&TranslatedProgram, "the program that stores in every round"},
      {&RefilledProgram, "the loop without an effect"},
  }};
  for (const auto &[program, name] : programs) {
   for (const bool translated : {false, true}) {
    for (const int batches : {1, 3, 8}) {
      Memory reference_memory;
      Memory batched_memory;
      const auto reference = program(reference_memory, false);
      const auto batched = program(batched_memory, translated);
      bool same = true;
      bool went_on = false;
      bool stopped = false;
      int failed_at = -1;
      for (int cycles = 0; cycles < kCycles && same;) {
        // The rule the runner's default `RunBatches()` follows, one batch at a call.
        int reference_ran = 0;
        std::uint64_t last_start = 0;
        for (;;) {
          last_start = reference->Effects();
          reference->RunCycles(kBatchCycles);
          ++reference_ran;
          if (reference_ran == batches || reference->Effects() == last_start) {
            break;
          }
        }
        const int ran = batched->RunBatches(batches, kBatchCycles);
        went_on = went_on || ran > 1;
        stopped = stopped || (ran < batches);
        same = ran == reference_ran && batched->LastBatchEffects() == last_start && batched->Effects() == reference->Effects() &&
               SameRun(*reference, reference_memory, *batched, batched_memory) && reference->Fingerprint() == batched->Fingerprint();
        if (!same) {
          failed_at = cycles;
        }
        cycles += ran * kBatchCycles;
      }
      const std::string where = std::string(name) + (translated ? " with translated blocks, " : " with the decoded pairs, ") + "in calls of " +
                                std::to_string(batches) + " batches" + (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      Check(same, kName, ("batches in one call run as batch by batch, " + where).c_str());
      if (batches > 1) {
        const bool stores = program == &TranslatedProgram;
        Check((stores ? went_on : stopped) && (!translated || batched->TranslatedBlocks() > 0), kName,
              ((stores ? "a call goes on after a batch with an effect, " : "a call stops after a batch without an effect, ") + where).c_str());
      }
    }
   }
  }
}

/** @brief The way a core of `TestFloatingPairs()` runs its plain and dual pairs. */
enum class PairPath {
  kGeneral,     ///< Every pair the general way, fetched and decoded each cycle: `NdI860::UseDecodedPairs()` off.
  kDecoded,     ///< Plain and dual pairs from their decoded form, without translated blocks: `NdI860::UseTranslation()` off.
  kTranslated,  ///< Plain pairs as translated blocks where they are hot outside the dual-instruction mode, the others from their decoded form.
};

/**
 * @brief Builds the program `TestFloatingPairs()` runs and a core to run it on one of the three paths.
 *
 * The trap vector clears PSR, counts the trap in `r25` and branches to `kRamCode`, so an interrupt that PSR.IM lets in
 * starts the round again with PSR.IM clear. Each round counts in `r5` and makes a single from its low three bits in
 * `f8`. It compares `f8` with `f6` by `pfgt`, which sets CC for the `bc` after it, and runs `fadd`, `fadd.sd`, `faddp`,
 * `fix` and `fmlow` without their D bit. It then writes PSR three ways, with PSR.KNF set in odd rounds:
 *
 * - `st.c` in the high slot, followed by a pair whose low `fadd` PSR.KNF skips.
 * - `st.c` in the low slot with an `fadd` in the high slot, a pair that is never plain.
 * - `st.c` with a `btne` back to the `fadd` of the pair before, three times, which ends a block with a taken branch into
 *   it. This `st.c` also sets PSR.IM in the rounds where bit 1 of `r5` is set.
 *
 * Last, it clears PSR and runs in the dual-instruction mode, each pair a `d.fadd`, `d.pfgt` or `d.fnop` beside a core
 * instruction: a `bc` that the `d.pfgt` beside it decides, a `btne` loop of three rounds, and a `br` whose delay slot
 * is a pair. Three `fadd` without their D bit leave the mode, and a `br` goes back. Each round counts in `r28`.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param path The way the core runs its plain and dual pairs.
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> FloatingProgram(Memory &memory, PairPath path) {
  /// The single `2.5` in `f6`, which `f8` passes in some rounds and not in others.
  constexpr std::uint32_t kComparedSingle = 0x40200000U;
  /// The PSR register as `st.c` encodes it.
  constexpr auto kPsr = static_cast<std::uint32_t>(Control::Psr);
  memory.Instruction(kResetPc, StoreControl(0, kPsr));
  memory.Instruction(kResetPc + 4, AddImmediate(1, 25, 25));
  memory.Instruction(kResetPc + 8, BranchIndirect(2));
  memory.Instruction(kResetPc + 12, kNoOperation);
  const std::array<std::uint32_t, 58> program{
      AddImmediate(1, 5, 5),                                 // 0x00
      IntegerConstant(kOpcodeAnd, 7, 5, 14),                 // 0x04
      IntegerConstant(kOpcodeShiftLeft, 20, 14, 22),         // 0x08
      OrHigh(0x4000, 22, 22),                                // 0x0c, a single from 2.0 to 3.75
      IntegerToFloat(22, 8),                                 // 0x10
      AddImmediate(3, 0, 21),                                // 0x14, the rounds of the loop at 0x68
      CompareGreater(8, 6, 0),                               // 0x18, CC where f8 is above 2.5
      kNoOperation,                                          // 0x1c
      BranchIfCondition(2),                                  // 0x20, to the high slot at 0x2c
      FloatingAdd(8, 12, 12),                                // 0x24
      AddImmediate(1, 23, 23),                               // 0x28
      AddToDouble(8, 6, 16),                                 // 0x2c
      AddPixels(8, 12, 14),                                  // 0x30
      Fix(12, 18, false, false, false),                      // 0x34
      MultiplyLow(16, 14, 20),                               // 0x38
      kNoOperation,                                          // 0x3c
      IntegerConstant(kOpcodeAnd, 1, 5, 24),                 // 0x40
      IntegerConstant(kOpcodeShiftLeft, 15, 24, 24),         // 0x44, PSR.KNF in odd rounds
      IntegerConstant(kOpcodeAnd, 2, 5, 26),                 // 0x48
      IntegerConstant(kOpcodeShiftLeft, 3, 26, 26),          // 0x4c, PSR.IM where bit 1 is set
      Or(24, 26, 16),                                        // 0x50
      StoreControl(24, kPsr),                                // 0x54, in the high slot
      FloatingAdd(8, 12, 12),                                // 0x58, skipped under PSR.KNF
      AddImmediate(1, 27, 27),                               // 0x5c
      StoreControl(24, kPsr),                                // 0x60, in the low slot
      FloatingAdd(6, 12, 12),                                // 0x64, in the same pair
      FloatingAdd(6, 20, 20),                                // 0x68
      AddImmediate(0xffff, 21, 21),                          // 0x6c
      StoreControl(16, kPsr),                                // 0x70
      BranchIfNotEqual(21, 0, -4),                           // 0x74, to 0x68
      StoreControl(0, kPsr),                                 // 0x78, PSR.IM clear before the dual-instruction mode
      AddImmediate(3, 0, 30),                                // 0x7c, the rounds of the loop at 0xa0
      AddImmediate(1, 28, 28),                               // 0x80, a plain pair a block may begin at
      kNoOperation,                                          // 0x84
      Dual(FloatingAdd(8, 12, 12)),                          // 0x88, asks for the dual-instruction mode
      AddImmediate(1, 28, 28),                               // 0x8c
      Dual(CompareGreater(8, 6, 0)),                         // 0x90, CC where f8 is above 2.5
      BranchIfCondition(2),                                  // 0x94, to 0xa0
      Dual(FloatingAdd(6, 12, 12)),                          // 0x98
      AddImmediate(0x10, 28, 28),                            // 0x9c
      Dual(FloatingAdd(6, 20, 20)),                          // 0xa0
      AddImmediate(0xffff, 30, 30),                          // 0xa4
      kDualFloatingNop,                                      // 0xa8
      BranchIfNotEqual(30, 0, -4),                           // 0xac, to 0xa0
      kDualFloatingNop,                                      // 0xb0
      Branch(4),                                             // 0xb4, to 0xc8, its delay slot the pair at 0xb8
      Dual(FloatingAdd(8, 12, 12)),                          // 0xb8
      AddImmediate(1, 28, 28),                               // 0xbc
      FloatingAdd(6, 12, 12),                                // 0xc0, never runs
      AddImmediate(0x100, 28, 28),                           // 0xc4, never runs
      FloatingAdd(8, 20, 20),                                // 0xc8, leaves the dual-instruction mode
      kNoOperation,                                          // 0xcc
      kFloatingAdd,                                          // 0xd0
      kNoOperation,                                          // 0xd4
      kFloatingAdd,                                          // 0xd8
      kNoOperation,                                          // 0xdc
      Branch(-57),                                           // 0xe0, to 0x00
      kNoOperation,                                          // 0xe4, the delay slot
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseDecodedPairs(path != PairPath::kGeneral);
  core->UseTranslation(path == PairPath::kTranslated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(25, 0);
  core->WriteFloat32Bits(6, kComparedSingle);
  return core;
}

/** @brief Whether two cores hold the same bits in every floating-point register, `f0` to `f31`. */
bool SameFloats(const NdI860 &reference, const NdI860 &other) {
  /// How many single floating-point registers there are: `32`.
  constexpr std::size_t kFloatRegisters = 32;
  bool same = true;
  for (std::size_t index = 0; index < kFloatRegisters; ++index) {
    same = same && reference.ReadFloat32Bits(index) == other.ReadFloat32Bits(index);
  }
  return same;
}

/**
 * @brief Checks that floating-point pairs with their D bit and without run from their decoded form and as translated
 *        blocks as the general way runs them, in and out of the dual-instruction mode, with PSR.KNF and PSR.IM set by the last cycle of a block, after every batch of 1, 7,
 *        16 and 64 cycles, with the interrupt line high through a window of cycles.
 */
void TestFloatingPairs() {
  /// How many cycles each run executes: `6000`, many rounds as blocks before, in and after the window.
  constexpr int kCycles = 6000;
  /// The first cycle whose batch has the interrupt line high: `2000`.
  constexpr int kInterruptFrom = 2000;
  /// The first cycle after the window whose batch has it low again: `4000`.
  constexpr int kInterruptUntil = 4000;
  /// The rounds a run passes at the least, so that PSR.KNF and PSR.IM were set in some and clear in others: `8`.
  constexpr std::uint32_t kLeastRounds = 8;
  for (const PairPath path : {PairPath::kDecoded, PairPath::kTranslated}) {
    for (const int batch : {1, 7, 16, 64}) {
      Memory reference_memory;
      Memory other_memory;
      const auto reference = FloatingProgram(reference_memory, PairPath::kGeneral);
      const auto other = FloatingProgram(other_memory, path);
      bool same = true;
      int failed_at = -1;
      for (int number = 0; number * batch < kCycles && same; ++number) {
        const bool interrupt = number * batch >= kInterruptFrom && number * batch < kInterruptUntil;
        reference->SetExternalInterrupt(interrupt);
        other->SetExternalInterrupt(interrupt);
        reference->RunCycles(batch);
        other->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *other, other_memory) && SameFloats(*reference, *other) &&
               reference->Fingerprint() == other->Fingerprint() && SameSnapshot(reference->TakeSnapshot(), other->TakeSnapshot());
        if (!same) {
          failed_at = number * batch;
        }
      }
      const bool translated = path == PairPath::kTranslated;
      const std::string where = std::string(translated ? "as translated blocks, " : "from their decoded form, ") + "in batches of " + std::to_string(batch) +
                                (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      Check(same, kName, ("floating-point pairs run as the general way runs them, " + where).c_str());
      Check(other->ReadInteger(25) > 1 && other->ReadInteger(5) > kLeastRounds && other->ReadInteger(28) > kLeastRounds && (!translated || other->TranslatedBlocks() > 0), kName,
            ("the program passed its rounds, took the interrupt and, as blocks, was translated, " + where).c_str());
    }
  }
}

/** @brief The bit of `fiadd`'s extended opcode that makes it `fisub`: `0x4`. */
constexpr std::uint32_t kIntegerSubtractBit = 0x4U;
/** @brief The source and result precision bits of a floating-point instruction, both set for `.dd`: `0x180`. */
constexpr std::uint32_t kDoublePrecisionBits = 0x180U;
/** @brief The P bit of a floating-point instruction, which makes it the pipelined form: `0x400`. */
constexpr std::uint32_t kPipelinedBit = 0x400U;

/**
 * @brief Encodes `fiadd` or `fisub` in `.ss` or `.dd`, scalar or pipelined: `[p]fi{add,sub}.{ss,dd} fsrc1,fsrc2,fdest`.
 * @param subtract Whether it is `fisub`, which subtracts `fsrc2` from `fsrc1`.
 * @param wide Whether it is `.dd`, on 64-bit register pairs.
 * @param pipelined Whether it is the pipelined form, through the graphics pipeline.
 * @param source1 `fsrc1`.
 * @param source2 `fsrc2`.
 * @param destination `fdest`.
 * @return The instruction word.
 */
constexpr std::uint32_t FloatInteger(bool subtract, bool wide, bool pipelined, std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return 0x48000049U | (subtract ? kIntegerSubtractBit : 0U) | (wide ? kDoublePrecisionBits : 0U) | (pipelined ? kPipelinedBit : 0U) | (source1 << 11) |
         (source2 << 21) | (destination << 16);
}

/**
 * @brief Builds the program `TestFloatingIntegerArithmetic()` runs and a core to run it on one of the three paths.
 *
 * The trap vector branches to `kRamCode`. Each round counts in `r5`, makes four words that change from round to round,
 * the last with the high half of a double NaN, and moves them into `f4` to `f7` with `ixfr`. It then runs `fiadd` and
 * `fisub` in every form: `.ss` and `.dd`, scalar and pipelined, each source order, results into `f0` and `f1`, a
 * pipelined `.ss` after a `.dd` and the other way round, so the graphics pipeline hands on results of both precisions,
 * and `.dd` and pipelined forms on odd registers. After `r6` rounds it raises `r6` and takes the instruction trap.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param path The way the core runs its plain pairs.
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> FloatingIntegerProgram(Memory &memory, PairPath path) {
  /// The value `r20` starts from: `0x9e3779b9`, whose sums carry in some rounds and not in others.
  constexpr std::uint32_t kSeed = 0x9e3779b9U;
  /// The high half of a double quiet NaN, which `orh` puts above the count in `r23`: `0x7ff8`.
  constexpr std::uint16_t kNanHigh = 0x7ff8;
  /// The rounds before the first trap, and the rounds `r6` rises by after each: `20`.
  constexpr std::uint32_t kRounds = 20;
  memory.Instruction(kResetPc, BranchIndirect(2));
  memory.Instruction(kResetPc + 4, kNoOperation);
  const std::array<std::uint32_t, 34> program{
      AddImmediate(1, 5, 5),                                        // 0x00
      IntegerConstant(kOpcodeShiftLeft, 7, 20, 21),                 // 0x04
      Integer(kOpcodeAddUnsigned, 21, 20, 20),                      // 0x08
      Integer(kOpcodeAddUnsigned, 5, 20, 20),                       // 0x0c
      Integer(kOpcodeSubtractUnsigned, 20, 22, 22),                 // 0x10
      OrHigh(kNanHigh, 5, 23),                                      // 0x14
      IntegerToFloat(20, 4),                                        // 0x18
      IntegerToFloat(21, 5),                                        // 0x1c
      IntegerToFloat(22, 6),                                        // 0x20
      IntegerToFloat(23, 7),                                        // 0x24
      FloatInteger(false, false, false, 4, 5, 8),                   // 0x28, fiadd.ss
      FloatInteger(true, false, false, 5, 4, 9),                    // 0x2c, fisub.ss, the other order
      FloatInteger(false, true, false, 4, 6, 10),                   // 0x30, fiadd.dd
      FloatInteger(true, true, false, 6, 4, 12),                    // 0x34, fisub.dd, the NaN's bits first
      FloatInteger(false, false, true, 4, 5, 14),                   // 0x38, pfiadd.ss
      FloatInteger(false, true, true, 4, 6, 16),                    // 0x3c, pfiadd.dd, a single out
      FloatInteger(true, false, true, 5, 6, 18),                    // 0x40, pfisub.ss, a double out
      FloatInteger(true, true, true, 6, 10, 20),                    // 0x44, pfisub.dd, a single out
      FloatInteger(false, false, false, 4, 5, 0),                   // 0x48, into f0
      FloatInteger(true, false, false, 4, 5, 1),                    // 0x4c, into f1
      FloatInteger(false, true, false, 4, 6, 0),                    // 0x50, into the pair f0 and f1
      FloatInteger(false, true, true, 8, 12, 0),                    // 0x54, a double out into f0
      FloatInteger(false, false, true, 8, 9, 1),                    // 0x58, pipelined into f1
      FloatInteger(false, true, false, 5, 6, 22),                   // 0x5c, .dd on an odd register
      FloatInteger(true, false, true, 8, 9, 25),                    // 0x60, pipelined into an odd register
      FloatInteger(false, true, true, 12, 16, 26),                  // 0x64, pfiadd.dd after a .ss out
      BranchIfNotEqual(5, 6, -27),                                  // 0x68, to 0x00
      kNoOperation,                                                 // 0x6c
      AddImmediate(kRounds, 6, 6),                                  // 0x70
      kNoOperation,                                                 // 0x74
      kIllegalInstruction,                                          // 0x78
      kNoOperation,                                                 // 0x7c
      Branch(-33),                                                  // 0x80, never runs
      kNoOperation,                                                 // 0x84
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseDecodedPairs(path != PairPath::kGeneral);
  core->UseTranslation(path == PairPath::kTranslated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(5, 0);
  core->WriteInteger(6, kRounds);
  core->WriteInteger(20, kSeed);
  return core;
}

/**
 * @brief Checks that `fiadd` and `fisub` in every form run in translated blocks as the general way runs them, the
 *        registers' bits, `fsr`, the effects and the writers of each register a snapshot names, after every batch of 1,
 *        7, 16 and 64 cycles.
 */
void TestFloatingIntegerArithmetic() {
  /// How many cycles each run executes: `3000`, many rounds as blocks and several traps.
  constexpr int kCycles = 3000;
  /// The rounds a run passes at the least: `40`, past two traps.
  constexpr std::uint32_t kLeastRounds = 40;
  for (const int batch : {1, 7, 16, 64}) {
    Memory reference_memory;
    Memory translated_memory;
    const auto reference = FloatingIntegerProgram(reference_memory, PairPath::kGeneral);
    const auto translated = FloatingIntegerProgram(translated_memory, PairPath::kTranslated);
    bool same = true;
    int failed_at = -1;
    for (int number = 0; number * batch < kCycles && same; ++number) {
      reference->RunCycles(batch);
      translated->RunCycles(batch);
      same = SameRun(*reference, reference_memory, *translated, translated_memory) && SameFloats(*reference, *translated) &&
             reference->Fingerprint() == translated->Fingerprint() && SameSnapshot(reference->TakeSnapshot(), translated->TakeSnapshot());
      if (!same) {
        failed_at = number * batch;
      }
    }
    const std::string where = "in batches of " + std::to_string(batch) + (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
    Check(same, kName, ("fiadd and fisub run in translated blocks as the general way runs them, " + where).c_str());
    Check(translated->ReadInteger(5) > kLeastRounds && translated->TranslatedBlocks() > 0 && translated->Faults().counts != I860Faults{}.counts, kName,
          ("the program passed its rounds and traps as blocks, " + where).c_str());
  }
}

/** @brief Encodes `pfeq.ss fsrc1,fsrc2,fdest`, which is `pfgt.ss` with the lowest bit of its extended opcode set. */
constexpr std::uint32_t CompareEqual(std::uint32_t source1, std::uint32_t source2, std::uint32_t destination) {
  return CompareGreater(source1, source2, destination) | 1U;
}

/**
 * @brief Builds the program `TestDualPairs()` runs and a core to run it on one of the three paths.
 *
 * The trap vector clears PSR, counts the trap in `r25` and branches to `kRamCode`. Each round counts in `r5`. The first
 * `kShortRounds` go straight to the plain pairs at `0x88`, so those are translated outside the dual-instruction mode
 * as a block of plain pairs alone. Every later round makes a single from the low three bits of `r5` in `f8` as
 * `FloatingProgram()` does, and enters the mode by a `d.fadd` after plain pairs. In the mode a loop of four rounds runs
 * a `d.pfgt` beside an `addu`, which leaves PSR.CC as the compare set it, a `d.fiadd` beside a `bc` that PSR.CC decides,
 * taken to a pair's low slot, a `d.pfeq` beside a `bnc` that the condition code from before the compare decides, taken
 * to a pair's high slot, an `adds` whose handler sets PSR.CC by a sum's sign beside a `d.fnop`, a pair that asks for
 * nothing, after which a `d.fnop` takes the mode up again, and a `btne` back. In
 * every fourth round a `trap` in a pair's high slot follows, otherwise a `btne` jumps over it and an `st.c` ends the
 * block in the mode, so the plain pairs at `0x88` begin in it. Their two `fadd` without their D bit leave the mode, a
 * `bri` ends them, a `d.fnop` outside the mode asks for nothing, and a `bte` goes back.
 *
 * @param memory The memory, empty; the program is written into it.
 * @param path The way the core runs its plain and dual pairs.
 * @return The core, reset, with CS8 off and the program's registers set.
 */
std::unique_ptr<NdI860> DualProgram(Memory &memory, PairPath path) {
  /// The single `2.5` in `f6`, which `f8` passes in some rounds, equals in others and stays below in the rest.
  constexpr std::uint32_t kComparedSingle = 0x40200000U;
  /// The value `r20` starts from: `0x9e3779b9`, whose sums carry in some rounds and not in others.
  constexpr std::uint32_t kSeed = 0x9e3779b9U;
  /// The rounds that go straight to the plain pairs: `12`, more than `kTranslateAfterCycles`.
  constexpr std::uint16_t kShortRounds = 12;
  /// The PSR register as `st.c` encodes it.
  constexpr auto kPsr = static_cast<std::uint32_t>(Control::Psr);
  /// The FSR register as `st.c` encodes it.
  constexpr auto kFsr = static_cast<std::uint32_t>(Control::Fsr);
  /// The address of the `d.fnop` after the plain pairs, where their `bri` goes: `0xa0` above `kRamCode`.
  constexpr std::uint32_t kAfterPlainPairs = 0xa0;
  memory.Instruction(kResetPc, StoreControl(0, kPsr));
  memory.Instruction(kResetPc + 4, AddImmediate(1, 25, 25));
  memory.Instruction(kResetPc + 8, BranchIndirect(2));
  memory.Instruction(kResetPc + 12, kNoOperation);
  const std::array<std::uint32_t, 42> program{
      AddImmediate(1, 5, 5),                                 // 0x00
      IntegerConstant(kOpcodeSubtractSigned, kShortRounds, 5, 0),  // 0x04, CC where r5 is above kShortRounds
      BranchIfNoCondition(31),                               // 0x08, to the plain pairs at 0x88
      IntegerConstant(kOpcodeAnd, 7, 5, 14),                 // 0x0c
      IntegerConstant(kOpcodeShiftLeft, 20, 14, 22),         // 0x10
      OrHigh(0x4000, 22, 22),                                // 0x14, a single from 2.0 to 3.75
      IntegerToFloat(22, 8),                                 // 0x18
      AddImmediate(4, 0, 21),                                // 0x1c, the rounds of the loop at 0x30
      IntegerToFloat(20, 4),                                 // 0x20
      IntegerToFloat(5, 5),                                  // 0x24
      Dual(FloatingAdd(8, 12, 12)),                          // 0x28, asks for the dual-instruction mode
      AddImmediate(1, 28, 28),                               // 0x2c
      Dual(CompareGreater(8, 6, 0)),                         // 0x30, CC where f8 is above 2.5
      Integer(kOpcodeAddUnsigned, 5, 20, 20),                // 0x34, leaves CC as the compare set it
      Dual(FloatInteger(false, false, false, 4, 5, 9)),      // 0x38
      BranchIfCondition(2),                                  // 0x3c, to the low slot at 0x48
      Dual(FloatingAdd(6, 12, 12)),                          // 0x40
      AddImmediate(0x10, 28, 28),                            // 0x44
      Dual(CompareEqual(8, 6, 0)),                           // 0x48
      BranchIfNoCondition(1),                                // 0x4c, by the CC from before the compare, to the high slot at 0x54
      kDualFloatingNop,                                      // 0x50
      AddSigned(21, 20, 29),                                 // 0x54, sets CC by the sum's sign through its handler
      kNoOperation,                                          // 0x58, asks for nothing, so the mode is at its last pair
      AddImmediate(0xffff, 21, 21),                          // 0x5c
      kDualFloatingNop,                                      // 0x60
      BranchIfNotEqual(21, 0, -14),                          // 0x64, to 0x30
      kDualFloatingNop,                                      // 0x68
      IntegerConstant(kOpcodeAnd, 3, 5, 24),                 // 0x6c
      kDualFloatingNop,                                      // 0x70
      BranchIfNotEqualConstant(0, 24, 2),                    // 0x74, over the trap to 0x80
      kDualFloatingNop,                                      // 0x78
      kTrap,                                                 // 0x7c, in the high slot of a dual pair
      kDualFloatingNop,                                      // 0x80
      StoreControl(0, kFsr),                                 // 0x84, ends the block in the mode
      FloatingAdd(8, 20, 20),                                // 0x88, the plain pairs: leaves the dual-instruction mode
      AddImmediate(1, 27, 27),                               // 0x8c
      kFloatingAdd,                                          // 0x90
      BranchIndirect(3),                                     // 0x94, to 0xa0
      kNoOperation,                                          // 0x98, the delay slot
      kNoOperation,                                          // 0x9c
      kDualFloatingNop,                                      // 0xa0, outside the mode, asks for nothing
      BranchIfEqual(0, 0, -42),                              // 0xa4, to 0x00
  };
  for (std::size_t index = 0; index < program.size(); ++index) {
    PutRamInstruction(memory, kRamCode + static_cast<std::uint32_t>(index * 4), program.at(index));
  }
  auto core = std::make_unique<NdI860>(memory);
  core->UseDecodedPairs(path != PairPath::kGeneral);
  core->UseTranslation(path == PairPath::kTranslated);
  core->WriteControl(Control::Dirbase, 0);
  core->WriteInteger(2, kRamCode);
  core->WriteInteger(3, kRamCode + kAfterPlainPairs);
  core->WriteInteger(5, 0);
  core->WriteInteger(20, kSeed);
  core->WriteInteger(25, 0);
  core->WriteFloat32Bits(6, kComparedSingle);
  return core;
}

/**
 * @brief Checks that dual-instruction pairs run from their decoded form and as translated blocks as the general way
 *        runs them, cycle by cycle: the mode as it begins, holds and ends, the requests of `d.fnop` in and out of it,
 *        the condition code a compare keeps for its pair, branches to either slot, and a trap in a pair's high slot,
 *        after every batch of 1, 7, 16 and 64 cycles.
 */
void TestDualPairs() {
  /// How many cycles each run executes: `6000`, many rounds as blocks and several traps.
  constexpr int kCycles = 6000;
  /// The rounds a run passes at the least: `40`, many after the blocks are translated.
  constexpr std::uint32_t kLeastRounds = 40;
  for (const PairPath path : {PairPath::kDecoded, PairPath::kTranslated}) {
    for (const int batch : {1, 7, 16, 64}) {
      Memory reference_memory;
      Memory other_memory;
      const auto reference = DualProgram(reference_memory, PairPath::kGeneral);
      const auto other = DualProgram(other_memory, path);
      bool same = true;
      int failed_at = -1;
      for (int number = 0; number * batch < kCycles && same; ++number) {
        reference->RunCycles(batch);
        other->RunCycles(batch);
        same = SameRun(*reference, reference_memory, *other, other_memory) && SameFloats(*reference, *other) &&
               reference->Fingerprint() == other->Fingerprint() && SameSnapshot(reference->TakeSnapshot(), other->TakeSnapshot());
        if (!same) {
          failed_at = number * batch;
        }
      }
      const bool translated = path == PairPath::kTranslated;
      const std::string where = std::string(translated ? "as translated blocks, " : "from their decoded form, ") + "in batches of " + std::to_string(batch) +
                                (failed_at < 0 ? "" : ", first apart after cycle " + std::to_string(failed_at));
      Check(same, kName, ("dual-instruction pairs run as the general way runs them, " + where).c_str());
      Check(other->ReadInteger(5) > kLeastRounds && other->ReadInteger(25) > 1 && other->ReadInteger(27) > 1 && (!translated || other->TranslatedBlocks() > 0), kName,
            ("the program passed its rounds, its traps and the end of the mode, and, as blocks, was translated, " + where).c_str());
    }
  }
}

}  // namespace

int main() {
  TestInstructionCache();
  TestTranslationCache();
  TestTranslationOfStores();
  TestTranslationTraps();
  TestTranslationAgainstWalks();
  TestPlainPagesAgainstCalls();
  TestVideoPagesAgainstCalls();
  TestInPlaceAgainstCalls();
  TestPlainPages();
  TestPhysicalPagesWithoutTranslation();
  TestVideoPages();
  TestResetAndArithmetic();
  TestCycleCount();
  TestBatchedCycles();
  TestDecodedPairs();
  TestTranslatedBlocks();
  TestTranslatedBlocksAfterRefill();
  TestRefillDropsOnlyCoveringBlocks();
  TestSharedEntriesKeepBlocks();
  TestRefillBackToEarlierPair();
  TestCutBlockGrows();
  TestBlocksKeptAcrossIti();
  TestBatchesInOneCall();
  TestFloatingPairs();
  TestFloatingIntegerArithmetic();
  TestDualPairs();
  TestDualAndDelayedCall();
  TestDataEndiannessAndWidths();
  TestWideFloatingPointLayout();
  TestTrapAndDualState();
  TestConditionCodeAndKnf();
  TestFixRounding();
  TestShiftCounts();
  TestSignedSums();
  TestMultiplyLow();
  TestInterruptAndIllegalInstruction();
  TestCoreEscapes();
  TestEffects();
  TestEffectsWithoutTranslation();
  TestFaultNames();
  TestFaults();
  TestConversionExceptions();
  TestSnapshot();
  TestQuadLoadIntoZero();
  TestFloatWriters();
  TestFingerprint();
  TestRestEndToEnd();
  return prvsly::test::Finish();
}
