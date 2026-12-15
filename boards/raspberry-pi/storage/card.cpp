/**
 * @file card.cpp
 * @brief The card's files and folders: see `card.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card.hpp"

#include "boards/raspberry-pi/circle/card_core_call.hpp"

#include <circle/devicetreeblob.h>
#include <circle/logger.h>
#include <circle/machineinfo.h>

// `PRVSLY_TEST_API`, which `scripts/build/kernel.mk` writes into `build/<board>/prvsly_test_api.h`: `1` defines the
// hold of the card (`card_hold.hpp`) at the end of this file, `0` leaves it out.
#ifndef PRVSLY_TEST_API
#include "prvsly_test_api.h"
#endif

#if PRVSLY_TEST_API
#include "boards/raspberry-pi/storage/card_hold.hpp"

#include <circle/timer.h>

#include <atomic>
#endif

#include <algorithm>
#include <limits>

namespace prvsly::card {

namespace {

/// The device tree's node where the bootloader says how the Pi started:
/// `"/chosen/bootloader"` (Raspberry Pi documentation, "Device Trees,
/// overlays, and parameters", `/chosen/bootloader`).
constexpr const char *kBootloaderNode = "/chosen/bootloader";
/// `f_mount()`'s option to mount the volume now rather than on first use:
/// `1`, so `Mount()` reports a card FatFs can't read as the Pi starts.
/// `0` would mount it at the first file opened.
constexpr BYTE kMountNow = 1;
/// `f_mount()`'s option that only registers or unregisters the volume:
/// `0`. `Mount()` unregisters a volume that failed to mount with it, since
/// FatFs keeps the state registered for it after a failed mount.
constexpr BYTE kMountLater = 0;
/// Bytes in a KB, for the card's space: `1024`.
constexpr std::uint64_t kBytesPerKb = 1024;
/// FatFs's first two entries of the allocation table, which are no
/// clusters: `2`. `FreeSpace()` leaves them out of the card's size.
constexpr DWORD kReservedClusters = 2;
/// The name a folder lists for itself: `"."`, which `List()` leaves out.
constexpr std::string_view kSelf = ".";
/// The name a folder lists for its parent: `".."`, left out as `kSelf` is.
constexpr std::string_view kParent = "..";
/// The name the card's lines carry in the log: `"card"`, which Circle's logger writes before the line and `": "`.
/// `Remove()` and `Rename()` log under it a file or folder they leave because it is open.
constexpr const char *kCardLogSource = "card";

/// The card's volume, which `Volume()` answers: `kSdVolume` by default,
/// set by `Mount()` to the volume of the storage it is given. `Mount()`
/// writes it on core 0 before the other cores start, and nothing writes it
/// afterwards, so either core reads it without a lock.
const char *s_pVolume = kSdVolume;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one card's, see above

#if PRVSLY_TEST_API
/** @brief A test build's hold of the card: what `RequestHold()` asks for and `HoldIfRequested()` takes. */
struct Hold {
  /// FatFs's state for the card's volume, which `Mount()` was last given and `HoldIfRequested()` locks; `nullptr`
  /// before the first `Mount()`. It is written as `s_pVolume` is, so every core reads it without a lock.
  FATFS *file_system = nullptr;
  /// The milliseconds of the hold `RequestHold()` asked for and `HoldIfRequested()` has not taken yet; `0`, the
  /// default, while none waits.
  std::atomic<std::uint32_t> ms{0};
};

/**
 * @brief The one hold of the one card.
 *
 * `HoldIfRequested()` is called from the emulator's C code without a context, so the hold lives here, in this
 * function alone.
 *
 * @return The hold, empty at the start.
 */
Hold &TheHold() {
  static Hold hold;
  return hold;
}
#endif

/**
 * @brief FatFs's mode bits, combined as unsigned: FatFs's flags are int macros.
 * @param mode How the file is opened.
 * @return `f_open()`'s mode, as `Mode` lists it.
 */
