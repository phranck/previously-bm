/**
 * @file machine_settings.cpp
 * @brief Previous's settings on the card, the card's paths, and the NeXT
 *        started again.
 *
 * Previous keeps its own settings (the machine, its ROM, memory and disks)
 * in `previous.cfg` in the card's root, and reads and writes them itself;
 * Previously's are in `previously.cfg` (`core/settings/settings.h`). The
 * admin writes a machine into `previous.cfg` while the NeXT runs
 * (`POST /api/machine`) and then asks for the NeXT to start with the file
 * (`HoldFileSettings()`). Previous reads the file only then and at its own
 * start, so each save keeps what another writer changed meanwhile
 * (`KeepOtherWrites()`).
 * Every read and save here holds the turn at the files both write
 * (`core/storage/shared_files.hpp`), so the admin's write comes before or
 * after a save and never inside it. The NeXT's ROMs on the card are
 * `rom_settings.cpp`'s.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/concurrency/turn.hpp"
#include "core/settings/config_text.hpp"
#include "core/settings/settings.h"
#include "core/settings/settings_table.hpp"
#include "core/memory/span_at.hpp"
#include "core/storage/emmc_runtime.hpp"
#include "core/storage/shared_files.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/log.h"
#include "host/settings.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <configuration.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <change.h>
#include <file.h>
#include <reset.h>
}

namespace {

/// What `RenderedText()` adds to `previous.cfg`'s path for the file beside it
/// that it writes settings into: `".rendered"`. The file is there only while
/// it is written and read back.
constexpr std::string_view kRenderedSuffix = ".rendered";
/// How `FileText()` opens a file: `"rb"`, to read its bytes as they are.
constexpr const char *kReadMode = "rb";

/** @brief The settings' state; only the emulator's thread touches it. */
struct MachineSettings {
  /// Previous's settings as they were before a change of them
  /// (`prvsly_next_settings_begin()`), and as they are after each
  /// `prvsly_next_settings_apply()`; all `0` at the start.
  CNF_PARAMS before{};
  /// Previous's settings as it read `previous.cfg` at its start, before the
  /// start's own choices (`StartupSettings()`), for `written` at the first
  /// save; all `0` before.
  CNF_PARAMS loaded{};
  /// Previous's settings while `RenderedText()` saves others in their place;
  /// all `0` otherwise.
  CNF_PARAMS running{};
  /// `previous.cfg`'s text that Previous's settings stand in: as it read it at
  /// its start (`StartupSettings()`), then as it last wrote it. A file that
  /// differs from it was written by another writer meanwhile
  /// (`KeepOtherWrites()`). Empty before the start, and for no file.
  std::string read{};
  /// The same settings as Previous writes them: as it last wrote them, or,
  /// where another writer wrote the file before Previous's first save, its
  /// settings as read at its start written the way it writes them
  /// (`RenderedText()`); empty otherwise.
  std::string written{};
  /// A setting changed since `previous.cfg` was last saved or read:
  /// `NoteSettingsChanged()` sets it, a save clears it; `false` at the start.
  bool changed = false;
  /// Previous's settings for the NeXT's next start, which the Cockpit's
  /// changes wait in where they need the NeXT started again while it runs
  /// (`HoldSettings()`); each save writes them in place of the running
  /// NeXT's. None at the start and once the NeXT starts with them
  /// (`TakeHeldSettings()`).
  std::optional<CNF_PARAMS> held{};
  /// The running NeXT's settings, put aside while `SaveSettings()` saves
  /// those held in their place, and as they were then afterwards; all `0`
  /// before. Kept here rather than on the stack, and apart from `running`,
  /// which `RenderedText()` uses during that save.
  CNF_PARAMS aside{};
};
/// What the log says as the Cockpit's changes wait for the NeXT's next start
/// (`HoldSettings()`).
constexpr const char *kHeldLine = "the NeXT's new settings wait for its next start";
/// What the log says as the NeXT starts with them (`StartNext()`).
constexpr const char *kHeldStartLine = "the NeXT starts with its new settings";

/// The settings' state.
MachineSettings s_Settings;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one set, see above

