//
// saved_configurations_test.cpp
//
// Tests the configurations somebody saved
// (interface/admin-machine/saved_configurations.hpp) and a machine in the
// admin's JSON (interface/admin-machine/machine_json.hpp): reading the file,
// what a name may be, saving, renaming and removing, and the text written. The
// cases are those of the Python admin's tests/test_saved.py that need no file,
// and every expected text is what the Python admin's saved._write() wrote for
// the same configurations, run with python3 -I in an empty folder on
// 2 November 2026.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/saved_configurations.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-machine/machine_json.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Machine;
using prvsly::admin::SavedChange;
using prvsly::admin::SavedMachine;
using prvsly::json::Document;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "saved configurations";

/// What the Python admin wrote for no configuration at all.
constexpr std::string_view kEmptyFile = "{\n  \"version\": 1,\n  \"machines\": []\n}\n";

/// What it wrote for three configurations: a station, a cube from an entry of
/// before the clock and the slots were values, under a name that needs
/// escapes, and an old 1988 machine.
const std::string kThreeFile = std::string(R"({
  "version": 1,
  "machines": [
    {
      "name": "Meine Kiste",
      "kind": 2,
      "turbo": true,
      "mhz": 33,
      "colour": true,
      "dimensions": [
        0,
        0,
        0
      ],
      "banks": [
        32,
        32,
        32,
        32
      ],
      "dsp": "plain",
      "dsp_memory": 96,
      "floppy": true,
      "optical": false,
      "ethernet": true,
      "socket": "thin-wire",
      "printer": false
    },
    {
)") + "      \"name\": \"Caf\xC3\xA9 \\\"\xC3\x9C\\\" \\\\ \xF0\x9F\x98\x80\",\n" +
                               R"(      "kind": 1,
      "turbo": true,
      "mhz": 40,
      "colour": false,
      "dimensions": [
        32,
        0,
        0
      ],
      "banks": [
        32,
        32,
        32,
        32
      ],
      "dsp": "with-rom",
      "dsp_memory": 96,
      "floppy": true,
      "optical": false,
      "ethernet": true,
      "socket": "twisted-pair",
      "printer": true
    },
    {
      "name": "Alt",
      "kind": 0,
      "turbo": false,
      "mhz": 25,
      "colour": false,
      "dimensions": [
        0,
        0,
        0
      ],
      "banks": [
        16,
        0,
        0,
        0
      ],
      "dsp": "plain",
      "dsp_memory": 24,
      "floppy": false,
      "optical": false,
      "ethernet": true,
      "socket": "thin-wire",
      "printer": false
    }
  ]
}
)";

/// A station's values as the browser sends them, as the Python tests' `a_station()`.
constexpr std::string_view kStation = R"({"kind": 2, "turbo": true, "nitro": false, "colour": true, "dimension": false, "banks": [32, 32, 32, 32]})";

/** @brief A request's body, parsed, and its members as the routes hand them on. */
class Body {
public:
  /**
   * @brief Parses a body.
   * @param text The body; it outlives this.
   */
  explicit Body(std::string_view text) { m_bParsed = m_Document->Parse(text); }

  /**
   * @brief A member of the root, or of the whole body where @p key is empty.
   * @param key The member's name.
   * @return The member, or none.
   */
  [[nodiscard]] std::optional<prvsly::json::Value> operator[](std::string_view key) const {
    if (!m_bParsed) {
      return std::nullopt;
    }
    return key.empty() ? std::optional<prvsly::json::Value>{m_Document->Root()} : m_Document->Root().Member(key);
  }

private:
  std::unique_ptr<Document> m_Document = std::make_unique<Document>();  ///< The parsed body.
  bool m_bParsed = false;                                                ///< Whether it parsed.
};

/// The values of a configuration, parsed.
std::optional<prvsly::json::Value> Values(const Body &body) { return body[""]; }

/// Saves one under a name, as a string, onto a list.
SavedChange Keep(const std::vector<SavedMachine> &machines, std::string_view name, std::string_view values = kStation,
                 std::string_view replacing = {}) {
  const std::string request = "{\"name\": " + std::string(name) + (replacing.empty() ? "" : ", \"replacing\": " + std::string(replacing)) + "}";
  const Body body(request);
  const Body posted(values);
  return admin::SaveMachine(machines, {.name = body["name"], .configuration = Values(posted), .replacing = body["replacing"]});
}