BYTE OpenMode(Mode mode) {
  switch (mode) {
  case Mode::Create:
    return static_cast<BYTE>(static_cast<unsigned>(FA_WRITE) | static_cast<unsigned>(FA_CREATE_NEW));
  case Mode::Write:
    return static_cast<BYTE>(static_cast<unsigned>(FA_WRITE) | static_cast<unsigned>(FA_CREATE_ALWAYS));
  case Mode::Append:
    return static_cast<BYTE>(static_cast<unsigned>(FA_WRITE) | static_cast<unsigned>(FA_OPEN_APPEND));
  case Mode::Read:
    break;
  }
  return FA_READ;
}

/**
 * @brief What FatFs's result means here.
 * @param result FatFs's, any.
 * @return Ours, as `Result` lists which of FatFs's it stands for;
 *         `Result::Error` for every other.
 */
Result ResultOf(FRESULT result) {
  switch (result) {
  case FR_OK:
    return Result::Ok;
  case FR_NO_FILE:
  case FR_NO_PATH:
    return Result::NotFound;
  case FR_EXIST:
    return Result::Exists;
  case FR_DENIED:
  case FR_WRITE_PROTECTED:
  case FR_LOCKED:
    return Result::Denied;
  case FR_INVALID_NAME:
    return Result::Invalid;
  default:
    return Result::Error;
  }
}

/** @brief A path on the card with the card's volume, as FatFs takes it. */
class FatPath {
public:
  /**
   * @brief Puts the volume in front of a path.
   * @param path The path on the card, from its root; empty for the root.
   */
  explicit FatPath(std::string_view path) : m_bFits(card::VolumePath(path, m_Text) != 0) {}

  /**
   * @brief Whether the path fit.
   * @return `true` if it did; `false` if it is longer than `kPathBytes` with
   *         its volume and NUL, and the calls then answer `Result::Invalid`
   *         without asking FatFs.
   */
  [[nodiscard]] bool Fits() const { return m_bFits; }

  /**
   * @brief The path for FatFs.
   * @return It, with its NUL; empty if it didn't fit.
   */
  [[nodiscard]] const char *CString() const { return m_Text.data(); }

private:
  /// The path and its NUL, `kPathBytes` of room; all `0` at the start.
  std::array<char, kPathBytes> m_Text{};
  /// Whether it fit, from the constructor.
  bool m_bFits;
};

/**
 * @brief An entry as FatFs found it, in our terms.
 * @param info FatFs's, as `f_stat()` or `f_readdir()` filled it.
 * @param entry Where it goes: its name cut to `kNameLengthMax`, its size,
 *        whether it is a folder, and its time.
 */
void ToEntry(const FILINFO &info, Entry &entry) {
  const std::string_view name{std::data(info.fname)};
  const std::size_t length = std::min(name.size(), kNameLengthMax);
  std::copy_n(name.begin(), length, entry.name.begin());
  entry.name.at(length) = '\0';
  entry.size = static_cast<std::uint32_t>(info.fsize);
  entry.folder = (static_cast<unsigned>(info.fattrib) & static_cast<unsigned>(AM_DIR)) != 0;
  entry.modified = FromFatStamp({.date = info.fdate, .time = info.ftime});
}

/**
 * @brief Makes one FatFs call where `RunOnCardCore()` runs it: on core 3 for core 0 once the emulator runs, so
 *        core 0 never spins in FatFs's volume lock while core 1 holds the card.
 * @param call The call, which returns FatFs's result; what it reads stays on the caller's stack until it returns.
 * @return What it returned.
 */
template <typename Call>
FRESULT OnCardCore(Call call) {
  return EvaluateOnCardCore<FRESULT>(call);
}

}  // namespace

Result Mount(FATFS &file_system, Device device) {
  s_pVolume = VolumeOf(device);
  const FatPath root{std::string_view{}};
  const Result result = ResultOf(OnCardCore([&] { return f_mount(&file_system, root.CString(), kMountNow); }));
  if (result != Result::Ok) {
    static_cast<void>(OnCardCore([&] { return f_mount(nullptr, root.CString(), kMountLater); }));  // Unregistering a registered volume can't fail.
    return result;
  }
#if PRVSLY_TEST_API
  TheHold().file_system = &file_system;
#endif
  return ResultOf(OnCardCore([&] { return f_chdrive(root.CString()); }));
}

const char *Volume() { return s_pVolume; }

