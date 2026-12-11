/**
 * @file machine_catalogue.hpp
 * @brief The machines the admin offers, and the rules that hold a machine to
 *        what Previous would run.
 *
 * A machine is not one setting. Choosing a NeXTcube Turbo means a machine
 * type, a processor, a clock, the color board, the slot the console is drawn
 * from and four memory banks, and getting one of them wrong gives a machine
 * that does not boot or is not the one asked for. The rules are Previous's
 * own, from `Configuration_SetSystemDefaults` and `Configuration_CheckMemory`
 * in its `src/configuration.c`, written down in `machine_rules.hpp`, and
 * `Settle()` is the one place that applies them: a `SettledMachine` is the
 * only kind of machine the rest of the admin writes, offers or keeps.
 *
 * Pure, so `machine_catalogue_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_CATALOGUE_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_CATALOGUE_HPP_

#include "core/next/next_choices.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief A machine type, as Previous's `MACHINETYPE` defines the three known values. */
enum class MachineType : std::int64_t {
  kNextComputer = 0,  ///< The 1988 machine, a 68030: Previous's `NEXT_CUBE030`.
  kNextCube = 1,      ///< The NeXTcube, a 68040 in the cube: Previous's `NEXT_CUBE040`.
  kNextStation = 2,   ///< The NeXTstation, a 68040 in the slab: Previous's `NEXT_STATION`.
  kUnknown = -1,      ///< External data names none of the three; display and machine rules use their existing unknown-type behavior.
};

/**
 * @brief Converts an external machine number without giving an unknown value a valid meaning.
 * @param number A number read from a configuration, JSON or a query.
 * @return The matching machine type, or `MachineType::kUnknown` for every other number.
 */
[[nodiscard]] constexpr MachineType MachineTypeFrom(std::int64_t number) {
  switch (number) {
    case static_cast<std::int64_t>(MachineType::kNextComputer):
      return MachineType::kNextComputer;
    case static_cast<std::int64_t>(MachineType::kNextCube):
      return MachineType::kNextCube;
    case static_cast<std::int64_t>(MachineType::kNextStation):
      return MachineType::kNextStation;
    default:
      return MachineType::kUnknown;
  }
}

/**
 * @brief The explicit numeric representation of a machine type for configuration and JSON output.
 * @param kind Any machine type.
 * @return Previous's `0`, `1` or `2` for a known type, `-1` for one nobody knows.
 */
[[nodiscard]] constexpr std::int64_t MachineTypeNumber(MachineType kind) {
  switch (kind) {
    case MachineType::kNextComputer:
    case MachineType::kNextCube:
    case MachineType::kNextStation:
    case MachineType::kUnknown:
      return static_cast<std::int64_t>(kind);
  }
  return static_cast<std::int64_t>(MachineType::kUnknown);
}

/// The clock Previous takes for a Nitro, in megahertz: `next::kNitroMegahertz`,
/// `40`. The admin offers it to a turbo board only, and a turbo board at it is
/// a Nitro, as the file has no setting for a Nitro besides. A machine without
/// one keeps it where the Control Board chose it (`Settle()`), and is no Nitro.
inline constexpr std::int64_t kNitroMhz = next::kNitroMegahertz;
/// What a machine without a turbo board runs at where nothing else was
/// chosen, in megahertz: `next::kPlainMegahertz`, `25`.
inline constexpr std::int64_t kPlainMhz = next::kPlainMegahertz;
/// What a machine with a turbo board runs at where nothing else was chosen,
/// in megahertz: `next::kTurboMegahertz`, `33`.
inline constexpr std::int64_t kTurboMhz = next::kTurboMegahertz;
/// The clocks a machine can run at, slowest first, in megahertz, from the CPU
/// clock group of Previous's `src/gui-sdl/dlgAdvanced.c`: `16`, `20`, `25`
/// and `33` for every machine, and `kNitroMhz` last, for a turbo board only.
inline constexpr std::array<std::int64_t, 5> kClocks{16, 20, kPlainMhz, kTurboMhz, kNitroMhz};
/// How many of `kClocks` a machine without a turbo board is offered: `4`.
inline constexpr std::size_t kClocksWithoutTurbo = 4;

