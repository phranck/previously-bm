/**
 * @file next_choices.hpp
 * @brief The choices a NeXT's settings offer: its seven machines, the
 *        memory each takes, the mouse's speeds and what it starts from.
 *
 * Each choice holds the words the F12 menu shows for it
 * (`interface/f12/menu_structure.cpp`) and what it is in Previous's
 * settings, in terms of its own, which `emulator/previous/machine` turns
 * into Previous's types. The memory each machine takes, and how it lies in
 * the four banks, is Previous's own dialog's (`dlgMemory.c`), so a size the
 * machine can't take can't be chosen and every one written is one Previous
 * knows.
 *
 * Pure, so `next_choices_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_CHOICES_HPP_
#define PRVSLY_CORE_NEXT_NEXT_CHOICES_HPP_

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

/** @brief A NeXT's board, as Previous tells them apart. */
enum class Model : std::uint8_t {
  Cube030,  ///< The NeXT Computer, a 68030 in the cube; the default.
  Cube040,  ///< The NeXTcube, a 68040 in the cube.
  Station,  ///< The NeXTstation, a 68040 in the slab.
};

/** @brief One of the machines Previous emulates. */
struct Machine {
  std::string_view name{};        ///< What the menu calls it; empty by default.
  Model model = Model::Cube030;   ///< Its board; the NeXT Computer's by default.
  bool turbo = false;             ///< Whether it is a Turbo; `false` by default.
  bool color = false;             ///< Whether it is a Color; `false` by default.
};

/// The seven machines, as the Config Editor names them, in the menu's order.
inline constexpr std::array<Machine, 7> kMachines{{
    {.name = "NeXT Computer", .model = Model::Cube030},
    {.name = "NeXTcube", .model = Model::Cube040},
    {.name = "NeXTcube Turbo", .model = Model::Cube040, .turbo = true},
    {.name = "NeXTstation", .model = Model::Station},
    {.name = "NeXTstation Turbo", .model = Model::Station, .turbo = true},
    {.name = "NeXTstation Color", .model = Model::Station, .color = true},
    {.name = "NeXTstation Turbo Color", .model = Model::Station, .turbo = true, .color = true},
}};

/**
 * @brief The machine Previous's settings describe.
 * @param model The board.
 * @param turbo Whether it is a Turbo.
 * @param color Whether it is a Color.
 * @return Its place in `kMachines`; none for a combination that isn't one of
 *         them, such as a Color cube.
 */
[[nodiscard]] std::optional<std::size_t> MachineOf(Model model, bool turbo, bool color);

/// The memory in one of the four banks, in megabytes, as Previous's
/// `nMemoryBankSize` has it; `0` for an empty bank.
using Banks = std::array<int, 4>;

/** @brief One of the memory sizes the menu offers. */
struct MemorySize {
  std::string_view name{};  ///< What the menu calls it, as `"32 MB"`; empty by default.
  std::string_view tick{};  ///< Its figure on the slider, as `"32"`; empty by default.
  int megabytes = 0;        ///< The size; `0` by default.
};

/// The memory sizes, smallest to largest; a machine takes the first few.
inline constexpr std::array<MemorySize, 5> kMemorySizes{{
    {.name = "8 MB", .tick = "8", .megabytes = 8},
    {.name = "16 MB", .tick = "16", .megabytes = 16},
    {.name = "32 MB", .tick = "32", .megabytes = 32},
    {.name = "64 MB", .tick = "64", .megabytes = 64},
    {.name = "128 MB", .tick = "128", .megabytes = 128},
}};

/**
 * @brief How a machine's memory lies in its banks for each size it takes,
 *        as Previous's own dialog lays it out.
 *
 * A Turbo takes all five sizes, 8 to 128 MB, in 8 and 32 MB banks; a
 * Color, and a NeXTstation, up to 32 MB; a cube up to 64 MB, in 4 and 16 MB
 * banks.
 *
 * @param machine The machine.
 * @return The banks for each size it takes, in `kMemorySizes`' order: `5`,
 *         `4` or `3` of them.
 */
[[nodiscard]] std::span<const Banks> MemoryOf(const Machine &machine);

/**
 * @brief The size banks are on a machine, where they are one it takes.
 * @param machine The machine.
 * @param banks The banks.
 * @return The size's place in `kMemorySizes`; none for banks laid out
 *         otherwise, as Previous's own dialog's Custom.
 */
[[nodiscard]] std::optional<std::size_t> MemorySizeOf(const Machine &machine, const Banks &banks);

/** @brief One of the mouse's speeds. */
struct MouseSpeed {
  std::string_view name{};  ///< What the menu calls it; empty by default.
  float scale = 1.0F;       ///< Previous's `fLinScale` for it; `1`, the real mouse, by default.
};

/// The mouse's speeds, slowest to fastest.
inline constexpr std::array<MouseSpeed, 5> kMouseSpeeds{{
    {.name = "Slowest", .scale = 0.5F},
    {.name = "Slow", .scale = 0.75F},
    {.name = "Normal", .scale = 1.0F},
    {.name = "Fast", .scale = 1.5F},
    {.name = "Fastest", .scale = 2.0F},
}};