/// The names of a list, in order.
std::vector<std::string> Names(const std::vector<SavedMachine> &machines) {
  std::vector<std::string> names;
  for (const SavedMachine &machine : machines) {
    names.push_back(machine.name);
  }
  return names;
}

/// The list a file's text holds; empty where it does not read.
std::vector<SavedMachine> Read(std::string_view text) { return admin::ParseSaved(text).machines.value_or(std::vector<SavedMachine>{}); }

void TestReading() {
  const SavedChange kept = Keep({}, "\"Meine Kiste\"");
  const std::vector<SavedMachine> back = Read(admin::SerializeSaved(kept.machines).value_or(""));
  Check(back.size() == 1 && back.front().name == "Meine Kiste" && back.front().machine.Get().kind == admin::MachineType::kNextStation &&
            back.front().machine.Get().turbo && back.front().machine.Get().colour && back.front().machine.Get().banks == admin::Banks{32, 32, 32, 32},
        kName, "what was saved comes back as a machine, its name its identifier");
  std::vector<SavedMachine> three;
  for (const std::string_view name : {"\"One\"", "\"Two\"", "\"Three\""}) {
    three = Keep(three, name).machines;
  }
  Check(Names(Read(admin::SerializeSaved(three).value_or(""))) == std::vector<std::string>{"One", "Two", "Three"}, kName,
        "they come back in the order they were saved");
  const std::vector<SavedMachine> hand =
      Read(R"({"version": 1, "machines": [{"name": "Hand written", "kind": 1, "colour": true, "turbo": false, "banks": [3, 9, 0, 0]}]})");
  Check(hand.size() == 1 && !hand.front().machine.Get().colour && hand.front().machine.Get().banks == admin::Banks{4, 16, 0, 0}, kName,
        "a saved configuration is settled when it is read");
  const std::vector<SavedMachine> old = Read(R"({"version": 1, "machines": [
      {"name": "Alter Nitro", "kind": 1, "turbo": true, "nitro": true, "colour": false, "dimension": false, "banks": [32, 32, 32, 32]},
      {"name": "Alter Turbo", "kind": 1, "turbo": true, "nitro": false, "colour": false, "dimension": false, "banks": [32, 32, 32, 32]},
      {"name": "Langsam", "kind": 1, "turbo": true, "nitro": true, "mhz": 16, "colour": false, "dimension": false, "banks": [32, 32, 32, 32]}]})");
  Check(old.size() == 3 && old.at(0).machine.Get().mhz == admin::kNitroMhz && old.at(1).machine.Get().mhz == admin::kTurboMhz &&
            old.at(2).machine.Get().mhz == 16,
        kName, "a configuration saved before the clock was a value keeps its machine, and a clock written wins");
  const std::vector<SavedMachine> before_dsp =
      Read(R"({"version": 1, "machines": [{"name": "Alt", "kind": 0, "turbo": false, "colour": false, "dimension": false, "banks": [16, 0, 0, 0]}]})");
  Check(before_dsp.size() == 1 && before_dsp.front().machine.Get().dsp == admin::Dsp::kPlain &&
            before_dsp.front().machine.Get().dsp_memory == admin::kDspMemoryPlain,
        kName, "a configuration saved before the DSP could be chosen gets its own");
  Check(admin::ParseSaved("{not json at all").detail != admin::ParseSaved("{\"version\": 1}").detail, kName,
        "a file that is no JSON and one of the wrong shape are told apart");
  Check(!admin::ParseSaved("{not json at all").machines && !admin::ParseSaved("{\"version\": 1}").machines &&
            !admin::ParseSaved("[]").machines && !admin::ParseSaved(R"({"machines": {}})").machines,
        kName, "a file that cannot be read, or of the wrong shape, says so rather than answering empty");
  Check(!admin::ParseSaved(R"({"version": 1, "machines": [{"kind": 2, "banks": [16, 16, 0, 0]}]})").machines &&
            !admin::ParseSaved(R"({"machines": [{"name": "   "}]})").machines && !admin::ParseSaved(R"({"machines": [{"name": 5}]})").machines &&
            !admin::ParseSaved(R"({"machines": ["x"]})").machines && !admin::ParseSaved(R"({"machines": [{"name": "x"}]})").detail.size(),
        kName, "a configuration without a name is not read, and a refusal says why");
  Check(Read(R"({"machines": [{"name": "  Spaced  "}]})").front().name == "Spaced" && Read(R"({"machines": []})").empty(), kName,
        "a name read is trimmed, and an empty list holds nothing");
}

