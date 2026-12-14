/**
 * @file card_growth.cpp
 * @brief Grows the card's partition on the Pi: see `card_growth.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card_growth.hpp"

#include "core/concurrency/turn.hpp"
#include "core/storage/emmc_runtime.hpp"

#include <ff.h>
#include <diskio.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace prvsly::card {

namespace {

std::atomic_flag physical{};  ///< One turn per physical transfer.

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
      const auto turn = Turn::Take(physical);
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
      const auto turn = Turn::Take(physical);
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

  CDevice *m_device =
      nullptr; ///< The device, set by the constructor; never null after it.
};

} // namespace

CardGrowthReport GrowPartition(CDevice &device) {
  DeviceDisk disk(device);
  return GrowCardPartition(disk);
}

} // namespace prvsly::card

namespace prvsly::card {
namespace {
// FatFs locks logical volumes independently. Protect Seek and transfer
// together, including Circle's shared unaligned buffer. Never call FatFs under
// this turn.
std::optional<DeviceDisk> storage;
FATFS images{};
emmc::Region image_area{};
constexpr BYTE image_drive = 1;

bool Allocate(const emmc::Plan &plan, unsigned occupied) {
  return storage &&
         emmc::Apply(*storage, plan, occupied, emmc::medium.progress);
}
} // namespace
void OpenEmmc(CDevice &device) {
  storage.emplace(device);
  auto &runtime = emmc::medium;
  runtime.layout = emmc::Inspect(*storage);
  runtime.allocate = Allocate;
  if (runtime.layout.state == emmc::State::Ready &&
      !runtime.layout.plan.targets) {
    image_area = runtime.layout.plan.Partition();
    runtime.images = f_mount(&images, "SD2:", 1) == FR_OK;
    if (!runtime.images) {
      image_area = {};
      static_cast<void>(f_mount(nullptr, "SD2:", 0));
    }
  }
}

extern "C" {
DSTATUS __real_disk_status(BYTE);
DSTATUS __real_disk_initialize(BYTE);
DRESULT __real_disk_read(BYTE, BYTE *, LBA_t, UINT);
DRESULT __real_disk_write(BYTE, const BYTE *, LBA_t, UINT);
DRESULT __real_disk_ioctl(BYTE, BYTE, void *);
void __real_File_MakeAbsoluteName(char *);

void __wrap_File_MakeAbsoluteName(char *name) {
  if (!std::string_view{name}.starts_with("SD2:/"))
    __real_File_MakeAbsoluteName(name);
}
DSTATUS __wrap_disk_status(BYTE drive) {
  return drive == image_drive && image_area.length ? 0
                                                   : __real_disk_status(drive);
}
DSTATUS __wrap_disk_initialize(BYTE drive) {
  return drive == image_drive && image_area.length
             ? 0
             : __real_disk_initialize(drive);
}
DRESULT __wrap_disk_read(BYTE drive, BYTE *data, LBA_t sector, UINT count) {
  if (drive != image_drive || !image_area.length) {
    const auto turn = Turn::Take(physical);
    return __real_disk_read(drive, data, sector, count);
  }
  return emmc::Read(*storage, image_area, sector,
                    {data, count * kCardSectorBytes})
             ? RES_OK
             : RES_ERROR;
}
DRESULT __wrap_disk_write(BYTE drive, const BYTE *data, LBA_t sector,
                          UINT count) {
  if (drive != image_drive || !image_area.length) {
    const auto turn = Turn::Take(physical);
    return __real_disk_write(drive, data, sector, count);
  }
  if (sector < 4 && count > 2U - std::min(2U, static_cast<unsigned>(sector)))
    return RES_WRPRT;
  return emmc::Write(*storage, image_area, sector,
                     {data, count * kCardSectorBytes})
             ? RES_OK
             : RES_ERROR;
}
DRESULT __wrap_disk_ioctl(BYTE drive, BYTE cmd, void *data) {
  const auto turn = Turn::Take(physical);
  if (drive != image_drive || !image_area.length)
    return __real_disk_ioctl(drive, cmd, data);
  if (cmd == CTRL_SYNC)
    return __real_disk_ioctl(0, cmd, data);
  if (cmd != GET_SECTOR_COUNT || !data)
    return RES_PARERR;
  *static_cast<LBA_t *>(data) = image_area.length;
  return RES_OK;
}

unsigned prvsly_native_blocks(unsigned id, const char *name) {
  return emmc::Native(id, name).length;
}
bool prvsly_native_io(unsigned id, unsigned lba, unsigned blocks, BYTE *data,
                      bool write) {
  if (!storage || id >= emmc::paths.size())
    return false;
  const auto r = emmc::Native(id, emmc::paths.at(id));
  const auto bytes = blocks * kCardSectorBytes;
  return write ? emmc::Write(*storage, r, lba, {data, bytes})
               : emmc::Read(*storage, r, lba, {data, bytes});
}
}
} // namespace prvsly::card
