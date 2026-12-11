/**
 * @file next_choices.hpp
 * @brief The choices a NeXT's settings offer: its seven machines, the
 *        memory each takes, the mouse's speeds and what it starts from.
 *
 * Each choice holds the words the Control Board shows for it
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

/// The boards in the order the Machine panel shows them, each as an icon:
/// the NeXT Computer, the NeXTcube and the NeXTstation. A board's place here
/// is its value in the panel.
inline constexpr std::array<Model, 3> kModels{Model::Cube030, Model::Cube040, Model::Station};

/**
 * @brief What the Machine panel calls a board: the name of its first machine
 *        in `kMachines`, which is its Standard model.
 *
 * A constant expression, so the menu's structure holds the words and not
 * the code that finds them.
 *
 * @param model The board.
 * @return `"NeXT Computer"`, `"NeXTcube"` or `"NeXTstation"`.
 */
[[nodiscard]] constexpr std::string_view ModelNameOf(Model model) { return std::ranges::find(kMachines, model, &Machine::model)->name; }

/** @brief One of the models a board comes in, as the Machine panel offers them. */
struct Variant {
  std::string_view name{};  ///< What the menu calls it, as `"Turbo Color"`; empty by default.
  bool turbo = false;       ///< Whether it is a Turbo; `false` by default.
  bool color = false;       ///< Whether it is a Color; `false` by default.
};

/// The models, in the radio buttons' order: Standard, Turbo, Color and Turbo
/// Color. Each board comes in the first few of them (`VariantsOf()`).
inline constexpr std::array<Variant, 4> kVariants{{
    {.name = "Standard"},
    {.name = "Turbo", .turbo = true},
    {.name = "Color", .color = true},
    {.name = "Turbo Color", .turbo = true, .color = true},
}};

/**
 * @brief How many of the models a board comes in.
 * @param model The board.
 * @return The first few of `kVariants` it comes in: `1` for the NeXT
 *         Computer, `2` for the NeXTcube, `4` for the NeXTstation.
 */
[[nodiscard]] std::size_t VariantsOf(Model model);

/**
 * @brief The machine a board in one of its models is.
 * @param model The board.
 * @param variant The model's place in `kVariants`, any.
 * @return Its place in `kMachines`; none for a model the board doesn't come
 *         in, or past `kVariants`.
 */
[[nodiscard]] std::optional<std::size_t> MachineOf(Model model, std::size_t variant);

/**
 * @brief The machine a board is when it is chosen while a model is: the
 *        board in that model where it comes in it, and its Standard, which
 *        every board comes in, where it doesn't.
 * @param model The board.
 * @param variant The model chosen, its place in `kVariants`, any.
 * @return Its place in `kMachines`.
 */
[[nodiscard]] std::size_t MachineFor(Model model, std::size_t variant);

/**
 * @brief A board's place in the order the Machine panel shows them.
 * @param model The board.
 * @return Its place in `kModels`.
 */
[[nodiscard]] std::size_t ModelPlaceOf(Model model);

/**
 * @brief The model a machine is of its board.
 * @param machine The machine.
 * @return Its place in `kVariants`.
 */
[[nodiscard]] std::size_t VariantOf(const Machine &machine);

/// The clock of a NeXT that is no Turbo, in megahertz: `25`.
inline constexpr int kPlainMegahertz = 25;
/// The clock of a Turbo: `33`.
inline constexpr int kTurboMegahertz = 33;

/**
 * @brief A machine's processor's clock.
 * @param machine The machine.
 * @return `kTurboMegahertz` for a Turbo, `kPlainMegahertz` for any other.
 */
[[nodiscard]] constexpr int MegahertzOf(const Machine &machine) { return machine.turbo ? kTurboMegahertz : kPlainMegahertz; }

/**
 * @brief The processor a board has.
 * @param model The board.
 * @return `"68030"` for the NeXT Computer, `"68040"` for the NeXTcube and the
 *         NeXTstation.
 */
