/**
 * @file machine_json.cpp
 * @brief A machine in the admin's JSON: see `machine_json.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/machine_json.hpp"

#include <array>
#include <span>
#include <vector>

namespace prvsly::admin {

namespace {

/// The machine type, a number.
constexpr std::string_view kKindKey = "kind";
/// Whether the turbo board is seated.
constexpr std::string_view kTurboKey = "turbo";
/// The clock in megahertz.
constexpr std::string_view kMhzKey = "mhz";
/// Whether the color board is seated.
constexpr std::string_view kColourKey = "colour";
/// Each NeXTdimension board's memory, in slot order.
constexpr std::string_view kDimensionsKey = "dimensions";
/// The four memory banks.
constexpr std::string_view kBanksKey = "banks";
/// The DSP's name.
constexpr std::string_view kDspKey = "dsp";
/// The DSP's memory in kilobytes.
constexpr std::string_view kDspMemoryKey = "dsp_memory";
/// Whether the machine has a floppy drive.
constexpr std::string_view kFloppyKey = "floppy";
/// Whether it has a magneto-optical drive.
constexpr std::string_view kOpticalKey = "optical";
/// Whether it is on the network.
constexpr std::string_view kEthernetKey = "ethernet";
/// The ethernet socket's name.
constexpr std::string_view kSocketKey = "socket";
/// Whether the printer port is in use.
constexpr std::string_view kPrinterKey = "printer";
/// What an entry from before the clock was a value holds instead: whether the
/// turbo board ran at the fastest clock.
constexpr std::string_view kNitroKey = "nitro";
/// What an entry from before the three slots holds instead: whether the one
/// board the editor then offered, `kOneBoard`, was seated.
constexpr std::string_view kDimensionKey = "dimension";

/// The model's own name, in a description and beside each type offered.
constexpr std::string_view kModelKey = "model";
/// The case the machine stands in.
constexpr std::string_view kEnclosureKey = "enclosure";
/// The processor.
constexpr std::string_view kCpuKey = "cpu";
/// The banks added up.
constexpr std::string_view kMemoryMbKey = "memory_mb";
/// The clock chip.
constexpr std::string_view kRtcKey = "rtc";
/// The SCSI chip.
constexpr std::string_view kScsiKey = "scsi";
/// Whether the NeXTbus interface chip is there.
constexpr std::string_view kNbicKey = "nbic";

/// The machine types offered.
constexpr std::string_view kKindsKey = "kinds";
/// The slots that can hold a NeXTdimension.
constexpr std::string_view kDimensionSlotsKey = "dimension_slots";
/// What one board's memory can be.
constexpr std::string_view kDimensionMemoryKey = "dimension_memory";
/// The clocks offered.
constexpr std::string_view kClocksKey = "clocks";
/// The totals of memory offered.
constexpr std::string_view kMemoryKey = "memory";
/// The DSPs offered.
constexpr std::string_view kDspsKey = "dsps";
/// The sockets offered.
constexpr std::string_view kSocketsKey = "sockets";

/// What a missing or unreadable size, clock or DSP memory reads as: `0`.
constexpr std::int64_t kNothing = 0;
/// What `true` reads as where a number belongs, as Python's `int(True)`.
constexpr std::int64_t kTrueNumber = 1;

/**
 * @brief The elements of a JSON array, each a whole number or `kNothing`.
 * @param value Any value; anything but an array has no elements.
 * @return Each element as `WholeOf()` reads it with `kNothing`.
 */
std::vector<std::int64_t> SizesOf(const std::optional<json::Value> &value) {
  std::vector<std::int64_t> sizes;
  if (!value || value->GetKind() != json::Kind::kArray) {
    return sizes;
  }
  for (std::size_t position = 0; position < value->Size(); ++position) {
    sizes.push_back(WholeOf(value->At(position), kNothing));
  }
  return sizes;
}

/**
 * @brief A member of an object.
 * @param values Any value, none for nothing.
 * @param key The member's name.
 * @return The member, or none where @p values is no object or has none so named.
 */
std::optional<json::Value> MemberOf(const std::optional<json::Value> &values, std::string_view key) {
  return values ? values->Member(key) : std::nullopt;
}

/**
 * @brief A flag that has a default where it is missing, as Python's
 *        `bool(values.get(key, default))`.
 * @param values The values.
 * @param key The flag's name.
 * @param missing What it is where the member is not there.
 * @return `Truthy()` of the member, or @p missing.
 */
bool FlagOr(const std::optional<json::Value> &values, std::string_view key, bool missing) {
  const std::optional<json::Value> member = MemberOf(values, key);
  return member ? Truthy(member) : missing;
}

