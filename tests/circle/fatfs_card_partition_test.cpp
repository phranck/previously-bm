/**
 * @file fatfs_card_partition_test.cpp
 * @brief Tests that Circle's FatFs, as the board's options build it, mounts the card `GrowCardPartition()` grew
 *        (`core/storage/card_partition.hpp`), and every card a grow stopped part way leaves.
 *
 * The card is in memory (`core/storage/memory_card.hpp`), laid out as the release's card image, and FatFs reaches it
 * through the disk layer below as the volume `"SD:"`, through the MBR as on the Pi. A file written before the grow
 * reads back the same after it and after every stopped grow; the grown volume counts the card's clusters and holds a
 * file larger than the free room before.
 *
 * The boot file tests also interrupt FatFs at each disk write, then remount without its cached state.
 * They test file isolation only, never the Pi's choice of a boot partition.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include <ff.h>

#include <diskio.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

#include "core/storage/card_partition.hpp"
#include "core/storage/emmc_runtime.hpp"
#include "core/storage/little_endian.hpp"
#include "core/storage/memory_card.hpp"
#include "core/testing/check.hpp"
#include "tests/circle/boot_trial_mapping.hpp"

namespace {

using prvsly::CardGrowth;
using prvsly::kCardSectorBytes;
using prvsly::test::Check;
using prvsly::test::MemoryCard;

/// The test's name in its output.
constexpr const char *kName = "FatFs card partition";
/// The volume, as the kernel names the SD card's.
constexpr const char *kVolume = "SD:";
/// The file written before the grow.
constexpr const char *kKept = "SD:/kept.img";
/// The file written after it.
constexpr const char *kLarge = "SD:/large.img";
/// The image's file system, from the partition's start: `70000` sectors, so FatFs counts more than `65525`
/// clusters of one sector and reads it as FAT32.
constexpr std::uint32_t kImageSectors = 70000;
/// Each FAT's sectors: `2048`, entries for `262142` clusters.
constexpr std::uint32_t kFatSectors = 2048;
/// The layout `FormatMemoryCard()` gives by default: the partition from sector `8192`, `32` reserved sectors.
constexpr prvsly::test::MemoryCardLayout kDefaults{};
/// The card: the partition's start, the image, and `100000` sectors more.
constexpr std::uint64_t kCardSectors = kDefaults.partition_first + kImageSectors + 100000;
/// The clusters of the grown card, one sector each: the partition, less the reserved sectors and both FATs.
constexpr std::uint64_t kGrownClusters = kCardSectors - kDefaults.partition_first - kDefaults.reserved - 2 * kFatSectors;
/// The file kept through the grow: `1048576` bytes.
constexpr std::size_t kKeptBytes = 1048576;
/// The file written after the grow: `40000000` bytes, more than the image's free room of about 34 MB.
constexpr std::size_t kLargeBytes = 40000000;
/// The step of the pattern the files hold: each byte is its place times this, so a moved cluster shows.
constexpr std::size_t kPatternStep = 7;
/// `f_mount()`'s option to mount now.
constexpr BYTE kMountNow = 1;

/** @brief The card FatFs's disk layer reaches; the tests set it before each mount. */
MemoryCard *g_card = nullptr;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): FatFs's C disk layer has no context

/**
 * @brief The pattern a file holds.
 * @param bytes Its length.
 * @return Its bytes.
 */
std::vector<BYTE> Pattern(std::size_t bytes) {
  std::vector<BYTE> pattern(bytes);
  for (std::size_t index = 0; index < bytes; ++index) {
    pattern[index] = static_cast<BYTE>(index * kPatternStep);
  }
  return pattern;
}

/**
 * @brief Writes a file with the pattern.
 * @param path Its path.
 * @param bytes Its length.
 * @return Whether all of it was written.
 */
bool WriteFile(const char *path, std::size_t bytes) {
  const std::vector<BYTE> pattern = Pattern(bytes);
  FIL file{};
  UINT written = 0;
  const bool ok = f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK &&
                  f_write(&file, pattern.data(), static_cast<UINT>(bytes), &written) == FR_OK && written == bytes;
  return f_close(&file) == FR_OK && ok;
}