File::~File() {
  if (m_bOpen) {
    static_cast<void>(Close());  // Nobody is left to tell.
  }
}

Result File::Open(std::string_view path, Mode mode) {
  if (m_bOpen) {
    static_cast<void>(Close());  // The file asked for next is what matters.
  }
  const FatPath fat_path{path};
  if (!fat_path.Fits()) {
    return Result::Invalid;
  }
  const Result result = ResultOf(OnCardCore([&] { return f_open(&m_File, fat_path.CString(), OpenMode(mode)); }));
  m_bOpen = result == Result::Ok;
  return result;
}

Result File::Read(std::span<char> buffer, std::size_t &read) {
  read = 0;
  if (!m_bOpen) {
    return Result::Invalid;
  }
  UINT count = 0;
  const UINT wanted = static_cast<UINT>(std::min<std::size_t>(buffer.size(), std::numeric_limits<UINT>::max()));
  const Result result = ResultOf(OnCardCore([&] { return f_read(&m_File, buffer.data(), wanted, &count); }));
  read = count;
  return result;
}

Result File::Write(std::span<const char> bytes) {
  if (!m_bOpen) {
    return Result::Invalid;
  }
  if (bytes.size() > std::numeric_limits<UINT>::max()) {
    return Result::Invalid;
  }
  UINT count = 0;
  const Result result = ResultOf(OnCardCore([&] { return f_write(&m_File, bytes.data(), static_cast<UINT>(bytes.size()), &count); }));
  if (result != Result::Ok) {
    return result;
  }
  return count == bytes.size() ? Result::Ok : Result::Error;
}

Result File::Seek(std::uint64_t offset) { return m_bOpen ? ResultOf(OnCardCore([&] { return f_lseek(&m_File, static_cast<FSIZE_t>(offset)); })) : Result::Invalid; }

std::uint32_t File::Size() const { return m_bOpen ? static_cast<std::uint32_t>(f_size(&m_File)) : 0; }

bool File::AtEnd() const { return !m_bOpen || f_eof(&m_File) != 0; }

Result File::Sync() { return m_bOpen ? ResultOf(OnCardCore([&] { return f_sync(&m_File); })) : Result::Invalid; }

Result File::Close() {
  if (!m_bOpen) {
    return Result::Invalid;
  }
  m_bOpen = false;
  return ResultOf(OnCardCore([&] { return f_close(&m_File); }));
}

Result Stat(std::string_view path, Entry *entry) {
  const FatPath fat_path{path};
  if (!fat_path.Fits()) {
    return Result::Invalid;
  }
  FILINFO info{};
  const Result result = ResultOf(OnCardCore([&] { return f_stat(fat_path.CString(), &info); }));
  if (result == Result::Ok && entry != nullptr) {
    ToEntry(info, *entry);
  }
  return result;
}

Result Rename(std::string_view from, std::string_view to) {  // NOLINT(bugprone-easily-swappable-parameters): from and to, in std::rename()'s order
  const FatPath old_path{from};
  const FatPath new_path{to};
  if (!old_path.Fits() || !new_path.Fits()) {
    return Result::Invalid;
  }
  const FRESULT result = OnCardCore([&] { return f_rename(old_path.CString(), new_path.CString()); });
  if (result == FR_LOCKED) {
    // Circle's logger takes printf-style arguments only, and the paths are NUL-terminated by `FatPath`.
    CLogger::Get()->Write(kCardLogSource, LogWarning, "Not renaming %s to %s: it is open", old_path.CString(),  // NOLINT(cppcoreguidelines-pro-type-vararg): see above
                          new_path.CString());
  }
  return ResultOf(result);
}

Result Remove(std::string_view path) {
  const FatPath fat_path{path};
  if (!fat_path.Fits()) {
    return Result::Invalid;
  }
  const FRESULT result = OnCardCore([&] { return f_unlink(fat_path.CString()); });
  if (result == FR_LOCKED) {
    // As in `Rename()`.
    CLogger::Get()->Write(kCardLogSource, LogWarning, "Not removing %s: it is open", fat_path.CString());  // NOLINT(cppcoreguidelines-pro-type-vararg): see Rename()
  }
  return ResultOf(result);
}