[[nodiscard]] constexpr std::string_view ProcessorOf(Model model) { return model == Model::Cube030 ? "68030" : "68040"; }

/// A `CpuClock::megahertz` that stands for the machine's own clock,
/// `MegahertzOf()`: `0`.
inline constexpr int kOriginalMegahertz = 0;

/// A Nitro's clock in megahertz, `40`: a Turbo at it is a Nitro, as Previous
/// maps the Nitro's cache controller for it (`memory.c`). It is the slowest
/// step of `kCpuClocks` above Original, and the admin's fastest clock
/// (`admin::kNitroMhz`).
inline constexpr int kNitroMegahertz = 40;

/** @brief One of the processor clocks the menu offers. */
struct CpuClock {
  std::string_view name{};  ///< What the menu calls it, as `"60 MHz"`; empty by default.
  std::string_view tick{};  ///< Its figure on the slider, as `"60"`; empty by default.
  /// The clock in megahertz, Previous's `nCpuFreq`; `kOriginalMegahertz`, the
  /// default, for the machine's own (`MegahertzOf()`).
  int megahertz = kOriginalMegahertz;
};

/// The clocks, slowest to fastest: the machine's own, Original, and then
/// fixed steps above every machine's own, the first a Nitro's
/// (`kNitroMegahertz`). How many of them a Pi offers depends on its ARM clock
/// (`CpuClocksFor()`).
inline constexpr std::array<CpuClock, 5> kCpuClocks{{
    {.name = "Original", .tick = "Orig"},
    {.name = "40 MHz", .tick = "40", .megahertz = kNitroMegahertz},
    {.name = "50 MHz", .tick = "50", .megahertz = 50},
    {.name = "60 MHz", .tick = "60", .megahertz = 60},
    {.name = "80 MHz", .tick = "80", .megahertz = 80},
}};

/// The clock the menu shows for a NeXT whose clock is the machine's own:
/// Original, `0`, the first of `kCpuClocks`.
inline constexpr std::size_t kOriginalCpuClock = 0;

/**
 * @brief The clock a machine runs at at one of the clocks the menu offers.
 * @param machine The machine.
 * @param clock The clock's place in `kCpuClocks`, any; one out of range is
 *        Original.
 * @return `MegahertzOf()` @p machine for Original, the step's megahertz for
 *         the others.
 */
[[nodiscard]] int MegahertzAt(const Machine &machine, std::size_t clock);

/**
 * @brief The clock the menu shows for a machine running at a clock.
 * @param machine The machine.
 * @param megahertz Previous's `nCpuFreq`, any.
 * @return `kOriginalCpuClock` where it is the machine's own clock, the place
 *         of the step in `kCpuClocks` where it is one of them; none for
 *         another clock, as the admin's 16 or 20 MHz.
 */
[[nodiscard]] std::optional<std::size_t> CpuClockOf(const Machine &machine, int megahertz);

/**
 * @brief Whether a clock is one of the fixed steps above every machine's own.
 * @param megahertz A clock in megahertz, any, as Previous's `nCpuFreq` or
 *        the admin's machine holds it.
 * @return `true` for the megahertz of every step of `kCpuClocks` but
 *         Original; `false` for every other.
 */
[[nodiscard]] bool IsCpuClockStep(std::int64_t megahertz);

/**
 * @brief How many of the clocks a Pi keeps up with, by its ARM's highest
 *        clock.
 *
 * NeXTSTEP measured at each step on a Pi 4, a Pi 5 and a Pi 500 (#723):
 * a Pi whose ARM runs to 2400 MHz keeps up with every step to 80 MHz, a Pi
 * 4 at 1800 MHz with those to 40 MHz, and one at 1500 MHz with none above
 * the machine's own.
 *
 * @param arm_megahertz The ARM's highest clock in megahertz, any; `0` where
 *        it is not known.
 * @return From `1`, Original alone, to `kCpuClocks.size()`, every step.
 */
[[nodiscard]] std::size_t CpuClocksFor(unsigned arm_megahertz);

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
 * A constant expression, so a rule that compares the Control Board's choices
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