void TestLimits() {
  std::string many = R"({"machines": [)";
  for (std::size_t index = 0; index <= admin::kSavedMachinesMax; ++index) {
    many += (index == 0 ? "" : ",") + std::string(R"({"name": "M)") + std::to_string(index) + "\"}";
  }
  const std::string at_most = many.substr(0, many.rfind(',')) + "]}";
  Check(admin::ParseSaved(at_most).machines.has_value() && !admin::ParseSaved(many + "]}").machines, kName,
        "a file holds at most 64 configurations, and more is not read");
  std::vector<SavedMachine> full = Read(at_most);
  const std::optional<std::string> written = admin::SerializeSaved(full);
  full.push_back(full.front());
  Check(written && written->size() < admin::kSavedFileBytesMax && !admin::SerializeSaved(full), kName,
        "sixty-four configurations are written, and a sixty-fifth is not");
  const std::string padded = std::string(R"({"machines": []})") + std::string(admin::kSavedFileBytesMax, ' ');
  Check(admin::ParseSaved(padded.substr(0, admin::kSavedFileBytesMax)).machines && !admin::ParseSaved(padded).machines, kName,
        "a file larger than the admin keeps is not read");
}

void TestWritten() {
  Check(admin::SerializeSaved({}) == kEmptyFile, kName, "no configuration is written as the Python admin writes none");
  std::vector<SavedMachine> three = Keep({}, "\"Meine Kiste\"").machines;
  three = Keep(three, "\"Caf\xC3\xA9 \\\"\xC3\x9C\\\" \\\\ \xF0\x9F\x98\x80\"",
               R"({"kind": 1, "turbo": true, "nitro": true, "dimension": true, "banks": [32, 32, 32, 32], "dsp": "with-rom", "ethernet": true,
                   "socket": "twisted-pair", "printer": true})")
              .machines;
  three = Keep(three, "\"Alt\"", R"({"kind": 0, "turbo": false, "colour": false, "dimension": false, "banks": [16, 0, 0, 0]})").machines;
  Check(admin::SerializeSaved(three) == kThreeFile, kName, "three configurations are written byte for byte as the Python admin writes them");
  const std::vector<SavedMachine> cube = Keep({}, "\"Ein Kubus\"", R"({"kind": 1, "turbo": true, "colour": true, "banks": [32, 32, 32, 32]})").machines;
  const std::string text = admin::SerializeSaved(cube).value_or("");
  Check(text.find("\"version\": 1") != std::string::npos && text.find("\"colour\": false") != std::string::npos, kName,
        "the file says what format it is, and what is written is what was settled");
}

void TestNames() {
  bool needed = true;
  for (const std::string_view nothing : {"\"\"", "\"   \"", "null", "5", "false"}) {
    const SavedChange change = Keep({}, nothing);
    needed = needed && !change.done && change.reason == prvsly::admin::kReasonSavedNameNeeded;
  }
  Check(needed, kName, "a name is needed, and anything that is no string is none");
  const SavedChange trimmed = Keep({}, "\"  Meine Kiste  \"");
  Check(trimmed.done && trimmed.reason == prvsly::admin::kReasonSavedKept && trimmed.name == "Meine Kiste" &&
            trimmed.machines.front().name == "Meine Kiste",
        kName, "a name is trimmed");
  const SavedChange long_name = Keep({}, "\"" + std::string(admin::kLongestName + 1, 'N') + "\"");
  std::string longest;
  for (std::size_t character = 0; character < admin::kLongestName; ++character) {
    longest += "\xC3\x9C";
  }
  Check(!long_name.done && long_name.reason == prvsly::admin::kReasonSavedNameTooLong && Keep({}, "\"" + longest + "\"").done, kName,
        "a name nobody can read the end of is refused, counted in characters rather than bytes");
  Check(Keep({}, "\"Machines/Mine\"").reason == prvsly::admin::kReasonSavedNameHasASeparator, kName, "a name holding a separator is refused");
  Check(Keep({}, "\"Meine\\nKiste\"").reason == prvsly::admin::kReasonSavedNameHasAControlCharacter &&
            Keep({}, "\"Meine\\u001fKiste\"").reason == prvsly::admin::kReasonSavedNameHasAControlCharacter && Keep({}, "\"Meine\\u007fKiste\"").done,
        kName, "a name holding a control character is refused");
  const std::vector<SavedMachine> one = Keep({}, "\"Meine Kiste\"").machines;
  const SavedChange taken = Keep(one, "\"Meine Kiste\"");
  const SavedChange any_case = Keep(one, "\"meine kiste\"");
  Check(!taken.done && taken.reason == prvsly::admin::kReasonSavedNameTaken && taken.name == "Meine Kiste" && taken.machines.empty() &&
            any_case.reason == prvsly::admin::kReasonSavedNameTaken,
        kName, "a name that is taken is refused, also in another case");
  Check(Keep({}, "\"NeXTcube Turbo\"").reason == prvsly::admin::kReasonSavedNameTaken &&
            Keep({}, "\"nextcube-turbo\"").reason == prvsly::admin::kReasonSavedNameTaken,
        kName, "a name one of the eleven already carries is refused, by its name and by its identifier");
}