/**
 * @brief Whether a file holds the pattern.
 * @param path Its path.
 * @param bytes Its length.
 * @return Whether it was read and holds it.
 */
bool HoldsPattern(const char *path, std::size_t bytes) {
  std::vector<BYTE> read(bytes);
  FIL file{};
  UINT got = 0;
  const bool ok = f_open(&file, path, FA_READ) == FR_OK &&
                  f_size(&file) == bytes && f_read(&file, read.data(), static_cast<UINT>(bytes), &got) == FR_OK && got == bytes;
  return f_close(&file) == FR_OK && ok && read == Pattern(bytes);
}

/**
 * @brief Mounts a card as `"SD:"`.
 * @param card The card.
 * @param volume FatFs's work area for it.
 * @return Whether FatFs mounted it.
 */
bool Mount(MemoryCard &card, FATFS &volume) {
  g_card = &card;
  return f_mount(&volume, kVolume, kMountNow) == FR_OK;
}

/** @brief Unmounts `"SD:"`. */
void Unmount() { static_cast<void>(f_mount(nullptr, kVolume, 0)); }

/**
 * @brief The clusters the mounted volume holds, and how many of them are free.
 * @param free Where the free ones go.
 * @return The clusters; `0` if FatFs can't say.
 */
DWORD Clusters(DWORD &free) {
  FATFS *volume = nullptr;
  if (f_getfree(kVolume, &free, &volume) != FR_OK) {
    return 0;
  }
  return volume->n_fatent - 2;
}

/**
 * @brief A card laid out as the image, with `kKept` written on it.
 * @return The card; `std::nullopt` if FatFs did not mount it or write the file.
 */
std::optional<MemoryCard> ImageWithFile() {
  MemoryCard card(kCardSectors);
  prvsly::test::FormatMemoryCard(card, {.partition_sectors = kImageSectors, .fat_sectors = kFatSectors});
  FATFS volume{};
  const bool ok = Mount(card, volume) && WriteFile(kKept, kKeptBytes);
  Unmount();
  return ok ? std::optional<MemoryCard>{card} : std::nullopt;
}

/** @brief Checks the grown card: FatFs mounts it, counts the card's clusters, and holds both files. */
void TestGrown() {
  std::optional<MemoryCard> card = ImageWithFile();
  Check(card.has_value(), kName, "FatFs mounts the image and writes a file on it");
  if (!card.has_value()) {
    return;
  }
  FATFS volume{};
  DWORD free_before = 0;
  const DWORD clusters_before = Mount(*card, volume) ? Clusters(free_before) : 0;
  Unmount();
  Check(prvsly::GrowCardPartition(*card).growth == CardGrowth::Grown, kName, "the card grows");
  DWORD free_after = 0;
  const bool mounted = Mount(*card, volume);
  const DWORD clusters_after = mounted ? Clusters(free_after) : 0;
  Check(mounted && clusters_after == kGrownClusters && clusters_after > clusters_before, kName,
        "FatFs mounts the grown card and counts its new clusters");
  Check(free_after == free_before + (clusters_after - clusters_before), kName, "and counts them free");
  Check(free_before * kCardSectorBytes < kLargeBytes && WriteFile(kLarge, kLargeBytes) &&
            HoldsPattern(kLarge, kLargeBytes),
        kName, "a file larger than the image's free room is written and read back");
  Check(HoldsPattern(kKept, kKeptBytes), kName, "the file written before the grow reads back the same");
  Unmount();
}

/** @brief Checks every card a grow stopped after one of its writes leaves, and the grow after it. */
void TestStopped() {
  std::optional<MemoryCard> whole = ImageWithFile();
  if (!whole.has_value()) {
    return;
  }
  const unsigned before = whole->Writes();
  static_cast<void>(prvsly::GrowCardPartition(*whole));
  const unsigned writes = whole->Writes() - before;
  bool mounts = true;
  bool finishes = true;
  for (unsigned allowed = 0; allowed < writes; ++allowed) {
    std::optional<MemoryCard> card = ImageWithFile();
    if (!card.has_value()) {
      mounts = false;
      break;
    }
    card->StopAfter(allowed);
    static_cast<void>(prvsly::GrowCardPartition(*card));
    card->StopAfter(std::nullopt);
    FATFS volume{};
    DWORD free = 0;
    mounts = mounts && Mount(*card, volume) && Clusters(free) != 0 && HoldsPattern(kKept, kKeptBytes);
    Unmount();
    finishes = finishes && prvsly::GrowCardPartition(*card).growth != CardGrowth::Failed && Mount(*card, volume) &&
               Clusters(free) == kGrownClusters &&
               HoldsPattern(kKept, kKeptBytes);
    Unmount();
  }
  Check(writes != 0, kName, "the grow writes");
  Check(mounts, kName, "after a grow stopped after any of its writes, FatFs mounts the card and the file reads back");
  Check(finishes, kName, "the next grow ends with the card's clusters and the file as before");
}

