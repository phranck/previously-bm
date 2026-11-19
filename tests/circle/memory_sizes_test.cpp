//
// memory_sizes_test.cpp
//
// Tests of the memory Circle's CMemorySystem (lib/memory64.cpp) takes from
// the board's RAM size, in the pinned integration and with the boards'
// options: for 1, 2, 4, 8 and 16 GB the high heap is the RAM above 1 GB, at
// most the high memory region of a Raspberry Pi 5 (MEM_HIGHMEM_START to
// MEM_HIGHMEM_END), and the memory the admin reports
// (boards/raspberry-pi/admin/pi_board_source.cpp) is the low memory plus that.
//
// The memory system runs on the host without its MMU, with the stand-ins of
// tests/circle/memory_stubs/ for the heap and page allocators, the property
// tags and the machine info, which note the heaps' setup.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/bcmpropertytags.h>
#include <circle/machineinfo.h>
#include <circle/memory.h>

#include <cstdint>
#include <cstdio>
#include <string>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

/// @brief The name the checks print: `"memory sizes"`.
constexpr const char *kName = "memory sizes";

/// @brief The bytes of one megabyte as Circle counts them: `1048576`.
constexpr std::uint64_t kMegabyte = 1024U * 1024U;

/// @brief The RAM sizes of the boards in MB, from 1 to 16 GB, as Circle reads them from the revision code.
constexpr unsigned kRamMegabytes[] = {1024, 2048, 4096, 8192, 16384};

/// @brief The high memory region of a Raspberry Pi 5, in bytes: 7 GB.
constexpr std::uint64_t kHighRegionBytes = static_cast<std::uint64_t>(MEM_HIGHMEM_END) + 1 - MEM_HIGHMEM_START;

/// @brief The high heap a board with @p ram_megabytes of RAM gets: the RAM above 1 GB, at most `kHighRegionBytes`.
/// @param ram_megabytes The board's RAM in MB.
/// @return The high heap's bytes; `0` for a board with 1 GB or less.
constexpr std::uint64_t ExpectedHighBytes(unsigned ram_megabytes) {
  const std::uint64_t ram = ram_megabytes * kMegabyte;
  const std::uint64_t gigabyte = 1024 * kMegabyte;
  if (ram <= gigabyte) {
    return 0;
  }
  return ram - gigabyte < kHighRegionBytes ? ram - gigabyte : kHighRegionBytes;
}

/// @brief Sets a memory system up for a board with @p ram_megabytes of RAM and checks its high heap and its size.
/// @param ram_megabytes The board's RAM in MB.
void ChecksSizesFor(unsigned ram_megabytes) {
  g_nRamMegabytes = ram_megabytes;
  g_nHeapSetups = 0;
  CMemorySystem memory(FALSE);
  memory.SetupHighMem();

  const std::uint64_t expected = ExpectedHighBytes(ram_megabytes);
  const std::string board = std::to_string(ram_megabytes) + " MB of RAM: ";
  const THeapSetup *high = FindHeapSetup("heaphigh");
  const std::uint64_t heap = high != nullptr ? high->size : 0;
  Check(CMemorySystem::GetHighMemSize() == expected, kName, (board + "the high memory is the RAM above 1 GB").c_str());
  Check(heap == expected, kName, (board + "the high heap is that memory").c_str());
  Check(high == nullptr || high->base == MEM_HIGHMEM_START, kName, (board + "and starts at 1 GB").c_str());
  Check(memory.GetMemSize() == g_nArmMemoryBytes + expected, kName,
        (board + "the memory size is the low memory and the high memory").c_str());
  if (CMemorySystem::GetHighMemSize() != expected) {
    std::printf("  %u MB of RAM: high memory %llu MB, expected %llu MB\n", ram_megabytes,
                static_cast<unsigned long long>(CMemorySystem::GetHighMemSize() / kMegabyte),
                static_cast<unsigned long long>(expected / kMegabyte));
  }
}

}  // namespace

int main() {
  for (unsigned ram_megabytes : kRamMegabytes) {
    ChecksSizesFor(ram_megabytes);
  }
  return prvsly::test::Finish();
}