void TestReplacing() {
  const std::vector<SavedMachine> one = Keep({}, "\"Meine Kiste\"").machines;
  const SavedChange in_place = Keep(one, "\"Meine Kiste\"", R"({"kind": 2, "turbo": false, "colour": true, "banks": [8, 8, 8, 8]})", "\"Meine Kiste\"");
  Check(in_place.done && in_place.machines.size() == 1 && !in_place.machines.front().machine.Get().turbo &&
            in_place.machines.front().machine.Get().banks == admin::Banks{8, 8, 8, 8},
        kName, "saving in place keeps one configuration");
  const SavedChange renamed = Keep(one, "\"Die andere\"", kStation, "\"Meine Kiste\"");
  Check(renamed.done && Names(renamed.machines) == std::vector<std::string>{"Die andere"}, kName,
        "saving in place under a new name keeps one configuration");
  const SavedChange gone = Keep({}, "\"Meine Kiste\"", kStation, "\"Gone\"");
  const SavedChange number = Keep(one, "\"Meine Kiste\"", kStation, "5");
  Check(!gone.done && gone.reason == prvsly::admin::kReasonSavedNoSuch && gone.machines.empty() && number.reason == prvsly::admin::kReasonSavedNoSuch,
        kName, "saving over one that is not there is refused");
  const SavedChange beside = Keep(one, "\"Von einem System\"", kStation, "null");
  Check(beside.done && beside.machines.size() == 2, kName, "a configuration opened from one of the eleven becomes a new one");
  Check(admin::FindSaved(one, "Meine Kiste") != nullptr && admin::FindSaved(one, "Nothing of that name") == nullptr &&
            admin::FindSaved(one, "nextcube-turbo") == nullptr && admin::FindSaved(one, "meine kiste") == nullptr,
        kName, "one is found by its identifier, case and all");
}

/// A rename, as the route hands it on.
SavedChange Rename(const std::vector<SavedMachine> &machines, std::string_view identifier, std::string_view name) {
  const std::string request = "{\"machine\": " + std::string(identifier) + ", \"name\": " + std::string(name) + "}";
  const Body body(request);
  return admin::RenameMachine(machines, {.machine = body["machine"], .name = body["name"]});
}

/// A removal, as the route hands it on.
SavedChange Remove(const std::vector<SavedMachine> &machines, std::string_view identifier) {
  const std::string request = "{\"machine\": " + std::string(identifier) + "}";
  const Body body(request);
  return admin::RemoveMachine(machines, body["machine"]);
}

void TestRenamingAndRemoving() {
  const std::vector<SavedMachine> one = Keep({}, "\"Meine Kiste\"", R"({"kind": 2, "colour": true, "banks": [8, 8, 0, 0]})").machines;
  const SavedChange renamed = Rename(one, "\"Meine Kiste\"", "\"Die andere\"");
  Check(renamed.done && renamed.reason == prvsly::admin::kReasonSavedRenamed && renamed.was == "Meine Kiste" && renamed.name == "Die andere" &&
            Names(renamed.machines) == std::vector<std::string>{"Die andere"},
        kName, "one can be renamed");
  Check(renamed.machines.front().machine == one.front().machine, kName, "renaming leaves the settings alone");
  std::vector<SavedMachine> two = Keep({}, "\"One\"").machines;
  two = Keep(two, "\"Two\"").machines;
  const SavedChange clash = Rename(two, "\"One\"", "\"Two\"");
  Check(!clash.done && clash.reason == prvsly::admin::kReasonSavedNameTaken && clash.machines.empty(), kName,
        "renaming to a name that is taken is refused");
  Check(Rename(one, "\"Meine Kiste\"", "\"Meine Kiste\"").done && Rename(one, "\"Meine Kiste\"", "\"MEINE KISTE\"").done, kName,
        "renaming one to what it is already called is not a clash");
  Check(Rename(one, "\"Gone\"", "\"Meine Kiste\"").reason == prvsly::admin::kReasonSavedNoSuch &&
            Rename(one, "null", "\"Neu\"").reason == prvsly::admin::kReasonSavedNoSuch,
        kName, "renaming something that is not there is refused");
  const SavedChange removed = Remove(two, "\"One\"");
  Check(removed.done && removed.reason == prvsly::admin::kReasonSavedRemoved && removed.name == "One" &&
            Names(removed.machines) == std::vector<std::string>{"Two"},
        kName, "one can be removed");
  Check(Remove(two, "\"Gone\"").reason == prvsly::admin::kReasonSavedNoSuch && Remove(two, "\"nextcube-turbo\"").reason == prvsly::admin::kReasonSavedNoSuch &&
            !Remove(two, "\"Gone\"").done,
        kName, "removing something that is not there, or one of the eleven, is refused");
}