/**
 * @brief What the DSP is: a 56001 with or without its bootstrap ROM, or none.
 *
 * The difference between the two chips is the second argument of
 * `dsp_core_start` in Previous's `src/dsp/dsp_core.c`. Neither loads a file,
 * so all three suit any machine.
 */
enum class Dsp : std::uint8_t {
  kNone,     ///< No DSP: `"none"`, Previous's `nDSPType` `0`.
  kPlain,    ///< The chip without its ROM: `"plain"`, `nDSPType` `2`; what a machine has where nothing else was chosen.
  kWithRom,  ///< The chip with its bootstrap ROM: `"with-rom"`, `nDSPType` `1`.
};

/// The three DSPs in the order the editor offers them: none, plain, with its ROM.
inline constexpr std::array<Dsp, 3> kDsps{Dsp::kNone, Dsp::kPlain, Dsp::kWithRom};

/**
 * @brief The name a DSP crosses the wire and the saved file by.
 * @param dsp Any of the three.
 * @return `"none"`, `"plain"` or `"with-rom"`.
 */
[[nodiscard]] std::string_view DspName(Dsp dsp);

/**
 * @brief The DSP of a name.
 * @param name Any text.
 * @return The DSP `DspName()` calls so, or `std::nullopt` for any other text,
 *         which `Settle()` turns into `Dsp::kPlain`.
 */
[[nodiscard]] std::optional<Dsp> DspNamed(std::string_view name);

/// The DSP's memory without the expansion, in kilobytes: `24`, the 1988
/// machine's.
inline constexpr std::int64_t kDspMemoryPlain = 24;
/// The DSP's memory with the expansion, in kilobytes: `96`, every later
/// machine's.
inline constexpr std::int64_t kDspMemoryExpanded = 96;
/// The two memories a DSP can have, smaller first.
inline constexpr std::array<std::int64_t, 2> kDspMemories{kDspMemoryPlain, kDspMemoryExpanded};

/** @brief Which of the two ethernet sockets NeXT built is in use. */
enum class Socket : std::uint8_t {
  kThinWire,     ///< The coaxial socket every machine has: `"thin-wire"`; the one used where nothing else was chosen.
  kTwistedPair,  ///< The twisted pair socket the 68040 machines brought: `"twisted-pair"`.
};

/// The two sockets in the order the editor offers them: thin wire, twisted pair.
inline constexpr std::array<Socket, 2> kSockets{Socket::kThinWire, Socket::kTwistedPair};

/**
 * @brief The name a socket crosses the wire and the saved file by.
 * @param socket Either socket.
 * @return `"thin-wire"` or `"twisted-pair"`.
 */
[[nodiscard]] std::string_view SocketName(Socket socket);

/**
 * @brief The socket of a name.
 * @param name Any text.
 * @return The socket `SocketName()` calls so, or `std::nullopt` for any other
 *         text, which `Settle()` turns into `Socket::kThinWire`.
 */
[[nodiscard]] std::optional<Socket> SocketNamed(std::string_view name);

/// How many NeXTdimension boards a cube holds: `3`, in slots `2`, `4` and `6`.
inline constexpr std::size_t kDimensionBoards = 3;
/// What one NeXTdimension board's memory can total, smallest first, in
/// megabytes: `4`, `16`, `32` and `64`. `0` is no board at all.
inline constexpr std::array<std::int64_t, 4> kDimensionMemory{4, 16, 32, 64};
/// The memory of the catalogue's one NeXTdimension board, in megabytes: `32`.
inline constexpr std::int64_t kOneBoardMemory = 32;
/// Where the console is drawn when no NeXTdimension board is seated: `0`, the
/// machine's own screen. Any other slot is a board's.
inline constexpr std::int64_t kConsoleOnTheMachine = 0;