/// Files that must agree at boot, including an overlay in a subdirectory.
constexpr std::array kBootFiles{"start4.elf", "fixup4.dat", "armstub8-rpi4.bin", "bcm2711-rpi-4-b.dtb", "bcm2712-rpi-5-b.dtb",
                                "bcm2712-rpi-500.dtb", "overlays/bcm2712d0.dtbo", "config.txt", "previously-pi4.img", "previously-pi5.img"};
/// The root and a separate staging folder, with no switch between them.
constexpr const char *kRoot = "SD:/";
constexpr const char *kStaging = "SD:/candidate/";
/// Distinct generations, both with full and partial sectors.
constexpr std::size_t kOldBytes = kCardSectorBytes + 1;
constexpr std::size_t kNewBytes = 2 * kCardSectorBytes + 1;

/**
 * @brief Writes or verifies a generation, varying the length per file to detect a mix-up.
 * @param folder The root or the staging folder.
 * @param bytes The first file's length.
 * @param operation The write or readback check.
 * @return Whether all files passed.
 */
bool BootSet(const char *folder, std::size_t bytes, bool (*operation)(const char *, std::size_t)) {
  for (const char *name : kBootFiles) {
    const std::string path = std::string{folder} + name;
    if (!operation(path.c_str(), bytes)) {
      return false;
    }
    ++bytes;
  }
  return true;
}

/**
 * @brief Checks whether the old set stays readable across all interrupted writes.
 * @param original The formatted card with the old set.
 * @param folder Where the candidate is written.
 * @return Whether the entire old set survived every cut.
 */
bool SurvivesCuts(const MemoryCard &original, const char *folder) {
  MemoryCard complete = original;
  FATFS volume{};
  Check(Mount(complete, volume) && BootSet(folder, kNewBytes, WriteFile), kName, "a complete candidate can be written");
  Unmount();
  const unsigned writes = complete.Writes() - original.Writes();
  Check(writes > 0 && Mount(complete, volume) && BootSet(folder, kNewBytes, HoldsPattern), kName, "the complete candidate reads back");
  Unmount();
  bool survived = true;
  bool reached = true;
  for (unsigned allowed = 0; allowed < writes; ++allowed) {
    MemoryCard cut = original;
    if (!Mount(cut, volume)) {
      reached = false;
      Unmount();
      break;
    }
    cut.StopAfter(allowed);
    static_cast<void>(BootSet(folder, kNewBytes, WriteFile));
    Unmount();
    reached = reached && cut.Writes() - original.Writes() == allowed;
    cut.StopAfter(std::nullopt);
    FATFS fresh{};
    const bool intact = Mount(cut, fresh) && BootSet(kRoot, kOldBytes, HoldsPattern);
    Unmount();
    survived = survived && intact;
  }
  Check(reached, kName, "every requested write boundary was reached");
  return survived;
}

/** @brief A direct overwrite can lose the old set. Staging elsewhere must preserve it at every write boundary. */
void TestBootFileCuts() {
  MemoryCard card(kCardSectors);
  prvsly::test::FormatMemoryCard(card, {.partition_sectors = kImageSectors, .fat_sectors = kFatSectors});
  FATFS volume{};
  const bool ready = Mount(card, volume) && f_mkdir("SD:/overlays") == FR_OK && f_mkdir("SD:/candidate") == FR_OK &&
                     f_mkdir("SD:/candidate/overlays") == FR_OK && BootSet(kRoot, kOldBytes, WriteFile);
  Unmount();
  Check(ready, kName, "the original boot set is on the card");
  if (ready) {
    Check(!SurvivesCuts(card, kRoot), kName, "a cut during an in-place update loses the old boot set");
    Check(SurvivesCuts(card, kStaging), kName, "after each interrupted staging write the original boot files read back");
  }
}