void TestValues() {
  const Body odd(R"({"kind": "2", "turbo": 1, "mhz": "40", "colour": "yes", "dimensions": "64", "banks": [true, "8", null, [1], 5, 6],
                     "dsp": 1, "dsp_memory": 24.0, "floppy": null, "optical": [], "ethernet": 0, "socket": "Twisted-Pair", "printer": {}})");
  const Machine machine = admin::MachineFromValues(Values(odd));
  Check(machine.kind == admin::MachineType::kNextStation && machine.turbo && machine.mhz == 40 && machine.colour && machine.dimensions == admin::kNoBoards &&
            machine.banks == admin::Banks{1, 8, 0, 0} && !machine.dsp && machine.dsp_memory == 0 && !machine.floppy && !machine.optical &&
            !machine.ethernet && !machine.socket && !machine.printer,
        kName, "values of another kind are read as the Python admin reads them, and a text where an array belongs, or a fraction, falls back");
  const Machine none = admin::MachineFromValues(std::nullopt);
  Check(none.kind == admin::MachineType::kNextCube && none.mhz == 0 && none.floppy && none.ethernet && !none.optical && !none.printer &&
            none.dimensions == admin::kNoBoards && !none.dsp && none.socket == admin::Socket::kThinWire,
        kName, "no values at all is a cube with what an entry of before the choices was saved with");
  const Body unknown(R"({"kind": 99})");
  Check(admin::MachineFromValues(Values(unknown)).kind == admin::MachineType::kUnknown, kName,
        "an unknown JSON machine number has no valid machine meaning");
  std::array<char, 1024> buffer{};
  prvsly::json::Writer writer(buffer);
  writer.BeginObject();
  admin::WriteDescription(writer, admin::Describe(admin::SettingsOf(admin::Settle(admin::FindMachine("nextcube-turbo-nitro")->machine))));
  writer.EndObject();
  Check(!writer.Failed() && writer.Written() == R"({"kind":1,"model":"NeXTcube","enclosure":"cube","turbo":true,"colour":false,"nitro":true,)"
                                                R"("dimension":false,"cpu":"68040","mhz":40,"memory_mb":128,"banks":[32,32,32,32],"rtc":"MCCS1850",)"
                                                R"("scsi":"NCR53C90A","nbic":true})",
        kName, "a description is written under the Python admin's names");
  prvsly::json::Writer offered(buffer);
  offered.BeginObject();
  admin::WriteOffers(offered, admin::OffersOf(admin::Settle(admin::FindMachine("nextstation")->machine)));
  offered.EndObject();
  Check(!offered.Failed() &&
            offered.Written() == R"({"kinds":[{"kind":0,"model":"NeXT Computer"},{"kind":1,"model":"NeXTcube"},{"kind":2,"model":"NeXTstation"}],)"
                                 R"("turbo":true,"colour":true,"dimension_slots":[],"dimension_memory":[4,16,32,64],"clocks":[16,20,25,33],)"
                                 R"("memory":[8,16,32],"banks":[[4,16],[0,1,4,16],[0],[0]],"dsps":["none","plain","with-rom"],"dsp_memory":[24,96],)"
                                 R"("floppy":true,"optical":false,"ethernet":true,"printer":true,"sockets":["thin-wire","twisted-pair"]})",
        kName, "what may be chosen is written under the Python admin's names");
}

}  // namespace

int main() {
  TestReading();
  TestLimits();
  TestWritten();
  TestNames();
  TestReplacing();
  TestRenamingAndRemoving();
  TestValues();
  return prvsly::test::Finish();
}