/**
 * @brief Writes a row of numbers as an array.
 * @param writer The writer.
 * @param numbers The numbers.
 */
void WriteNumbers(json::Writer &writer, std::span<const std::int64_t> numbers) {
  writer.BeginArray();
  for (const std::int64_t number : numbers) {
    writer.Integer(number);
  }
  writer.EndArray();
}

/**
 * @brief Writes the members of a description that follow `kind`, from
 *        `model` to `nbic`.
 * @param writer A writer with an object open, `kind` written.
 * @param description The description.
 */
void WriteFacts(json::Writer &writer, const MachineDescription &description) {
  writer.Key(kModelKey);
  writer.String(description.model);
  writer.Key(kEnclosureKey);
  writer.String(description.enclosure);
  writer.Key(kTurboKey);
  writer.Bool(description.turbo);
  writer.Key(kColourKey);
  writer.Bool(description.colour);
  writer.Key(kNitroKey);
  writer.Bool(description.nitro);
  writer.Key(kDimensionKey);
  writer.Bool(description.dimension);
  writer.Key(kCpuKey);
  writer.String(description.cpu);
  writer.Key(kMhzKey);
  writer.Integer(description.mhz);
  writer.Key(kMemoryMbKey);
  writer.Integer(description.memory_mb);
  writer.Key(kBanksKey);
  WriteNumbers(writer, description.banks);
  writer.Key(kRtcKey);
  writer.String(description.rtc);
  writer.Key(kScsiKey);
  writer.String(description.scsi);
  writer.Key(kNbicKey);
  writer.Bool(description.nbic);
}

}  // namespace

bool Truthy(const std::optional<json::Value> &value) {
  if (!value) {
    return false;
  }
  switch (value->GetKind()) {
    case json::Kind::kNull:
    case json::Kind::kFalse:
      return false;
    case json::Kind::kTrue:
      return true;
    case json::Kind::kNumber:
      return value->Integer().value_or(kTrueNumber) != 0;
    case json::Kind::kString:
      return TextOf(value).value_or(std::string{}).size() > 0;
    case json::Kind::kArray:
    case json::Kind::kObject:
      return value->Size() > 0;
  }
  return false;
}

std::int64_t WholeOf(const std::optional<json::Value> &value, std::int64_t fallback) {
  if (!value) {
    return fallback;
  }
  switch (value->GetKind()) {
    case json::Kind::kNumber:
      return value->Integer().value_or(fallback);
    case json::Kind::kTrue:
      return kTrueNumber;
    case json::Kind::kFalse:
      return kNothing;
    case json::Kind::kString: {
      const std::optional<std::string> text = TextOf(value);
      return text ? WholeOr(*text, fallback) : fallback;
    }
    case json::Kind::kNull:
    case json::Kind::kArray:
    case json::Kind::kObject:
      break;
  }
  return fallback;
}

std::optional<std::string> TextOf(const std::optional<json::Value> &value) {
  if (!value || value->GetKind() != json::Kind::kString) {
    return std::nullopt;
  }
  // A string's text takes no more bytes than it does written.
  std::string text(json::kStringBytesMax, '\0');
  const std::optional<std::size_t> length = value->Text(text);
  if (!length) {
    return std::nullopt;
  }
  text.resize(*length);
  return text;
}

Machine MachineFromValues(const std::optional<json::Value> &values) {
  const std::optional<json::Value> mhz = MemberOf(values, kMhzKey);
  const std::optional<json::Value> dimensions = MemberOf(values, kDimensionsKey);
  const std::optional<json::Value> socket = MemberOf(values, kSocketKey);
  const std::optional<std::string> dsp = TextOf(MemberOf(values, kDspKey));
  const std::optional<std::string> socket_name = TextOf(socket);
  Machine machine{
      .kind = MachineTypeFrom(WholeOf(MemberOf(values, kKindKey), MachineTypeNumber(MachineType::kNextCube))),
      .turbo = Truthy(MemberOf(values, kTurboKey)),
      .mhz = WholeOf(mhz, kNothing),
      .colour = Truthy(MemberOf(values, kColourKey)),
      .dimensions = DimensionsFrom(SizesOf(dimensions)),
      .banks = BanksFrom(SizesOf(MemberOf(values, kBanksKey))),
      .dsp = dsp ? DspNamed(*dsp) : std::nullopt,
      .dsp_memory = WholeOf(MemberOf(values, kDspMemoryKey), kNothing),
      .floppy = FlagOr(values, kFloppyKey, true),
      .optical = FlagOr(values, kOpticalKey, false),
      .ethernet = FlagOr(values, kEthernetKey, true),
      .socket = !socket ? std::optional<Socket>{Socket::kThinWire} : socket_name ? SocketNamed(*socket_name) : std::nullopt,
      .printer = FlagOr(values, kPrinterKey, false),
  };
  // An entry from before the clock was a value: a Nitro was a turbo board at
  // the fastest clock, and anything else is no clock, which Settle() fills.
  if (!mhz) {
    machine.mhz = Truthy(MemberOf(values, kNitroKey)) ? kNitroMhz : kNothing;
  }
  // And from before the three slots: the one board then offered.
  if (!dimensions) {
    machine.dimensions = Truthy(MemberOf(values, kDimensionKey)) ? kOneBoard : kNoBoards;
  }
  return machine;
}

