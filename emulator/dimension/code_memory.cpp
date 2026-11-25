/**
 * @file code_memory.cpp
 * @brief Where `CodeMemory` takes its memory on each system, and how it makes written code visible to the fetch.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/code_memory.hpp"

#if defined(__aarch64__) && defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <sys/mman.h>
#elif defined(__aarch64__) && defined(__circle__)
#include <atomic>
#endif

namespace prvsly::dimension {

#if defined(__aarch64__) && defined(__APPLE__)

CodeMemory::CodeMemory() {
  // `MAP_JIT` memory is mapped writable and executable, and `pthread_jit_write_protect_np()` lets each thread only write
  // it or only run it at a time, which is how macOS keeps W^X for JIT code.
  void *memory = mmap(nullptr, kCodeMemoryBytes, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);  // NOLINT(clang-analyzer-security.MmapWriteExec)
  // A process the hardened runtime keeps from JIT code gets `MAP_FAILED`, and then runs the interpreter.
  if (memory != MAP_FAILED) {
    m_pWords = static_cast<std::uint32_t *>(memory);
  }
}

CodeMemory::~CodeMemory() {
  if (m_pWords != nullptr) {
    munmap(m_pWords, kCodeMemoryBytes);
  }
}

void CodeMemory::BeginWriting() { pthread_jit_write_protect_np(0); }

void CodeMemory::Written(const std::uint32_t *first, std::size_t count) {
  pthread_jit_write_protect_np(1);
  // The words are in this memory and only read here; the system call takes a pointer it may write through.
  sys_icache_invalidate(const_cast<std::uint32_t *>(first), count * sizeof(std::uint32_t));  // NOLINT(cppcoreguidelines-pro-type-const-cast)
}

#elif defined(__aarch64__) && defined(__circle__)

namespace {

/// The alignment of the code memory: `64` bytes, a cache line of the Cortex-A72 and A76, so no line holds code and data.
constexpr std::size_t kCodeMemoryAlignment = 64;
/// The code memory, in a section `circle.ld` places below `_etext`, where every page is writable and executable.
alignas(kCodeMemoryAlignment) std::uint32_t g_CodeWords[kCodeMemoryBytes / sizeof(std::uint32_t)] __attribute__((section(".text.i860_translations")));  // NOLINT(cppcoreguidelines-avoid-c-arrays,cppcoreguidelines-avoid-non-const-global-variables): the linker places a plain array, and translated code changes it.
/// Whether a `CodeMemory` owns `g_CodeWords`: `false` until the first is constructed, and again once it is destroyed.
std::atomic<bool> g_CodeWordsTaken{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): it guards the one buffer above.

/// The bit of `CTR_EL0` that says the data cache need not be cleaned for the instruction fetch to see a write: `28`.
constexpr unsigned kCtrIdcBit = 28;
/// The bit of `CTR_EL0` that says the instruction cache need not be invalidated after a write: `29`.
constexpr unsigned kCtrDicBit = 29;
/// The bit at which `CTR_EL0` gives the data cache's line size, as the base-two logarithm of its words: `16`.
constexpr unsigned kCtrDataLineShift = 16;
/// The mask of a line size's logarithm in `CTR_EL0`: `0xf`.
constexpr std::uint64_t kCtrLineMask = 0xFU;
/// The bytes of a word, the unit of `CTR_EL0`'s line sizes: `4`.
constexpr std::uint64_t kCtrWordBytes = 4;

}  // namespace

CodeMemory::CodeMemory() {
  if (!g_CodeWordsTaken.exchange(true)) {
    m_pWords = &g_CodeWords[0];
  }
}

CodeMemory::~CodeMemory() {
  if (m_pWords != nullptr) {
    g_CodeWordsTaken.store(false);
  }
}

void CodeMemory::BeginWriting() {}

void CodeMemory::Written(const std::uint32_t *first, std::size_t count) {
  std::uint64_t cache_type = 0;
  asm volatile("mrs %0, ctr_el0" : "=r"(cache_type));
  const auto begin = reinterpret_cast<std::uintptr_t>(first);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): cache maintenance works on addresses.
  const std::uintptr_t end = begin + (count * sizeof(std::uint32_t));
  if (((cache_type >> kCtrIdcBit) & 1U) == 0) {
    const std::uintptr_t line = kCtrWordBytes << ((cache_type >> kCtrDataLineShift) & kCtrLineMask);
    for (std::uintptr_t address = begin & ~(line - 1); address < end; address += line) {
      asm volatile("dc cvau, %0" : : "r"(address) : "memory");
    }
  }
  asm volatile("dsb ish" : : : "memory");
  if (((cache_type >> kCtrDicBit) & 1U) == 0) {
    const std::uintptr_t line = kCtrWordBytes << (cache_type & kCtrLineMask);
    for (std::uintptr_t address = begin & ~(line - 1); address < end; address += line) {
      asm volatile("ic ivau, %0" : : "r"(address) : "memory");
    }
    asm volatile("dsb ish" : : : "memory");
  }
  asm volatile("isb" : : : "memory");
}

#else

CodeMemory::CodeMemory() = default;

CodeMemory::~CodeMemory() = default;

void CodeMemory::BeginWriting() {}

void CodeMemory::Written(const std::uint32_t * /*first*/, std::size_t /*count*/) {}

#endif

}  // namespace prvsly::dimension
