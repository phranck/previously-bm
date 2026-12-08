/**
 * @file rom_settings.cpp
 * @brief The NeXT's ROMs on the card, found for Previous's settings of each
 *        kind, set, and forgotten when the machine changes.
 *
 * The NeXT's ROMs are Apple's and don't come with Previously: they go in the
 * card's `roms` folder, which is searched when the one `previous.cfg` names
 * isn't there. Previous's settings name one ROM for each kind
 * (`prvsly::RomKind`), and the machine starts from the one of its kind. A
 * machine chosen forgets every ROM, as the admin's `ApplySettled()` takes the
 * ROM keys out of `previous.cfg` (`prvsly::ForgetRoms()`), so it starts on
 * the card's ROM of its kind rather than on one another machine was given.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/span_at.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/card_folders.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/log.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string_view>

#include <configuration.h>
#include <file.h>

namespace {

/// The folders searched for ROMs, in the `root` setting's folder: `"roms"`
/// first, then `""`, the root itself. Of two ROMs of a kind the later path
/// wins, folder and name compared as one (`prvsly::LaterRomName()`).
constexpr std::array<const char *, 2> kRomFolders{"roms", ""};
/// The ROM kinds there are: `4`, one for each `prvsly::RomKind`.
constexpr std::size_t kRomKinds = 4;
/// The newest ROM of each kind found, by `RomKind`, a path of up to
/// `FILENAME_MAX` bytes with its NUL; `""` for none.
using FoundRoms = std::array<std::array<char, FILENAME_MAX>, kRomKinds>;

/// Each kind as the log names it, by `RomKind`.
constexpr std::array<const char *, kRomKinds> kRomKindNames{"68030", "68040", "Turbo", "NeXTdimension"};
/// The kinds, in `RomKind`'s order, for walking all of them.
constexpr std::array<prvsly::RomKind, kRomKinds> kAllRomKinds{prvsly::RomKind::k68030, prvsly::RomKind::k68040,
                                                              prvsly::RomKind::kTurbo, prvsly::RomKind::kDimension};

/** @brief The ROMs' state; only the emulator's thread touches it. */
struct RomSettings {
  /// The ROMs on the card, from the last `prvsly_next_find_roms()`; none at
  /// the start.
  FoundRoms found{};
  /// Whether a machine chosen since the last save asks for `previous.cfg`'s
  /// ROM keys to go (`ForgetRoms()`), which a ROM chosen after it cancels
  /// (`SetRom()`); `false` at the start and once a save took it up
  /// (`TakeRomsToForget()`).
  bool forget_in_file = false;
};

/// The ROMs' state.
RomSettings s_Roms;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the NeXT's one card, see above

/**
 * @brief The newest ROM of a kind found.
 * @param kind The kind.
 * @return Its path, room for `FILENAME_MAX` bytes; it starts with a NUL for
 *         none.
 */
std::span<char> FoundRom(prvsly::RomKind kind) {
  return prvsly::At(std::span{s_Roms.found}, static_cast<std::size_t>(kind));
}

/**
 * @brief A path as one of the ROMs' buffers holds it.
 * @param buffer The buffer, a path up to its first NUL or its end.
 * @return The path.
 */
std::string_view PathIn(std::span<const char> buffer) { return {buffer.begin(), std::ranges::find(buffer, '\0')}; }

/**
 * @brief Previous's setting of the ROM a kind of machine starts from.
 * @param kind The kind.
 * @return `szRom030FileName`, `szRom040FileName` or `szRomTurboFileName`, a
 *         path, room for `FILENAME_MAX` bytes.
 */
std::span<char> RomSetting(prvsly::RomKind kind) {
  switch (kind) {
    case prvsly::RomKind::k68030:
      return ConfigureParams.Rom.szRom030FileName;
    case prvsly::RomKind::k68040:
      return ConfigureParams.Rom.szRom040FileName;
    case prvsly::RomKind::kTurbo:
      return ConfigureParams.Rom.szRomTurboFileName;
    case prvsly::RomKind::kDimension:
      break;
  }
  return ConfigureParams.Dimension.board[0].szRomFileName;
}

/**
 * @brief Looks through a folder on the card for ROMs, keeping the newest of
 *        each kind.
 *
 * It looks at the regular files whose names end in `.bin` or `.rom` and
 * don't start with `.`, and at their sizes (`CardRows`). A folder that
 * can't be opened is left aside.
 *
 * @param folder The folder in the card's root; `""` for the root.
 */
void SearchRoms(const char *folder) {
  prvsly::machine::CardRows rows{folder};
  prvsly::machine::CardRow row;
  while (rows.Next(row)) {
    const std::optional<prvsly::RomKind> kind =
        row.file && prvsly::next::IsRomName(row.name) ? prvsly::KindOfRom(row.name, row.bytes) : std::nullopt;
    if (!kind) {
      continue;
    }
    std::array<char, FILENAME_MAX> name{};
    std::array<char, FILENAME_MAX> path{};
    prvsly::CopyText(row.name, name);
    prvsly_next_card_path(path.data(), static_cast<unsigned>(path.size()), folder, name.data());
    const std::span<char> found = FoundRom(*kind);
    if (found.front() == '\0' || prvsly::LaterRomName(path.data(), found.data())) {
      prvsly::CopyText(path.data(), found);
    }
  }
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

void ForgetRoms() {
  for (const RomKind kind : kAllRomKinds) {
    SetRom(kind, {});
  }
  prvsly_next_find_roms();
  s_Roms.forget_in_file = true;
}

void SetRom(RomKind kind, std::string_view path) {
  CopyText(path, RomSetting(kind));
  s_Roms.forget_in_file = false;
  NoteSettingsChanged();
}

std::string_view RomOf(RomKind kind) { return PathIn(RomSetting(kind)); }

std::string_view FoundRomOf(RomKind kind) { return PathIn(FoundRom(kind)); }

bool TakeRomsToForget() {
  const bool forget = s_Roms.forget_in_file;
  s_Roms.forget_in_file = false;
  return forget;
}

}  // namespace prvsly::machine

extern "C" void prvsly_next_find_roms() {
  s_Roms.found = FoundRoms{};
  for (const char *folder : kRomFolders) {
    SearchRoms(folder);
  }
  for (const prvsly::RomKind kind : kAllRomKinds) {
    const bool dimension = kind == prvsly::RomKind::kDimension;
    if (dimension && std::ranges::none_of(ConfigureParams.Dimension.board, [](const NDBOARD &board) { return board.bEnabled; })) {
      continue;
    }
    UseRom(RomSetting(kind), kind, prvsly::At(std::span{kRomKindNames}, static_cast<std::size_t>(kind)));
  }
}