void WriteValues(json::Writer &writer, const SettledMachine &settled) {
  const Machine &machine = settled.Get();
  writer.Key(kKindKey);
  writer.Integer(MachineTypeNumber(machine.kind));
  writer.Key(kTurboKey);
  writer.Bool(machine.turbo);
  writer.Key(kMhzKey);
  writer.Integer(machine.mhz);
  writer.Key(kColourKey);
  writer.Bool(machine.colour);
  writer.Key(kDimensionsKey);
  WriteNumbers(writer, machine.dimensions);
  writer.Key(kBanksKey);
  WriteNumbers(writer, machine.banks);
  writer.Key(kDspKey);
  writer.String(DspName(machine.dsp.value_or(Dsp::kPlain)));
  writer.Key(kDspMemoryKey);
  writer.Integer(machine.dsp_memory);
  writer.Key(kFloppyKey);
  writer.Bool(machine.floppy);
  writer.Key(kOpticalKey);
  writer.Bool(machine.optical);
  writer.Key(kEthernetKey);
  writer.Bool(machine.ethernet);
  writer.Key(kSocketKey);
  writer.String(SocketName(machine.socket.value_or(Socket::kThinWire)));
  writer.Key(kPrinterKey);
  writer.Bool(machine.printer);
}

void WriteDescription(json::Writer &writer, const MachineDescription &description) {
  writer.Key(kKindKey);
  writer.Integer(MachineTypeNumber(description.kind));
  WriteFacts(writer, description);
}

void WriteDescriptionAs(json::Writer &writer, const MachineDescription &description, std::string_view kind) {
  writer.Key(kKindKey);
  writer.String(kind);
  WriteFacts(writer, description);
}

void WriteOffers(json::Writer &writer, const Offers &offers) {
  writer.Key(kKindsKey);
  writer.BeginArray();
  for (const KindOffer &kind : offers.kinds) {
    writer.BeginObject();
    writer.Key(kKindKey);
    writer.Integer(MachineTypeNumber(kind.kind));
    writer.Key(kModelKey);
    writer.String(kind.model);
    writer.EndObject();
  }
  writer.EndArray();
  writer.Key(kTurboKey);
  writer.Bool(offers.turbo);
  writer.Key(kColourKey);
  writer.Bool(offers.colour);
  writer.Key(kDimensionSlotsKey);
  WriteNumbers(writer, offers.dimension_slots);
  writer.Key(kDimensionMemoryKey);
  WriteNumbers(writer, offers.dimension_memory);
  writer.Key(kClocksKey);
  WriteNumbers(writer, offers.clocks);
  writer.Key(kMemoryKey);
  writer.BeginArray();
  for (const MemoryTotal &total : offers.memory.Offered()) {
    writer.Integer(total.megabytes);
  }
  writer.EndArray();
  writer.Key(kBanksKey);
  writer.BeginArray();
  for (const std::span<const std::int64_t> bank : offers.banks) {
    WriteNumbers(writer, bank);
  }
  writer.EndArray();
  writer.Key(kDspsKey);
  writer.BeginArray();
  for (const Dsp dsp : offers.dsps) {
    writer.String(DspName(dsp));
  }
  writer.EndArray();
  writer.Key(kDspMemoryKey);
  WriteNumbers(writer, offers.dsp_memory);
  writer.Key(kFloppyKey);
  writer.Bool(offers.floppy);
  writer.Key(kOpticalKey);
  writer.Bool(offers.optical);
  writer.Key(kEthernetKey);
  writer.Bool(offers.ethernet);
  writer.Key(kPrinterKey);
  writer.Bool(offers.printer);
  writer.Key(kSocketsKey);
  writer.BeginArray();
  for (const Socket socket : offers.sockets) {
    writer.String(SocketName(socket));
  }
  writer.EndArray();
}

}  // namespace prvsly::admin
