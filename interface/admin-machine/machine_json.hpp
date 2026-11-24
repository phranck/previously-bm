/**
 * @file machine_json.hpp
 * @brief A machine in the admin's JSON: its values as the editor posts them
 *        and the file of saved configurations holds them, its description,
 *        and what may be chosen beside it.
 *
 * The values are one shape in both directions on purpose: what the editor
 * posts is what gets kept, so there is one description of a configuration.
 * Every name a member has here is the Python admin's, which the interface
 * reads (`answers.d.ts`). Reading a value is as forgiving as the Python
 * admin's `as_machine()`: whatever is missing or of another kind falls back,
 * and `Settle()` holds the rest.
 *
 * Pure, so `saved_configurations_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_JSON_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_JSON_HPP_

#include "interface/admin-json/json_reader.hpp"
#include "interface/admin-json/json_writer.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_editor.hpp"
#include "interface/admin-machine/machine_settings.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief Whether a JSON value is true, as Python's `bool()` reads one.
 * @param value Any value, `std::nullopt` for a member that is not there.
 * @return `false` for none, `null`, `false`, `0`, an empty string, array or
 *         object; `true` for everything else, a number with a fraction or an
 *         exponent among it.
 */
[[nodiscard]] bool Truthy(const std::optional<json::Value> &value);

/**
 * @brief A JSON value as a whole number, as the Python admin's `whole()` reads one.
 * @param value Any value, `std::nullopt` for a member that is not there.
 * @param fallback What to answer for none, `null`, an array, an object, a
 *        number with a fraction or an exponent or past 64 bits, and a string
 *        `ReadWhole()` reads as no number.
 * @return A whole number as it is, `true` as `1` and `false` as `0`, a string
 *         as `ReadWhole()` reads it, or @p fallback.
 */
[[nodiscard]] std::int64_t WholeOf(const std::optional<json::Value> &value, std::int64_t fallback);

/**
 * @brief A JSON string's text.
 * @param value Any value, `std::nullopt` for a member that is not there.
 * @return The text, its escapes resolved; `std::nullopt` for anything that is
 *         no string.
 */
[[nodiscard]] std::optional<std::string> TextOf(const std::optional<json::Value> &value);

/**
 * @brief A machine from its values, as the Python admin's `as_machine()`
 *        reads them, before `Settle()`.
 *
 * `kind` reads as `WholeOf()` with `MachineTypeNumber(MachineType::kNextCube)`
 * and becomes `MachineTypeFrom()` of that number; `turbo` and `colour` read as
 * `Truthy()`. `mhz` reads as `WholeOf()` with `0`; an entry without it that
 * holds a true `nitro`, from before the clock was a value, is at `kNitroMhz`.
 * `dimensions` and `banks` are arrays, each element read as `WholeOf()` with
 * `0`, and anything else is none; an entry without `dimensions` that holds a
 * true `dimension` has `kOneBoard`. `dsp` and `socket` are their names, and
 * anything else is none of them; a missing `socket` is thin wire.
 * `dsp_memory` reads as `WholeOf()` with `0`.
 * `floppy` and `ethernet` are true and `optical` and `printer` false where
 * missing, as an entry from before they could be chosen was saved.
 *
 * @param values The values, an object; anything else reads as one with no
 *        members.
 * @return The machine, to be settled.
 */
[[nodiscard]] Machine MachineFromValues(const std::optional<json::Value> &values);

/**
 * @brief Writes a machine's values as members of the object that is open.
 *
 * `kind`, `turbo`, `mhz`, `colour`, `dimensions`, `banks`, `dsp`,
 * `dsp_memory`, `floppy`, `optical`, `ethernet`, `socket` and `printer`, in
 * this order, as the Python admin's `as_values()`.
 *
 * @param writer A writer with an object open; the members go into it.
 * @param machine The settled machine.
 */
void WriteValues(json::Writer &writer, const SettledMachine &machine);

/**
 * @brief Writes a machine's description as members of the object that is open.
 *
 * `kind`, `model`, `enclosure`, `turbo`, `colour`, `nitro`, `dimension`,
 * `cpu`, `mhz`, `memory_mb`, `banks`, `rtc`, `scsi` and `nbic`, in this
 * order, as the Python admin's `config.describe()`. The status answer adds
 * `disk` and `catalogue` after them.
 *
 * @param writer A writer with an object open; the members go into it.
 * @param description The description.
 */
void WriteDescription(json::Writer &writer, const MachineDescription &description);

/**
 * @brief Writes a machine's description with `kind` written over by a text,
 *        as an entry of the File Viewer's tree carries it.
 *
 * The members of `WriteDescription()` in its order, `kind` first and holding
 * @p kind rather than the machine type, as the Python admin's
 * `files._machine()` writes over the number `config.describe()` put there.
 *
 * @param writer A writer with an object open; the members go into it.
 * @param description The description.
 * @param kind What sort of entry it is, such as `"machine"`.
 */
void WriteDescriptionAs(json::Writer &writer, const MachineDescription &description, std::string_view kind);

/**
 * @brief Writes what may be chosen beside a machine as members of the object
 *        that is open.
 *
 * `kinds` (each with `kind` and `model`), `turbo`, `colour`,
 * `dimension_slots`, `dimension_memory`, `clocks`, `memory`, `banks`, `dsps`,
 * `dsp_memory`, `floppy`, `optical`, `ethernet`, `printer` and `sockets`, in
 * this order, as the Python admin's `offers()`.
 *
 * @param writer A writer with an object open; the members go into it.
 * @param offers The offers.
 */
void WriteOffers(json::Writer &writer, const Offers &offers);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_JSON_HPP_