/// How many memory banks a machine holds: `4`.
inline constexpr std::size_t kBanks = 4;
/// How many banks a NeXTstation without a turbo board and without color
/// reaches: `2`. The other two are not there on that board.
inline constexpr std::size_t kStationPlainBanks = 2;
/// The bank a machine boots from: `0`, the first.
inline constexpr std::size_t kFirstBank = 0;
/// The least the first bank holds for a machine to boot, in megabytes: `4`, as
/// Previous's memory dialog says on its face.
inline constexpr std::int64_t kBootableBankMb = 4;
/// What one bank of a machine with a turbo board takes, in megabytes, empty
/// first: `0`, `2`, `8` and `32`.
inline constexpr std::array<std::int64_t, 4> kTurboBankSizes{0, 2, 8, 32};
/// What one bank of a machine with the color board takes: `0`, `2` and `8`.
inline constexpr std::array<std::int64_t, 3> kColourBankSizes{0, 2, 8};
/// What one bank of any other machine takes: `0`, `1`, `4` and `16`.
inline constexpr std::array<std::int64_t, 4> kPlainBankSizes{0, 1, 4, 16};

/// The four memory banks in megabytes, in the order they sit in; `0` is an
/// empty bank.
using Banks = std::array<std::int64_t, kBanks>;

/// How much memory each NeXTdimension board has, in megabytes, in slot order;
/// `0` is a slot with no board in it.
using Dimensions = std::array<std::int64_t, kDimensionBoards>;

/// A cube with no NeXTdimension board in any slot.
inline constexpr Dimensions kNoBoards{0, 0, 0};
/// A cube with one board of `kOneBoardMemory` in the first slot.
inline constexpr Dimensions kOneBoard{kOneBoardMemory, 0, 0};

/**
 * @brief A machine as somebody put it together, which may hold a choice
 *        Previous would not run.
 *
 * The defaults are what Previous starts every machine from, or what NeXT
 * fitted as standard: a NeXTcube at `kPlainMhz` with no memory, no board, the
 * plain DSP with the expansion, a floppy drive, the network on thin wire, no
 * optical drive and no printer.
 */
struct Machine {
  MachineType kind = MachineType::kNextCube;  ///< Previous's `nMachineType` converted by `MachineTypeFrom()`; `MachineType::kNextCube` by default.
  bool turbo = false;                         ///< Whether a turbo board is seated; `false` by default.
  std::int64_t mhz = kPlainMhz;               ///< The clock in megahertz, any number, `0` for none chosen; `kPlainMhz` by default.
  bool colour = false;                        ///< Whether the color board is seated; `false` by default.
  Dimensions dimensions = kNoBoards;          ///< Each NeXTdimension board's memory in megabytes, any numbers; `kNoBoards` by default.
  Banks banks{};                              ///< Each memory bank in megabytes, any numbers; all `0` by default.
  std::optional<Dsp> dsp = Dsp::kPlain;       ///< The DSP, or `std::nullopt` where none of the three was named; `Dsp::kPlain` by default.
  std::int64_t dsp_memory = kDspMemoryExpanded;  ///< The DSP's memory in kilobytes, any number; `kDspMemoryExpanded` by default.
  bool floppy = true;                         ///< Whether it has a floppy drive; `true` by default.
  bool optical = false;                       ///< Whether it has a magneto-optical drive; `false` by default.
  bool ethernet = true;                       ///< Whether it is on the network; `true` by default.
  std::optional<Socket> socket = Socket::kThinWire;  ///< The ethernet socket, or `std::nullopt` where neither was named; `Socket::kThinWire` by default.
  bool printer = false;                       ///< Whether the printer port is in use; `false` by default.

  /**
   * @brief Whether two machines are the same in every field.
   * @param other The other machine.
   * @return `true` if every field is equal.
   */
  bool operator==(const Machine &other) const = default;
};

