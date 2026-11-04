/**
 * @file machine_settings.cpp
 * @brief Previous's settings on the card, the NeXT's ROMs found there, the
 *        disk images' extensions for the menu, and the NeXT started again.
 *
 * Previous keeps its own settings (the machine, its ROM, memory and disks)
 * in `previous.cfg` in the card's root, and reads and writes them itself;
 * Previously's are in `previously.cfg` (`core/settings/settings.h`). The
 * admin writes a machine into `previous.cfg` while the NeXT runs
 * (`POST /api/machine`), which Previous reads only at its next start, so each
 * save keeps what another writer changed meanwhile (`KeepOtherWrites()`). The
 * NeXT's ROMs are Apple's and don't come with Previously: they go in the
 * card's `roms` folder, which is searched when the one `previous.cfg` names
 * isn't there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/span_at.hpp"
#include "core/next/next_images.hpp"
#include "core/settings/config_text.hpp"
#include "core/settings/settings.h"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/log.h"
#include "host/settings.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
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

/// The folders searched for ROMs, in the `root` setting's folder: `"roms"`
/// first, then `""`, the root itself. Of two ROMs of a kind the later path
/// wins, folder and name compared as one (`prvsly::LaterRomName()`).
constexpr std::array<const char *, 2> kRomFolders{"roms", ""};
/// The ROM kinds there are: `3`, one for each `prvsly::RomKind`.
constexpr std::size_t kRomKinds = 3;
/// The newest ROM of each kind found, by `RomKind`, a path of up to
/// `FILENAME_MAX` bytes with its NUL; `""` for none.
using FoundRoms = std::array<std::array<char, FILENAME_MAX>, kRomKinds>;
/// What `RenderedText()` adds to `previous.cfg`'s path for the file beside it
/// that it writes settings into: `".rendered"`. The file is there only while
/// it is written and read back.
constexpr std::string_view kRenderedSuffix = ".rendered";
/// How `FileText()` opens a file: `"rb"`, to read its bytes as they are.
constexpr const char *kReadMode = "rb";

/** @brief The settings' state; only the emulator's thread touches it. */
struct MachineSettings {
  /// Previous's settings as they were when the menu opened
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
  /// The ROMs on the card, from the last `prvsly_next_find_roms()`; none at
  /// the start.
  FoundRoms roms{};
  /// A setting changed since `previous.cfg` was last saved or read:
  /// `NoteSettingsChanged()` sets it, a save clears it; `false` at the start.
  bool changed = false;
  /// Previous's settings for the NeXT's next start, which the F12 menu's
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
/// What the log says as the F12 menu's changes wait for the NeXT's next start
/// (`HoldSettings()`).
constexpr const char *kHeldLine = "the NeXT's new settings wait for its next start";
/// What the log says as the NeXT starts with them (`StartNext()`).
constexpr const char *kHeldStartLine = "the NeXT starts with its new settings";

/// The settings' state.
MachineSettings s_Settings;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one set, see above

/// The disk images' extensions as C strings, and a `nullptr` after the last
/// (`prvsly_next_disk_extensions()`): each extension of `kImageTypes` is a
/// string literal, so its characters end in a NUL.
constexpr auto kDiskExtensions = [] {
  std::array<const char *, prvsly::next::kImageTypes.size() + 1> extensions{};
  std::ranges::transform(prvsly::next::kImageTypes, extensions.begin(),
                         [](const prvsly::next::ImageType &type) { return type.extension.data(); });
  return extensions;
}();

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
 * @brief Writes over `previous.cfg`, as Previous just saved it, the keys
 *        another writer changed since Previous last read or wrote it and
 *        Previous left as they were (`prvsly::KeptChanges()`).
 *
 * The admin's machine (`POST /api/machine`) is the writer this is for:
 * Previous reads the file only at its start, so its next save would write
 * the machine it runs over the one chosen. The machine's keys
 * (`prvsly::kMachineSections`) go together: once another writer changed one
 * of them, the file keeps that writer's whole machine, even over one the F12
 * menu applied since, and never a mix of two; the ROMs the admin took out
 * with its machine (`prvsly::ForgetRoms()`) stay out. The log hears
 * `"previous.cfg keeps "`, how many keys, and
 * `" another writer changed while Previous ran"`. Where a text does not read
 * as a configuration, the file stays as Previous saved it.
 *
 * @param texts The file's text before and after Previous's save.
 */
void KeepOtherWrites(const SavedTexts &texts) {
  prvsly::ConfigRead read = prvsly::ParseConfig(s_Settings.read);
  prvsly::ConfigRead written = prvsly::ParseConfig(s_Settings.written);
  prvsly::ConfigRead before = prvsly::ParseConfig(texts.current);
  prvsly::ConfigRead saved = prvsly::ParseConfig(texts.own);
  if (!read.settings || !written.settings || !before.settings || !saved.settings) {
    return;
  }
  const prvsly::ConfigChanges changes = prvsly::KeptChanges({.read = std::move(*read.settings),
                                                              .written = std::move(*written.settings),
                                                              .current = std::move(*before.settings),
                                                              .own = std::move(*saved.settings)},
                                                             prvsly::kMachineSections);
  if (changes.kept.entries.empty() && changes.dropped.entries.empty()) {
    return;
  }
  const prvsly::AppliedConfig applied = prvsly::RemoveSettings(prvsly::ApplySettings(texts.own, changes.kept).text, changes.dropped);
  const std::span<const char> text{applied.text};
  const std::vector<std::uint8_t> bytes(text.begin(), text.end());
  if (File_Save(static_cast<const char *>(sConfigFileName), bytes.data(), bytes.size(), false)) {
    prvsly::TextLine line;
    line << "previous.cfg keeps " << changes.kept.entries.size() + changes.dropped.entries.size()
         << " keys another writer changed while Previous ran";
    prvsly_log(line.CString());
  }
}

/**
 * @brief Saves Previous's settings as they stand in `previous.cfg`, keeping
 *        what another writer changed in it meanwhile (`KeepOtherWrites()`).
 *
 * A file as Previous read or last wrote it is saved without more. Where
 * another writer wrote it before Previous's first save, that save first
 * writes Previous's settings as read at its start into the file beside
 * (`RenderedText()`), to have them in the form it writes.
 */
void SaveRunningSettings() {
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
  s_Settings.read = own;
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

/**
 * @brief The newest ROM of a kind found.
 * @param kind The kind.
 * @return Its path, room for `FILENAME_MAX` bytes; it starts with a NUL for
 *         none.
 */
std::span<char> FoundRom(prvsly::RomKind kind) {
  return prvsly::At(std::span{s_Settings.roms}, static_cast<std::size_t>(kind));
}

/**
 * @brief Looks through a folder on the card for ROMs, keeping the newest of
 *        each kind.
 *
 * It looks at the regular files whose names end in `.bin` or `.rom` and
 * don't start with `.`, and at their sizes. A folder that can't be opened
 * is left aside.
 *
 * @param folder The folder in the card's root; `""` for the root.
 */
void SearchRoms(const char *folder) {
  std::array<char, FILENAME_MAX> folder_path{};
  prvsly_next_card_path(folder_path.data(), static_cast<unsigned>(folder_path.size()), folder, "");
  DIR *directory = opendir(folder_path.data());
  if (directory == nullptr) {
    return;
  }
  while (const dirent *entry = readdir(directory)) {
    const char *file_name = static_cast<const char *>(entry->d_name);
    const std::string_view name{file_name};
    if (name.starts_with('.') || !prvsly::IsRomName(name)) {
      continue;
    }
    std::array<char, FILENAME_MAX> path{};
    prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), folder, file_name);
    struct stat status {};
    if (stat(path.data(), &status) != 0 || !S_ISREG(status.st_mode)) {
      continue;
    }
    const std::optional<prvsly::RomKind> kind = prvsly::KindOfRom(name, static_cast<std::uint64_t>(status.st_size));
    if (!kind.has_value()) {
      continue;
    }
    const std::span<char> found = FoundRom(*kind);
    if (found.front() == '\0' || prvsly::LaterRomName(path.data(), found.data())) {
      prvsly::CopyText(path.data(), found);
    }
  }
  closedir(directory);
}