/// Where Previous would keep its files: `"HOME"`, the environment variable
/// that `prvsly_next_settle_card_root()` sets to the card's root, which
/// Previous takes as its home folder (`Paths_InitHomeDirs` in `paths.c`).
constexpr const char *kHomeVariable = "HOME";
/// The `root` setting as `prvsly_next_settle_card_root()` copied it, at most
/// `SettingsTable::kValueLengthMax` characters and its NUL; empty before.
/// Nothing writes it once the emulator's core runs, so the admin's core
/// reads it too (`prvsly_next_card_path()`), while the Cockpit may rewrite
/// the setting itself.
std::array<char, prvsly::SettingsTable::kValueLengthMax + 1> s_SettledRoot{};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one card, see above
/// The card's root that `prvsly_next_card_root()` gives:
/// `PRVSLY_SETTING_ROOT_DEFAULT`, `"/"`, until
/// `prvsly_next_settle_card_root()` points it at `s_SettledRoot`.
const char *s_CardRoot = PRVSLY_SETTING_ROOT_DEFAULT;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): set once, see above

/**
 * @brief Gives a setting a value, noting the change if it has another.
 * @tparam Setting The setting's type.
 * @param setting The setting.
 * @param value What it is to be.
 */
template <typename Setting>
void Assign(Setting &setting, Setting value) {
  if (setting != value) {
    setting = value;
    prvsly::machine::NoteSettingsChanged();
  }
}

/**
 * @brief A file's text.
 * @param path The file.
 * @return Its bytes; empty where it is not there, is empty, or cannot be read.
 */