class SettledMachine;

/**
 * @brief The machine Previous would run, given what somebody put together.
 *
 * Previous never refuses a configuration; it corrects one, in its own dialog
 * (`Configuration_SetSystemDefaults`) and at every start
 * (`Configuration_Apply`). This applies both. The turbo board comes off the
 * 1988 machine and color off a cube; a clock the machine is not offered
 * becomes `DefaultClock()`, unless it is a step of the Control Board's CPU clock
 * (`next::IsCpuClockStep()`), 40 MHz without a turbo board included; a NeXTdimension comes off a station and a board's
 * memory becomes the largest of `kDimensionMemory` that is no bigger, or no
 * board; each bank is rounded up to a size it takes and capped at the largest,
 * the first never empty; a DSP or a socket nobody named becomes the plain DSP
 * or thin wire, a DSP memory not in `kDspMemories` becomes
 * `DefaultDspMemory()`; a drive the machine never had goes, and the 1988
 * machine loses the twisted pair socket. Everything else stays as it is, so
 * a machine settled once is settled again unchanged.
 *
 * @param machine Any machine.
 * @return The machine Previous would run.
 */
[[nodiscard]] SettledMachine Settle(const Machine &machine);

/**
 * @brief A machine held to Previous's rules: only `Settle()` makes one.
 *
 * Whatever writes `previous.cfg`, offers choices or keeps a configuration
 * takes this type, so none of them can be handed a machine Previous would
 * correct underneath it.
 */
class SettledMachine {
public:
  /**
   * @brief The machine.
   * @return Its fields, as `Settle()` left them.
   */
  [[nodiscard]] const Machine &Get() const { return m_Machine; }

  /**
   * @brief Whether two settled machines are the same in every field.
   * @param other The other machine.
   * @return `true` if every field is equal.
   */
  bool operator==(const SettledMachine &other) const = default;

private:
  /**
   * @brief Holds a machine `Settle()` has settled.
   * @param machine The settled fields.
   */
  explicit SettledMachine(const Machine &machine) : m_Machine(machine) {}

  friend SettledMachine Settle(const Machine &machine);

  Machine m_Machine{};  ///< The settled fields; set by `Settle()` alone.
};

/**
 * @brief The four banks of a row of sizes however long it is.
 * @param sizes The sizes in megabytes, in bank order: a shorter row is read
 *        as empty banks after it, and a longer one is cut, which is what a
 *        hand-written entry can hold.
 * @return The first `kBanks` sizes, `0` for each one the row lacks.
 */
[[nodiscard]] Banks BanksFrom(std::span<const std::int64_t> sizes);

/**
 * @brief The three NeXTdimension boards of a row of sizes however long it is.
 * @param sizes Each board's memory in megabytes, in slot order: a shorter row
 *        is read as empty slots after it, and a longer one is cut.
 * @return The first `kDimensionBoards` sizes, `0` for each one the row lacks.
 */
[[nodiscard]] Dimensions DimensionsFrom(std::span<const std::int64_t> sizes);

/** @brief One of the machines the admin offers, which cannot be changed. */
struct CatalogueMachine {
  std::string_view identifier{};  ///< What a request names it by, such as `"nextcube-turbo"`; empty by default.
  std::string_view name{};        ///< What a person reads, such as `"NeXTcube Turbo"`; empty by default.
  Machine machine{};              ///< The machine, already settled; the default `Machine` by default.
};

/// How many machines the catalogue holds: `11`.
inline constexpr std::size_t kCatalogueSize = 11;

/**
 * @brief Every machine that can be chosen, in the order they were built.
 *
 * Banks and clocks are data rather than a rule: a turbo takes 32 MB modules,
 * an early station was sold with two banks filled, and the two Nitros are the
 * machines NeXT clocked at `kNitroMhz`. The 1988 machine is the one whose DSP
 * has no expansion, and the one NeXT sold with the optical drive and no
 * floppy.
 */