std::optional<std::uint32_t> BootloaderWord(const char *name) {
  const CDeviceTreeBlob *tree = CMachineInfo::Get()->GetDTB();
  if (tree == nullptr) {
    return std::nullopt;
  }
  const TDeviceTreeNode *node = tree->FindNode(kBootloaderNode);
  if (node == nullptr) {
    return std::nullopt;
  }
  const TDeviceTreeProperty *property = tree->FindProperty(node, name);
  if (property == nullptr || tree->GetPropertyValueLength(property) != sizeof(std::uint32_t)) {
    return std::nullopt;
  }
  return tree->GetPropertyValueWord(property, 0);
}

Result MakeFolder(std::string_view path) {
  const auto result = CreateFolder(path);
  return result == Result::Exists ? Result::Ok : result;
}

Result CreateFolder(std::string_view path) {
  const FatPath fat_path{path};
  if (!fat_path.Fits()) {
    return Result::Invalid;
  }
  const FRESULT result = OnCardCore([&] { return f_mkdir(fat_path.CString()); });
  return ResultOf(result);
}

Result List(std::string_view path, ListVisitor &visitor) {
  const FatPath fat_path{path};
  if (!fat_path.Fits()) {
    return Result::Invalid;
  }
  DIR folder{};
  Result result = ResultOf(OnCardCore([&] { return f_opendir(&folder, fat_path.CString()); }));
  if (result != Result::Ok) {
    return result;
  }
  FILINFO info{};
  Entry entry;
  for (;;) {
    result = ResultOf(OnCardCore([&] { return f_readdir(&folder, &info); }));
    if (result != Result::Ok || info.fname[0] == '\0') {
      break;
    }
    const std::string_view name{std::data(info.fname)};
    if (name == kSelf || name == kParent) {
      continue;
    }
    ToEntry(info, entry);
    if (!visitor.Visit(entry)) {
      break;
    }
  }
  static_cast<void>(OnCardCore([&] { return f_closedir(&folder); }));  // The listing is read; nothing is left to tell.
  return result;
}

Result FreeSpace(Space &space) {
  const FatPath root{std::string_view{}};
  DWORD free_clusters = 0;
  FATFS *file_system = nullptr;
  const Result result = ResultOf(OnCardCore([&] { return f_getfree(root.CString(), &free_clusters, &file_system); }));
  if (result != Result::Ok || file_system == nullptr) {
    return result == Result::Ok ? Result::Error : result;
  }
#if FF_MAX_SS != FF_MIN_SS
  const std::uint64_t sector_bytes = file_system->ssize;
#else
  const std::uint64_t sector_bytes = FF_MAX_SS;
#endif
  const std::uint64_t cluster_bytes = std::uint64_t{file_system->csize} * sector_bytes;
  const std::uint64_t clusters = file_system->n_fatent > kReservedClusters ? file_system->n_fatent - kReservedClusters : 0;
  space.total_kb = clusters * cluster_bytes / kBytesPerKb;
  space.free_kb = std::uint64_t{free_clusters} * cluster_bytes / kBytesPerKb;
  return Result::Ok;
}

std::size_t VolumePath(std::string_view path, std::span<char> out) { return prvsly::VolumePath(s_pVolume, path, out); }

#if PRVSLY_TEST_API
bool RequestHold(std::uint32_t ms) {
  std::uint32_t none = 0;
  return TheHold().ms.compare_exchange_strong(none, ms, std::memory_order_acq_rel);
}

void HoldIfRequested() {
  Hold &hold = TheHold();
  const std::uint32_t ms = hold.ms.exchange(0, std::memory_order_acq_rel);
  if (ms == 0 || hold.file_system == nullptr) {
    return;
  }
  // The lock every FatFs call of the volume takes first (`lock_volume()` in FatFs's `ff.c`), by the number FatFs
  // gives it, so every other core's call of the card waits as it would for a long read.
  const int volume = hold.file_system->ldrv;
  static_cast<void>(ff_mutex_take(volume));  // Circle's lock waits until it is free and always answers 1.
  CTimer::SimpleMsDelay(ms);
  ff_mutex_give(volume);
}
#endif

}  // namespace prvsly::card