std::string FileText(const char *path) {
  // File_Open() tells stderr of a file that is not there, which a new card's previous.cfg is not yet.
  const off_t length = File_Exists(path) ? File_Length(path) : 0;
  if (length <= 0) {
    return {};
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
  std::FILE *file = File_Open(path, kReadMode);
  const bool read = File_Read(bytes.data(), static_cast<std::uint32_t>(bytes.size()), 0, file);
  static_cast<void>(File_Close(file));  // its answer is always `nullptr`, for Previous's `fp = File_Close(fp)`
  return read ? std::string(bytes.begin(), bytes.end()) : std::string{};
}

/** @brief `previous.cfg`'s text around one of Previous's saves, for `KeepOtherWrites()`. */
struct SavedTexts {
  std::string_view current{};  ///< The file's text just before Previous saved it; empty by default.
  std::string_view own{};      ///< The file's text as Previous saved it; empty by default.
};

/**
 * @brief Settings as Previous writes them into `previous.cfg`, without
 *        writing `previous.cfg`.
 *
 * Previous's own save writes them into a file beside `previous.cfg`, named
 * with `kRenderedSuffix`, which is read back and removed; Previous's settings
 * and the file it saves to are as they were afterwards. It takes as long as
 * a save, about a second on a Pi 5.
 *
 * @param settings The settings.
 * @return The text, empty where the file could not be written.
 */
std::string RenderedText(const CNF_PARAMS &settings) {
  const std::string config(static_cast<const char *>(sConfigFileName));
  const std::string path = config + std::string(kRenderedSuffix);
  (void)std::remove(path.c_str());  // one a run cut short left, written whole again below
  s_Settings.running = ConfigureParams;
  ConfigureParams = settings;
  prvsly::CopyText(path.c_str(), sConfigFileName);
  Configuration_Save();
  prvsly::CopyText(config.c_str(), sConfigFileName);
  ConfigureParams = s_Settings.running;
  std::string text = FileText(path.c_str());
  (void)std::remove(path.c_str());  // the text is all that was wanted of it
  return text;
}

/**
 * @brief Writes a text over `previous.cfg`.
 * @param text The file's new text.
 * @return `true` once it is written.
 */
bool WriteConfigText(std::string_view text) {
  const std::span<const char> characters{text};
  const std::vector<std::uint8_t> bytes(characters.begin(), characters.end());
  return File_Save(static_cast<const char *>(sConfigFileName), bytes.data(), bytes.size(), false);
}

/**
 * @brief Writes over `previous.cfg`, as Previous just saved it, the keys
 *        another writer changed since Previous last read or wrote it and
 *        Previous left as they were (`prvsly::KeptChanges()`).
 *
 * The admin's machine (`POST /api/machine`) is the writer this is for:
 * Previous reads the file only at its start, so its next save would write
 * the machine it runs over the one chosen. The machine's keys
 * (`prvsly::kMachineSections`) go together: once another writer changed one
 * of them, the file keeps that writer's whole machine, even over one the Cockpit
 * applied since, and never a mix of two; the ROMs the admin took out
 * with its machine (`prvsly::ForgetRoms()`) stay out. The log hears
 * `"previous.cfg keeps "`, how many keys, and
 * `" another writer changed while Previous ran"`. Where a text does not read
 * as a configuration, the file stays as Previous saved it.
 *
 * @param texts The file's text before and after Previous's save.
 */
void KeepOtherWrites(const SavedTexts &texts) {
  const std::optional<prvsly::AppliedConfig> kept = prvsly::KeptText(
      {.read = s_Settings.read, .written = s_Settings.written, .current = texts.current, .own = texts.own}, prvsly::kMachineSections);
  if (!kept || kept->changed == 0) {
    return;
  }
  if (WriteConfigText(kept->text)) {
    prvsly::TextLine line;
    line << "previous.cfg keeps " << kept->changed << " keys another writer changed while Previous ran";
    prvsly_log(line.CString());
  }
}

/**
 * @brief Takes every ROM key out of `previous.cfg` as it stands, with the
 *        function the admin's `ApplySettled()` takes them out with when a
 *        machine is chosen (`prvsly::ForgetRoms()`).
 *
 * The log hears `"previous.cfg names no ROM, as a machine was chosen"` where
 * a key went.
 *
 * @return The file's text afterwards; as it was where it named no ROM or
 *         could not be written.
 */
std::string ForgetFileRoms() {
  std::string text = FileText(static_cast<const char *>(sConfigFileName));
  prvsly::AppliedConfig forgotten = prvsly::ForgetRoms(text);
  if (forgotten.changed == 0 || !WriteConfigText(forgotten.text)) {
    return text;
  }
  prvsly_log("previous.cfg names no ROM, as a machine was chosen");
  return std::move(forgotten.text);
}

/**
 * @brief Saves Previous's settings as they stand in `previous.cfg`, keeping
 *        what another writer changed in it meanwhile (`KeepOtherWrites()`),
 *        and without the ROM keys where a machine was chosen since the last
 *        save (`ForgetFileRoms()`).
 *
 * A file as Previous read or last wrote it is saved without more. Where
 * another writer wrote it before Previous's first save, that save first
 * writes Previous's settings as read at its start into the file beside
 * (`RenderedText()`), to have them in the form it writes. The text the next
 * save compares the file with is the one this save left, but where another
 * writer's keys were kept: then it stays Previous's own, so the next save
 * keeps them again.
 */
void SaveRunningSettings() {
  // The admin writes the file too; it waits until the whole sequence below, about a second with `RenderedText()`, is done.
  const prvsly::Turn turn = prvsly::Turn::Take(prvsly::SharedFilesTurn());
  const std::string current = FileText(static_cast<const char *>(sConfigFileName));
  const bool written_by_another = current != s_Settings.read;
  if (written_by_another && s_Settings.written.empty()) {
    s_Settings.written = RenderedText(s_Settings.loaded);
  }
  Configuration_Save();
  std::string own = FileText(static_cast<const char *>(sConfigFileName));
  if (written_by_another) {
    KeepOtherWrites({.current = current, .own = own});
  }
  std::string read = own;
  if (prvsly::machine::TakeRomsToForget()) {
    std::string forgotten = ForgetFileRoms();
    if (!written_by_another) {
      read = std::move(forgotten);
    }
  }
  s_Settings.read = std::move(read);
  s_Settings.written = std::move(own);
  s_Settings.changed = false;
}

/** @brief Saves the settings the NeXT starts with next in `previous.cfg`
 *         (`SaveRunningSettings()`): those held for its next start where there
 *         are any, the running NeXT's otherwise, which stay as they are. */
void SaveSettings() {
  if (!s_Settings.held) {
    SaveRunningSettings();
    return;
  }
  s_Settings.aside = ConfigureParams;
  ConfigureParams = *s_Settings.held;
  SaveRunningSettings();
  ConfigureParams = s_Settings.aside;
}

/** @brief Gives Previous's settings the choices every start makes over what
 *         `previous.cfg` says: no dialog and no status bar of Previous's own,
 *         one screen, the console's, Previous's time server on the NeXT's
 *         Ethernet, and the `sound` setting, `true` without it. Each one it
 *         changes is noted (`Assign()`). */
void ApplyStartChoices() {
  // Native disks belong to the partition, not to an arbitrary file path.
  // Never displace a device selected in the settings since allocation.
  for (unsigned id = 0; id < prvsly::emmc::paths.size(); ++id) {
    auto &target = prvsly::At(std::span{ConfigureParams.SCSI.target}, id);
    const auto *name = prvsly::emmc::paths.at(id);
    if (target.nDeviceType == SD_NONE && !target.bDiskInserted && prvsly::emmc::Native(id, name).length) {
      target.nDeviceType = SD_HARDDISK;
      target.bDiskInserted = true;
      target.bWriteProtected = false;
      prvsly::CopyText(name, target.szImageName);
    }
  }
  // The menu is Previous's settings dialog, and the display the NeXT's alone.
  Assign(ConfigureParams.ConfigDialog.bShowConfigDialogAtStartup, false);
  Assign(ConfigureParams.Screen.bShowStatusbar, false);
  Assign(ConfigureParams.Screen.nMode, SCREEN_SINGLE);
  Assign(ConfigureParams.Screen.nSingleModeSlot, ConfigureParams.Dimension.nConsoleSlot);
  // NeXTSTEP takes the date from its disk's last write unless the NetInfo
  // database names a time server (`src/slirp/rpc/netinfo.c`), which is
  // Previous's own, on the NeXT's Ethernet. The menu has no switch for it.
  Assign(ConfigureParams.Ethernet.bNetworkTime, true);
  Assign(ConfigureParams.Sound.bEnableSound,
         prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_SOUND, nullptr), PRVSLY_SETTING_SOUND_DEFAULT));
}

}  // namespace