prvsly::emmc::Region second{};
/// Mount the release and the new bounded FAT32 volume at the same time.
void TestEmmc() {
  using namespace prvsly;
  constexpr unsigned start = 3584 * emmc::unit;
  MemoryCard card(start + 512 * emmc::unit);
  test::FormatMemoryCard(card, {8192, start - 8192, 64, 8192, 524288});
  auto m = card.At(0);
  PutLittleEndian(m, 440, 0x50525653U);
  PutLittleEndian(m, 446, 0xffffff00U);
  PutLittleEndian(m, 450, 0xffffff0cU);
  auto b = card.At(8192);
  PutLittleEndian(b, 67, 0x50525653U);
  Check(card.Write(0,m) && card.Write(8192,b) && card.Write(8198,b), kName, "release geometry");
  FATFS first{}, data{};
  Check(Mount(card,first) && WriteFile(kKept,kKeptBytes), kName, "boot file");
  auto p = emmc::Inspect(card).Offer(0,0,0).value();
  Check(emmc::Apply(card,p,0),kName,"create FAT32");
  second = p.Partition();
  constexpr auto path = "SD2:/second.dd";
  Check(f_mount(&data,"SD2:",1)==FR_OK && WriteFile(path,kKeptBytes),kName,"write SD2 image");
  Check(f_mount(nullptr,"SD2:",0)==FR_OK && f_mount(&data,"SD2:",1)==FR_OK &&
        HoldsPattern(path,kKeptBytes) && HoldsPattern(kKept,kKeptBytes) &&
        emmc::Inspect(card).state==emmc::State::Ready,kName,"both files survive remount");
  static_cast<void>(f_mount(nullptr,"SD2:",0));
  Unmount();
}

/// Import only the fresh Python fixture through read-only stdin. All FatFs writes stay in MemoryCard.
bool LoadTrial(MemoryCard &card) {
  std::array<std::uint8_t, 128 * kCardSectorBytes> bytes{};
  for (std::uint64_t at = 0; at < card.Sectors(); at += bytes.size() / kCardSectorBytes) {
    if (std::fread(bytes.data(), 1, bytes.size(), stdin) != bytes.size() ||
        (!std::ranges::all_of(bytes, [](auto byte) { return byte == 0; }) && !card.Write(at, bytes))) {
      return false;
    }
  }
  return true;
}

bool Present(const char *path) {
  FILINFO info{};
  return f_stat(path, &info) == FR_OK;
}

namespace trial = prvsly::trial;
trial::Volumes *g_trial = nullptr;  // Serial FatFs disk callbacks during the isolated fixture only.

/// Parse the full argument without truncation or accepting a numeric prefix.
std::uint64_t Number(std::string_view text) {
  std::uint64_t result{};
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end ? result : 0;
}

std::string Prefix(const char *path, bool whole = false) {
  FIL file{};
  if (f_open(&file, path, FA_READ) != FR_OK) {
    return {};
  }
  std::array<char, 128> buffer{};
  UINT got = 0;
  const bool ok = f_read(&file, buffer.data(), buffer.size(), &got) == FR_OK && (!whole || f_size(&file) == got);
  return f_close(&file) == FR_OK && ok ? std::string(buffer.data(), got) : std::string{};
}

std::string ReadSelector() {
  FATFS selector{};
  const bool mounted = f_mount(&selector, "SD:", 1) == FR_OK && selector.volbase == 0;
  const auto content = mounted ? Prefix("SD:/autoboot.txt", true) : std::string{};
  Unmount();
  return content;
}

void DetachTrial() {
  Unmount();
  static_cast<void>(f_mount(nullptr, "USB:", 0));
}

bool MountPair(FATFS &boot, FATFS &data) {
  return f_mount(&boot, "SD:", 1) == FR_OK && boot.volbase == 0 && Present("SD:/config.txt") &&
         !Present("SD:/previous.cfg") && f_mount(&data, "USB:", 1) == FR_OK && data.volbase == 0 &&
         Present("USB:/previous.cfg") && !Present("USB:/config.txt");
}