/**
 * @brief The speed nearest to Previous's scale.
 * @param scale `fLinScale`, any.
 * @return Its place in `kMouseSpeeds`; the earlier of two as near.
 */
[[nodiscard]] std::size_t MouseSpeedOf(float scale);

/** @brief What the NeXT starts from, in the order of Previous's `BOOT_DEVICE`. */
enum class BootDevice : std::uint8_t {
  RomMonitor,  ///< Its ROM monitor, `NeXT>`; the default.
  ScsiDisk,    ///< The first SCSI disk.
  Network,     ///< The network.
  OpticalDisk, ///< The optical disk.
  FloppyDisk,  ///< The floppy disk.
};

/** @brief One of the devices the menu offers to start from. */
struct StartDevice {
  std::string_view name{};                    ///< What the menu calls it; empty by default.
  BootDevice device = BootDevice::RomMonitor; ///< The device; the ROM monitor by default.
};

/// The devices, in the menu's order, the network last.
inline constexpr std::array<StartDevice, 5> kStartDevices{{
    {.name = "ROM Monitor", .device = BootDevice::RomMonitor},
    {.name = "SCSI Disk", .device = BootDevice::ScsiDisk},
    {.name = "Optical Disk", .device = BootDevice::OpticalDisk},
    {.name = "Floppy Disk", .device = BootDevice::FloppyDisk},
    {.name = "Network", .device = BootDevice::Network},
}};

/**
 * @brief The menu's choice for a device.
 *
 * A constant expression, so a rule that compares the F12 menu's choices
 * with it needs no compiled code of this module.
 *
 * @param device The device.
 * @return Its place in `kStartDevices`.
 */
[[nodiscard]] constexpr std::size_t StartDeviceOf(BootDevice device) {
  const auto found = std::ranges::find(kStartDevices, device, &StartDevice::device);
  return static_cast<std::size_t>(found - kStartDevices.begin());
}

/// The SCSI targets the NeXT has: `7`, as Previous's `ESP_MAX_DEVS`.
inline constexpr std::size_t kScsiTargets = 7;
/// The SCSI target the NeXT starts from when it starts from the SCSI disk
/// (`BootDevice::ScsiDisk`): `0`, the first of the `kScsiTargets`. Previous
/// writes the boot command `sd` and no unit into the NeXT's NVRAM
/// (`nvram_init()` in `rtcnvram.c`), the unit `0` of `sd(0,0,0)`, and
/// Previously's own start from a disk image puts the image into this target
/// (`StartFrom()` in `emulator/previous/machine/requests.cpp`).
inline constexpr std::size_t kStartTarget = 0;
/// Its optical drives: `2`, as Previous's `MO_MAX_DRIVES`.
inline constexpr std::size_t kOpticalDrives = 2;
/// Its floppy drives the menu offers: `1`, the first of Previous's four, the
/// floppy drive of the 68040 machines.
inline constexpr std::size_t kFloppyDrives = 1;
/// Every drive the Disks panel lists: the SCSI targets, then the optical
/// drives, then the floppy drive, `10` in all.
inline constexpr std::size_t kDrives = kScsiTargets + kOpticalDrives + kFloppyDrives;
/// The first optical drive's place among the drives the Disks panel lists:
/// `7`, after the SCSI targets.
inline constexpr std::size_t kFirstOpticalDrive = kScsiTargets;
/// The floppy drive's place among them: `9`, after the optical drives.
inline constexpr std::size_t kFirstFloppyDrive = kFirstOpticalDrive + kOpticalDrives;

/** @brief What a SCSI target is, in the order of Previous's `SCSI_DEVTYPE`. */
enum class ScsiDevice : std::uint8_t {
  None,      ///< Nothing; the default.
  HardDisk,  ///< A hard disk.
  CdRom,     ///< A CD-ROM drive.
  Floppy,    ///< A SCSI floppy drive.
};

/** @brief One of the kinds the Disks panel offers a SCSI target. */
struct ScsiKind {
  std::string_view name{};                ///< What the menu calls it; empty by default.
  ScsiDevice device = ScsiDevice::None;   ///< The device; none by default.
};

/// The kinds, in the menu's order, as Previous's SCSI dialog names them, none
/// last.
inline constexpr std::array<ScsiKind, 4> kScsiKinds{{
    {.name = "Hard Disk", .device = ScsiDevice::HardDisk},
    {.name = "CD-ROM", .device = ScsiDevice::CdRom},
    {.name = "Floppy", .device = ScsiDevice::Floppy},
    {.name = "None", .device = ScsiDevice::None},
}};

/**
 * @brief The menu's choice for a SCSI target's device.
 *
 * A constant expression, as `StartDeviceOf()` is.
 *
 * @param device The device.
 * @return Its place in `kScsiKinds`.
 */
[[nodiscard]] constexpr std::size_t ScsiKindOf(ScsiDevice device) {
  const auto found = std::ranges::find(kScsiKinds, device, &ScsiKind::device);
  return static_cast<std::size_t>(found - kScsiKinds.begin());
}

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_CHOICES_HPP_