inline constexpr std::array<CatalogueMachine, kCatalogueSize> kCatalogue{{
    {.identifier = "next-computer",
     .name = "NeXT Computer",
     .machine = {.kind = MachineType::kNextComputer, .banks = {16, 16, 16, 16}, .dsp_memory = kDspMemoryPlain, .floppy = false, .optical = true}},
    {.identifier = "nextcube", .name = "NeXTcube", .machine = {.kind = MachineType::kNextCube, .banks = {16, 16, 16, 16}}},
    {.identifier = "nextcube-dimension",
     .name = "NeXTcube with NeXTdimension",
     .machine = {.kind = MachineType::kNextCube, .dimensions = kOneBoard, .banks = {16, 16, 16, 16}}},
    {.identifier = "nextcube-turbo",
     .name = "NeXTcube Turbo",
     .machine = {.kind = MachineType::kNextCube, .turbo = true, .mhz = kTurboMhz, .banks = {32, 32, 32, 32}}},
    {.identifier = "nextcube-turbo-dimension",
     .name = "NeXTcube Turbo with NeXTdimension",
     .machine = {.kind = MachineType::kNextCube, .turbo = true, .mhz = kTurboMhz, .dimensions = kOneBoard, .banks = {32, 32, 32, 32}}},
    {.identifier = "nextcube-turbo-nitro",
     .name = "NeXTcube Turbo Nitro",
     .machine = {.kind = MachineType::kNextCube, .turbo = true, .mhz = kNitroMhz, .banks = {32, 32, 32, 32}}},
    {.identifier = "nextstation", .name = "NeXTstation", .machine = {.kind = MachineType::kNextStation, .banks = {16, 16, 0, 0}}},
    {.identifier = "nextstation-color",
     .name = "NeXTstation Color",
     .machine = {.kind = MachineType::kNextStation, .colour = true, .banks = {8, 8, 8, 8}}},
    {.identifier = "nextstation-turbo",
     .name = "NeXTstation Turbo",
     .machine = {.kind = MachineType::kNextStation, .turbo = true, .mhz = kTurboMhz, .banks = {32, 32, 32, 32}}},
    {.identifier = "nextstation-turbo-color",
     .name = "NeXTstation Turbo Color",
     .machine = {.kind = MachineType::kNextStation, .turbo = true, .mhz = kTurboMhz, .colour = true, .banks = {32, 32, 32, 32}}},
    {.identifier = "nextstation-turbo-color-nitro",
     .name = "NeXTstation Turbo Color Nitro",
     .machine = {.kind = MachineType::kNextStation, .turbo = true, .mhz = kNitroMhz, .colour = true, .banks = {32, 32, 32, 32}}},
}};

/**
 * @brief The catalogue's machine of an identifier.
 * @param identifier What a request named; any text.
 * @return The machine, or `nullptr` where none is called so, which is no
 *         error here: the caller says what to answer.
 */
[[nodiscard]] const CatalogueMachine *FindMachine(std::string_view identifier);

/**
 * @brief A text as a whole number, as Python's `int()` reads one.
 * @param text Any text: `kPythonBlanks` around it, a `+` or `-` before decimal digits;
 *        `std::nullopt` for no text at all.
 * @return The number, or `std::nullopt` for no text, any other text, and a
 *         number past 64 bits.
 */
[[nodiscard]] std::optional<std::int64_t> ReadWhole(std::optional<std::string_view> text);

/**
 * @brief One number however it arrived, as `whole()` in the Python admin.
 * @param text What was given, `std::nullopt` for nothing.
 * @param fallback What to answer where it is no number, as `ReadWhole()`
 *        reads it.
 * @return The number or @p fallback.
 */
[[nodiscard]] std::int64_t WholeOr(std::optional<std::string_view> text, std::int64_t fallback);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_CATALOGUE_HPP_