void TestRejected(MemoryCard &card, trial::Volumes &volumes, trial::Identity expected, trial::BootReport report) {
  const auto before = card.Writes();
  trial::Sector bytes{};
  const auto refused = [&](trial::BootReport input, unsigned normal) {
    return !volumes.Bind(expected, input, normal, ReadSelector, [] { return true; }) &&
           !volumes.Write(trial::kData, 0, bytes) && !volumes.Read(trial::kBoot, 0, bytes);
  };
  const unsigned normal = report.partition.value();
  Check(!volumes.Bind({}, {{}, normal, 0}, normal, ReadSelector, [] { return true; }) &&
            refused({{}, normal, 0}, normal) && refused({{expected.device, expected.instance + 1}, normal, 0}, normal) &&
            refused({{expected.device + 1, expected.instance}, normal, 0}, normal), kName, "missing or different device identity is refused");
  Check(refused({expected, {}, 0}, normal) && refused({expected, normal, {}}, normal) &&
            refused({expected, normal, 2}, normal) && refused({expected, normal, 1}, normal) &&
            refused({expected, 5 - normal, 0}, normal) && refused({expected, 0xffffffffU, 0}, normal) &&
            refused({expected, 4, 0}, 4) && refused({expected, 5 - normal, 0}, 5 - normal), kName,
        "both boot properties and their agreement with the actual selector are mandatory");
  Check(!volumes.Bind(expected, report, normal, [] { return std::string{}; }, [] { return true; }) &&
            !volumes.Bind(expected, report, normal, ReadSelector, [] { return false; }) && !volumes.Write(trial::kData, 0, bytes) &&
            card.Writes() == before, kName, "a failed role probe never enables data writes");

  for (const auto sector : {0U, trial::kFirst, trial::kFirst + trial::kLength, trial::kFirst + 2 * trial::kLength,
                            trial::kFirst + 3 * trial::kLength}) {
    const auto saved = card.At(sector);
    auto damaged = saved;
    prvsly::PutLittleEndian(damaged, sector == 0 ? 486 : 32, 0xffffffffU);
    const bool corrupted = card.Write(sector, damaged) && (!sector || card.Write(sector + 6, damaged));
    const auto writes = card.Writes();
    const bool denied = refused(report, normal) && card.Writes() == writes;
    const bool restored = card.Write(sector, saved) && (!sector || card.Write(sector + 6, saved));
    Check(corrupted && denied && restored, kName,
          "an overflowing partition or invalid boot record leaves both windows closed");
  }
  MemoryCard short_card(trial::kCapacity - 1);
  Check(!trial::Geometry(short_card), kName, "device capacity must match the complete layout");
  MemoryCard failed = card;
  failed.FailReadsOf(trial::kFirst + 6);
  Check(!trial::Geometry(failed), kName, "unreadable backup geometry prevents binding");
}

