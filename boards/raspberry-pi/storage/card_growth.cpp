/**
 * @file card_growth.cpp
 * @brief Grows the card's partition on the Pi: see `card_growth.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card_growth.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace prvsly::card {

namespace {

/// What Circle's `Seek()` and `GetSize()` answer when they fail: `(u64) -1`.
constexpr u64 kDeviceError = std::numeric_limits<u64>::max();
/// The alignment the card's devices want of a buffer: `4` bytes, a word, as Circle's `addon/fatfs/diskio.cpp` gives
/// them.
constexpr std::uintptr_t kBufferAlignment = 4;

/**
 * @brief Whether a buffer is word aligned.
 * @param data Its first byte.
 * @return Whether it is.
 */
bool Aligned(const void *data) { return reinterpret_cast<std::uintptr_t>(data) % kBufferAlignment == 0; }  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): an address's alignment is read from its number

/** @brief Circle's block device of a storage, read and written in sectors. */
class DeviceDisk final : public CardDisk {
public:
  /**
   * @brief Takes the device.
   * @param device The device, which outlives this.
   */
  explicit DeviceDisk(CDevice &device) : m_device(&device) {}

  /**
   * @brief How long the storage is.
   * @return Its sectors; `0` where Circle can't say.
   */
  [[nodiscard]] std::uint64_t Sectors() const override {
    const u64 bytes = m_device->GetSize();
    return bytes == kDeviceError ? 0 : bytes / kCardSectorBytes;
  }

  /**
   * @brief Reads whole sectors.
   * @param first The first.
   * @param bytes Where they go.
   * @return Whether all of them were read. A buffer that is not word aligned is read through one that is.
   */
  [[nodiscard]] bool Read(std::uint64_t first, std::span<std::uint8_t> bytes) override {
    if (Aligned(bytes.data())) {
      return Seek(first) && m_device->Read(bytes.data(), bytes.size()) == static_cast<int>(bytes.size());
    }
    std::vector<std::uint8_t> aligned(bytes.size());
    if (!Read(first, aligned)) {
      return false;
    }
    std::ranges::copy(aligned, bytes.begin());
    return true;
  }

  /**
   * @brief Writes whole sectors.
   * @param first The first.
   * @param bytes What to write.
   * @return Whether all of them were written. A buffer that is not word aligned is written through one that is.
   */
  [[nodiscard]] bool Write(std::uint64_t first, std::span<const std::uint8_t> bytes) override {
    if (Aligned(bytes.data())) {
      return Seek(first) && m_device->Write(bytes.data(), bytes.size()) == static_cast<int>(bytes.size());
    }
    const std::vector<std::uint8_t> aligned(bytes.begin(), bytes.end());
    return Write(first, aligned);
  }

private:
  /**
   * @brief Moves the device to a sector.
   * @param sector The sector.
   * @return Whether it moved there.
   */
  bool Seek(std::uint64_t sector) {
    const u64 offset = sector * kCardSectorBytes;
    return m_device->Seek(offset) == offset;
  }

  CDevice *m_device = nullptr;  ///< The device, set by the constructor; never null after it.
};

}  // namespace

CardGrowthReport GrowPartition(CDevice &device) {
  DeviceDisk disk(device);
  return GrowCardPartition(disk);
}

}  // namespace prvsly::card