/**
 * @brief Gives a setting the ROM found, where the one it names isn't there.
 *
 * The log hears the ROM taken, or `"no "`, the kind and
 * `" ROM in roms/ (see roms/README.txt)"` without one; a setting whose ROM
 * is there is left as it is, without a word. Without the ROM the machine
 * needs, Previous's check of its files stops it (`Dialog_CheckFiles` in
 * `dialog.c`, `DlgMissing_Rom` in `dialog_calls.cpp`).
 *
 * @param setting The setting, a path, room for `FILENAME_MAX` bytes.
 * @param kind The kind of ROM it names.
 * @param what The kind, for the log: `"68030"`, `"68040"` or `"Turbo"`.
 */
void UseRom(std::span<char> setting, prvsly::RomKind kind, const char *what) {
  if (File_Exists(setting.data())) {
    return;
  }
  const std::span<char> found = FoundRom(kind);
  prvsly::TextLine line;
  if (found.front() == '\0') {
    line << "no " << what << " ROM in roms/ (see roms/README.txt)";
  } else {
    line << what << " ROM " << found.data();
    prvsly::CopyText(found.data(), setting);
    prvsly::machine::NoteSettingsChanged();
  }
  prvsly_log(line.CString());
}

}  // namespace

namespace prvsly::machine {

void StartupSettings() {
  // As read, before the choices below, which are Previous's own changes.
  s_Settings.loaded = ConfigureParams;
  s_Settings.read = FileText(static_cast<const char *>(sConfigFileName));
  prvsly_next_find_roms();
  for (NDBOARD &board : ConfigureParams.Dimension.board) {
    Assign(board.bEnabled, false);  // the NeXTbus has no NeXTdimension (emulator/previous/bus/)
  }
  Assign(ConfigureParams.Dimension.bI860Thread, false);
  // The menu is Previous's settings dialog, and the display the NeXT's alone.
  Assign(ConfigureParams.ConfigDialog.bShowConfigDialogAtStartup, false);
  Assign(ConfigureParams.Screen.bShowStatusbar, false);
  Assign(ConfigureParams.Screen.nMode, SCREEN_SINGLE);
  Assign(ConfigureParams.Screen.nSingleModeSlot, 0);
  // NeXTSTEP takes the date from its disk's last write unless the NetInfo
  // database names a time server (`src/slirp/rpc/netinfo.c`), which is
  // Previous's own, on the NeXT's Ethernet. The menu has no switch for it.
  Assign(ConfigureParams.Ethernet.bNetworkTime, true);
  Assign(ConfigureParams.Sound.bEnableSound,
         prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_SOUND, nullptr), PRVSLY_SETTING_SOUND_DEFAULT));
}

void NoteSettingsChanged() { s_Settings.changed = true; }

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

const char *prvsly_next_card_root() {
  return prvsly_setting_text(PRVSLY_SETTING_ROOT, PRVSLY_SETTING_ROOT_DEFAULT);
}

void prvsly_next_card_path(char *path, unsigned size, const char *folder, const char *name) {
  const std::span<char> out{path, size};
  if (prvsly::CardPath(prvsly_next_card_root(), folder, name, out) == 0) {
    prvsly::CopyText("", out);
  }
}

const char *const *prvsly_next_disk_extensions() { return kDiskExtensions.data(); }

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

void prvsly_next_find_roms() {
  s_Settings.roms = FoundRoms{};
  for (const char *folder : kRomFolders) {
    SearchRoms(folder);
  }
  UseRom(ConfigureParams.Rom.szRom030FileName, prvsly::RomKind::k68030, "68030");
  UseRom(ConfigureParams.Rom.szRom040FileName, prvsly::RomKind::k68040, "68040");
  UseRom(ConfigureParams.Rom.szRomTurboFileName, prvsly::RomKind::kTurbo, "Turbo");
}

}  // extern "C"