void TestPair(MemoryCard &card, trial::Volumes &volumes, trial::Identity expected, trial::BootReport report, unsigned normal) {
  FATFS boot{}, data{};
  const auto before = card.Writes();
  const bool bound = volumes.Bind(expected, report, normal, ReadSelector, [&] {
    const auto label = *report.tryboot ? "candidate" : "active";
    return !volumes.Writable(trial::kData) && MountPair(boot, data) &&
           Prefix("SD:/previously-pi4.img").starts_with(std::string{"previously-pi4.img"} + label) &&
           Prefix("SD:/previously-pi5.img").starts_with(std::string{"previously-pi5.img"} + label) &&
           Prefix("USB:/previous.cfg", true) == "[Boot]\nnBootDevice = 1\n";
  });
  Check(bound && card.Writes() == before, kName, "the selector and both roles were checked before the first write");
  if (!bound) {
    DetachTrial();
    return;
  }
  LBA_t count{};
  Check(disk_ioctl(trial::kData, GET_SECTOR_COUNT, &count) == RES_OK && count == trial::kLength &&
            disk_ioctl(1, GET_SECTOR_COUNT, &count) == RES_NOTRDY && disk_status(1) == STA_NOINIT,
        kName, "the data drive reports only its own extent and SD2 is unavailable");
  trial::Sector bytes{};
  constexpr auto last = trial::kLength - 1;
  constexpr auto huge = std::numeric_limits<std::uint64_t>::max();
  Check(volumes.Fits(trial::kBoot, last, 1) && volumes.Fits(trial::kData, last, 1) && !volumes.Fits(trial::kData, last, 2) &&
            !volumes.Fits(trial::kBoot, huge, 1) && !volumes.Fits(trial::kData, 0, huge) && !volumes.Fits(trial::kData, 0, 0) &&
            !volumes.Read(1, 0, bytes) && !volumes.Write(1, 0, bytes) && !volumes.Write(trial::kBoot, 0, bytes) &&
            !volumes.Write(trial::kData, huge, bytes) && !volumes.Write(trial::kData, trial::kLength, bytes) &&
            !volumes.Write(trial::kData, 0, std::span{bytes}.first(1)) && card.Writes() == before, kName,
        "no wraparound, partial sectors, SD2 access or writes to the boot generation");
  Check(disk_read(trial::kBoot, bytes.data(), last, 2) == RES_PARERR &&
            disk_write(trial::kData, bytes.data(), 0, std::numeric_limits<UINT>::max()) == RES_PARERR &&
            disk_write(trial::kData, bytes.data(), last, 2) == RES_PARERR && card.Writes() == before,
        kName, "FatFs requests are bounded before constructing the transfer span");
  FIL blocked{};
  Check(f_open(&blocked, "SD:/blocked", FA_CREATE_NEW | FA_WRITE) == FR_WRITE_PROTECTED, kName, "FatFs sees the boot volume as read-only");
  const auto snapshot = card.Written();
  constexpr auto proof = "USB:/proof.bin";
  const bool wrote = WriteFile(proof, 1025);
  DetachTrial();
  Check(wrote && MountPair(boot, data) && HoldsPattern(proof, 1025) && !Present("SD:/proof.bin"), kName,
        "a file persists only on the explicit data volume across a fresh mount");
  DetachTrial();
  const auto boundary = trial::kFirst + 3 * trial::kLength;
  Check(card.Writes() > before && std::equal(snapshot.begin(), snapshot.lower_bound(boundary),
                                             card.Written().begin(), card.Written().lower_bound(boundary)),
        kName, "every sector before the data partition stays unchanged");
  Check(!volumes.Bind(expected, {}, normal, ReadSelector, [] { return true; }) && !volumes.Write(trial::kData, 0, bytes),
        kName, "a failed rebind revokes a previous grant");
}

void TestTrial(char **args) {
  struct stat observed{};
  constexpr std::uint64_t sectors = trial::kCapacity;
  MemoryCard card(sectors);
  if (fstat(STDIN_FILENO, &observed) != 0 || !S_ISREG(observed.st_mode) || observed.st_size != sectors * kCardSectorBytes) {
    Check(false, kName, "a complete regular trial image is required");
    return;
  }
  const trial::Identity expected{Number(args[0]), Number(args[1])};
  const trial::Identity actual{static_cast<std::uint64_t>(observed.st_dev), static_cast<std::uint64_t>(observed.st_ino)};
  const auto value = Number(args[2]);
  if ((value != 2 && value != 3) || !expected.device || !expected.instance || actual != expected) {
    Check(false, kName, "fixture identity or expected boot partition mismatch");
    return;
  }
  if (!LoadTrial(card)) {
    Check(false, kName, "the verified fixture must load completely");
    return;
  }
  FATFS automatic{};
  Check(Mount(card, automatic) && automatic.volbase == trial::kFirst && Present("SD:/autoboot.txt") &&
            !Present("SD:/config.txt") && !Present("SD:/previous.cfg"), kName,
        "an unqualified device mount reaches only the selector");
  Unmount();
  const auto normal = static_cast<unsigned>(value);
  trial::Volumes volumes(card);
  g_trial = &volumes;
  TestRejected(card, volumes, expected, {actual, normal, 0});
  TestPair(card, volumes, expected, {actual, normal, 0}, normal);
  TestPair(card, volumes, expected, {actual, 5 - normal, 1}, normal);
  g_trial = nullptr;
  g_card = nullptr;
}

}  // namespace