namespace prvsly::machine {

void StartupSettings() {
  // As read, before the choices below, which are Previous's own changes.
  s_Settings.loaded = ConfigureParams;
  s_Settings.read = SettingsFileText();
  prvsly_next_find_roms();
  ApplyStartChoices();
}

void HoldFileSettings() {
  prvsly_next_settings_begin();
  {
    // The admin writes the file holding the same turn, as at Previous's start (`RunPrevious()`).
    const Turn turn = Turn::Take(SharedFilesTurn());
    Configuration_Load(nullptr);
  }
  ApplyStartChoices();
  ForgetRoms();
  HoldSettings();
}

void NoteSettingsChanged() { s_Settings.changed = true; }

std::string SettingsFileText() {
  const Turn turn = Turn::Take(SharedFilesTurn());
  return FileText(static_cast<const char *>(sConfigFileName));
}

void SaveSettingsIfChanged() {
  if (s_Settings.changed) {
    SaveSettings();
  }
}

bool SettingsNeedRestart() { return Change_DoNeedReset(&s_Settings.before, &ConfigureParams); }

void RevertSettings() { ConfigureParams = s_Settings.before; }

void HoldSettings() {
  s_Settings.held = ConfigureParams;
  ConfigureParams = s_Settings.before;
  prvsly_log(kHeldLine);
  SaveSettings();
}

bool TakeHeldSettings() {
  if (!s_Settings.held) {
    return false;
  }
  ConfigureParams = *s_Settings.held;
  s_Settings.held.reset();
  return true;
}

CNF_PARAMS &NextStartSettings() { return s_Settings.held ? *s_Settings.held : ConfigureParams; }

void StartNext() {
  prvsly_next_settings_begin();
  if (TakeHeldSettings()) {
    prvsly_log(kHeldStartLine);
    prvsly_next_settings_apply(1);
    return;
  }
  prvsly_next_cold_reset();
}

}  // namespace prvsly::machine

extern "C" {

void prvsly_next_settle_card_root() {
  prvsly::CopyText(prvsly_setting_text(PRVSLY_SETTING_ROOT, PRVSLY_SETTING_ROOT_DEFAULT), s_SettledRoot);
  s_CardRoot = s_SettledRoot.data();
  // Previous's home folder, where it would keep its files, is the card.
  static_cast<void>(setenv(kHomeVariable, s_CardRoot, 1));
}

const char *prvsly_next_card_root() { return s_CardRoot; }

void prvsly_next_card_path(char *path, unsigned size, const char *folder, const char *name) {
  const std::span<char> out{path, size};
  const std::string_view relative{name};
  if (prvsly::emmc::medium.images && std::string_view{folder}.empty() && relative.starts_with("eMMC:/")) {
    if (!prvsly::CardPath("SD2:/", "", relative.substr(std::string_view{"eMMC:/"}.size()), out)) {
      prvsly::CopyText("", out);
    }
    return;
  }
  if (prvsly::CardPath(prvsly_next_card_root(), folder, name, out) == 0) {
    prvsly::CopyText("", out);
  }
}

void prvsly_next_settings_begin() {
  s_Settings.before = ConfigureParams;
}

void prvsly_next_settings_apply(int force_reset) {
  // Previous's own settings dialog's way (dialog.c): it works out what has
  // to be reset or loaded again for the changes.
  Change_CopyChangedParamsToConfiguration(&s_Settings.before, &ConfigureParams, force_reset != 0);
  SaveSettings();
  s_Settings.before = ConfigureParams;
  prvsly_next_video_settings_changed();
}

void prvsly_next_cold_reset() {
  if (Reset_Cold() != 0) {
    prvsly::machine::Stop("The NeXT could not be started (Reset_Cold)");
  }
}

}  // extern "C"