/**
 * @brief Runs the checks.
 * @return `0` when every check passed, `1` otherwise.
 */
int main(int argc, char **argv) {
  if (argc != 1) {
    if (argc != 5 || std::string_view{argv[1]} != "--trial") {
      return 2;
    }
    TestTrial(argv + 2);
    return prvsly::test::Finish();
  }
  TestGrown();
  TestStopped();
  TestBootFileCuts();
  TestEmmc();
  return prvsly::test::Finish();
}

extern "C" {

/** @brief Report the same availability and protection at initialization and during I/O. */
DSTATUS disk_initialize(BYTE drive) { return disk_status(drive); }

/** @brief A trial exposes only the assigned logical drives and protects boot files. */
DSTATUS disk_status(BYTE drive) {
  if (!g_trial) return 0;
  if (!g_trial->Region(drive).length) return STA_NOINIT;
  return g_trial->Writable(drive) ? 0 : STA_PROTECT;
}

/**
 * @brief Reads sectors of the card.
 * @param buff Where they go.
 * @param sector The first.
 * @param count How many.
 * @return `RES_OK`, or `RES_ERROR` where the card fails.
 */
DRESULT disk_read(BYTE drive, BYTE *buff, LBA_t sector, UINT count) {
  if (g_trial) {
    if (!buff || !g_trial->Fits(drive, sector, count)) return RES_PARERR;
    return g_trial->Read(drive, sector, {buff, count * kCardSectorBytes}) ? RES_OK : RES_ERROR;
  }
  if (drive == 1) return prvsly::emmc::Read(*g_card, second, sector, {buff, count*kCardSectorBytes}) ? RES_OK : RES_ERROR;
  return g_card->Read(sector, std::span{buff, std::size_t{count} * kCardSectorBytes}) ? RES_OK : RES_ERROR;
}

/**
 * @brief Writes sectors of the card.
 * @param buff What to write.
 * @param sector The first.
 * @param count How many.
 * @return `RES_OK`, or `RES_ERROR` where the card fails.
 */
DRESULT disk_write(BYTE drive, const BYTE *buff, LBA_t sector, UINT count) {
  if (g_trial) {
    if (!buff || !g_trial->Fits(drive, sector, count)) return RES_PARERR;
    return g_trial->Write(drive, sector, {buff, count * kCardSectorBytes}) ? RES_OK : RES_ERROR;
  }
  if (drive == 1) return prvsly::emmc::Write(*g_card, second, sector, {buff, count*kCardSectorBytes}) ? RES_OK : RES_ERROR;
  return g_card->Write(sector, std::span{buff, std::size_t{count} * kCardSectorBytes}) ? RES_OK : RES_ERROR;
}

/** @brief Keep trial capacity queries inside the selected window. */
DRESULT disk_ioctl(BYTE drive, BYTE cmd, void *buff) {
  if (!g_trial) return RES_OK;
  const auto length = g_trial->Region(drive).length;
  if (!length) return RES_NOTRDY;
  if (cmd == CTRL_SYNC) return RES_OK;
  if (cmd != GET_SECTOR_COUNT || !buff) return RES_PARERR;
  *static_cast<LBA_t *>(buff) = length;
  return RES_OK;
}

/**
 * @brief Gives FatFs a block.
 * @param msize Its bytes.
 * @return The block.
 */
void *ff_memalloc(UINT msize) {
  return std::malloc(msize);  // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): FatFs's C interface returns a plain pointer, which it gives back with ff_memfree()
}

/**
 * @brief Takes a block back from FatFs.
 * @param mblock The block, or `nullptr`.
 */
void ff_memfree(void *mblock) {
  std::free(mblock);  // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): see ff_memalloc()
}

/** @brief A test runs on one thread, so the volume lock is nothing. @return `1`, made. */
int ff_mutex_create(int /*vol*/) { return 1; }

/** @brief There is no lock to delete. */
void ff_mutex_delete(int /*vol*/) {}

/** @brief The lock is always free. @return `1`, taken. */
int ff_mutex_take(int /*vol*/) { return 1; }

/** @brief There is no lock to give back. */
void ff_mutex_give(int /*vol*/) {}

/** @brief The files need no real time. @return `0`. */
DWORD get_fattime() { return 0; }

}  // extern "C"
