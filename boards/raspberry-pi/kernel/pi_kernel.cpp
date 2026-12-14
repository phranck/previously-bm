/**
 * @file pi_kernel.cpp
 * @brief The Pi's kernel: see `pi_kernel.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/pi_kernel.hpp"

#include "boards/raspberry-pi/admin/admin_start.hpp"
#include "boards/raspberry-pi/admin/first_start_card.hpp"
#include "boards/raspberry-pi/circle/card_core_call.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/core0_call.hpp"
#include "boards/raspberry-pi/circle/core_event.hpp"
#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "boards/raspberry-pi/gpio/scsi_led.hpp"
#include "boards/raspberry-pi/kernel/idle_wait.hpp"
#include "boards/raspberry-pi/kernel/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/log/log_destination.hpp"
#include "boards/raspberry-pi/network/link.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "boards/raspberry-pi/storage/card_devices.hpp"
#include "boards/raspberry-pi/storage/card_growth.hpp"
#include "core/cooling/fan_policy.hpp"
#include "core/cooling/fan_settings.hpp"
#include "core/settings/settings.h"
#include "core/settings/utcp_open.hpp"
#include "core/text/text_line.hpp"
#include "host/system.h"
#include "interface/admin-board/live_readings.hpp"

#include <circle/bcmpropertytags.h>
#include <circle/bcmwatchdog.h>
#include <circle/devicetreeblob.h>
#include <circle/machineinfo.h>
#include <circle/screen.h>
#include <circle/startup.h>
#include <circle/synchronize.h>
#include <circle_glue.h>

#if RASPPI >= 5
#include "boards/raspberry-pi/kernel/pi5_power_button.hpp"
#endif

#if PRVSLY_TEST_API
#include "boards/raspberry-pi/profiler/sampler.hpp"
#endif

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// The emulator's entry point, which runs on core 1, and its request to
// restart or switch off.
#include "emulator/previous/machine/next_machine.h"

namespace prvsly {

namespace {

/// The serial port's speed, in bits a second: `115200`, which a terminal on
/// GPIO14 and GPIO15 has to be set to.
constexpr unsigned kSerialBaud = 115200;
/// The IPI that wakes core 0 for a call from core 1. The profiler uses `IPI_USER`.
constexpr unsigned kCore0CallIpi = IPI_USER + 1;
/// The serial port on GPIO14/15, as on every board: Circle's device number
/// `0`, which is Circle's default on the Pi 4. Circle's default on the Pi 5
/// is the 3-pin debug connector, which the Pi 500 lacks (Circle,
/// `include/circle/serial.h`, `SERIAL_DEVICE_DEFAULT`).
constexpr unsigned kSerialGpio14 = 0;
/// The serial port takes its interrupt, not the FIQ, for its transmit
/// buffer: `FALSE`. Circle's Pi 5 driver takes the IRQ whatever it is told.
constexpr boolean kSerialUsesFiq = FALSE;
/// The longest `Kernel::DrainSerial()` waits for the serial port to send
/// what it holds: `500` ms, more than its full transmit buffer of
/// `SERIAL_BUF_SIZE`, 2048 bytes, takes at 115200 baud, about 180 ms.
constexpr std::chrono::milliseconds kSerialDrainLimit{500};
/// What `Kernel::DrainSerial()` hands the serial port to have it move its
/// buffer on: a byte it is given none of, since Circle's `Write()` needs a
/// buffer even for no bytes.
constexpr char kNoSerialBytes = '\0';
/// The settings file on the card, which the menu writes and which wins over
/// `cmdline.txt`: `"/previously.cfg"`, `PRVSLY_SETTINGS_FILE` in the card's
/// root. `StartCard()` loads it, and its saves go there.
constexpr const char *kSettingsFile = "/" PRVSLY_SETTINGS_FILE;
/// The log's name for a Compute Module's eMMC as the card's storage:
/// `"eMMC"` (`Kernel::OpenCard()`).
constexpr const char *kEmmcName = "eMMC";
/// The log's name for an SD card as the card's storage: `"SD card"`
/// (`Kernel::OpenCard()`).
constexpr const char *kSdCardName = "SD card";
/// The log's name for a USB stick or SSD as the card's storage:
/// `"USB drive"` (`Kernel::OpenCard()`).
constexpr const char *kUsbDriveName = "USB drive";
/// Circle's name for the first USB mass storage device, a block device:
/// `"umsd1"` (`lib/usb/usbmassdevice.cpp`), the device Circle's
/// `addon/fatfs/diskio.cpp` reads for the volume `card::kUsbVolume`.
constexpr const char *kUsbDriveDevice = "umsd1";
/// The device tree's node where the bootloader says how the Pi started:
/// `"/chosen/bootloader"` (Raspberry Pi documentation, "Device Trees,
/// overlays, and parameters", `/chosen/bootloader`).
constexpr const char *kBootloaderNode = "/chosen/bootloader";
/// Its property for the medium the Pi started from: `"boot-mode"`, one
/// 32-bit word holding a `BOOT_ORDER` value, such as `card::kBootModeUsbMsd`.
constexpr const char *kBootModeProperty = "boot-mode";
/// What a failed start names when the board's own storage comes first and
/// none of the card's storage opens: `"the SD card"`.
constexpr std::string_view kSdCardStep = "the SD card";
/// What it names when the board's own storage comes first and a storage
/// opens without a file system FatFs mounts: `"the SD card's file system"`.
constexpr std::string_view kSdCardFileSystemStep = "the SD card's file system";
/// What it names after a start from USB when none of the card's storage
/// opens: `"the USB drive"`.
constexpr std::string_view kUsbDriveStep = "the USB drive";
/// What it names after a start from USB when a storage opens without a
/// file system FatFs mounts: `"the USB drive's file system"`.
constexpr std::string_view kUsbDriveFileSystemStep = "the USB drive's file system";
/// The sectors of one MiB, in which the log gives the card's partition: `2048`.
constexpr std::uint64_t kSectorsPerMib = 1048576 / kCardSectorBytes;
/// The logger's text is copied to a new log file in pieces of this size:
/// `512` bytes, a buffer on the stack, until the logger has none left.
constexpr std::size_t kLogCopyBytes = 512;
/// The firmware's mailbox tag `RPI_FIRMWARE_NOTIFY_REBOOT`, `0x00030048`,
/// with no data (Linux, `include/soc/bcm2835/raspberrypi-firmware.h`).
/// `PowerOff()` sends it before the halt, as Linux does.
constexpr u32 kTagNotifyReboot = 0x00030048;

/// What a failed start says before the step that failed: `"Cannot start "`.
constexpr std::string_view kCannotStart = "Cannot start ";
/// What the screen says before that: `"Previously: "`, so the person at the
/// Pi knows which program speaks.
constexpr std::string_view kScreenPrefix = "Previously: ";
/// The screen's size for Circle's text output: `0` by `0`, the display's own
/// (`CScreenDevice`).
constexpr unsigned kDisplayOwnSize = 0;

/**
 * @brief Reads one word reported by the bootloader before any card is mounted.
 * @param name The property under `/chosen/bootloader`.
 * @return Its value or `std::nullopt` if absent or of the wrong length.
 */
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

/**
 * @brief The log's name for a storage of the card.
 * @param device The storage.
 * @return `kEmmcName`, `kUsbDriveName` or `kSdCardName`.
 */
const char *StorageName(card::Device device) {
  switch (device) {
  case card::Device::EmbeddedMmc:
    return kEmmcName;
  case card::Device::UsbDrive:
    return kUsbDriveName;
  case card::Device::SdCard:
    break;
  }
  return kSdCardName;
}

}  // namespace

bool Kernel::StartFailed(std::string_view step) {
  LogLine(kKernelLogSource, LogError) << kCannotStart << step;
  if (!m_bPictureStarted) {
    // Circle's text output takes the firmware's framebuffer, which nothing
    // holds yet; without a display it fails and the screen stays dark.
    static CScreenDevice screen(kDisplayOwnSize, kDisplayOwnSize);
    if (screen.Initialize()) {
      TextLine line;
      line << kScreenPrefix << kCannotStart << step << '\n';
      static_cast<void>(screen.Write(line.View().data(), line.View().size()));
    }
  }
  return false;
}

Kernel *Kernel::s_pThis = nullptr;

EmulatorCores::EmulatorCores(CMemorySystem *memory, Core1Beat &beat, PiCoreMeters &meters, Workers &workers,
                             const CoreTasks &tasks, LogDevice &log, admin::CachedBoard &live_board)
    : CMultiCoreSupport(memory), m_pBeat(&beat), m_pMeters(&meters), m_pWorkers(&workers), m_Tasks(tasks),
      m_pLog(&log), m_pLiveBoard(&live_board) {}

void EmulatorCores::Launch() {
  m_bLaunch.store(true, std::memory_order_release);
  WakeWaitingCores();
}

#if PRVSLY_TEST_API
void EmulatorCores::IPIHandler(unsigned nCore, unsigned nIPI) {
  if (!profiler::HandleIpi(nIPI)) {
    CMultiCoreSupport::IPIHandler(nCore, nIPI);
  }
}
#endif

void EmulatorCores::Run(unsigned nCore) {
#if PRVSLY_TEST_API
  // The profiler's interrupt is private to a core, which enables it for itself; core 0 did in Kernel::Start().
  profiler::EnableOnThisCore();
#endif
  if (nCore == kEmulatorCore) {
    {
      const IdleWait wait(*m_pMeters, nCore);
      while (!m_bLaunch.load(std::memory_order_acquire)) {
        WaitForEvent();
      }
    }
    // From here core 0's watch reports where core 1 stopped.
    m_pBeat->Beat(Core1Stage::StartingEmulator);
    m_pMeters->StartEmulator(ClockNowCount());
    prvsly_next_main();
    // Core 1 has nothing to do once the emulator returns.
    for (;;) {
      AwaitInterrupt(*m_pMeters, nCore);
    }
  }
  // Every other core Circle starts is a worker. A post sends the event after
  // its job is in the queue, so a post between RunAll() and the wait ends the
  // wait at once, and so does a function given to the spare core.
  for (;;) {
    // The spare core's function keeps the core until it returns, and the
    // queue's jobs are the other workers' meanwhile.
    if (nCore == kSpareCore && m_Tasks.spare->RunIfGiven()) {
      continue;
    }
    // Core 0 yields to its scheduler while core 3 runs its card call, and
    // waits for interrupts between, so the IPI wakes it to look.
    if (nCore == kCardCore && m_Tasks.card->RunIfGiven()) {
      SendIPI(kKernelCore, kCore0CallIpi);
      continue;
    }
    m_pWorkers->RunAll();
    if (nCore == kCardCore && m_bLaunch.load(std::memory_order_acquire)) {
      // Core 3 asks the firmware and the card for the Cockpit's slow
      // readings, so core 1 reads them without waiting. Core 0 sends the
      // event while they are due.
      const double now = Seconds(ClockNow());
      if (m_pLiveBoard->Due(now)) {
        m_pLiveBoard->Take(now);
      }
      // Core 3 writes the log file, one piece at a time, so a card call waits
      // a piece at most. Core 0 sends the event while the log has work for it.
      if (m_pLog->Drain()) {
        continue;
      }
    }
    const IdleWait wait(*m_pMeters, nCore);
    WaitForEvent();
  }
}

Kernel::Kernel()
    :
      // The interrupt system is constructed before the serial port, which connects its interrupt as it starts.
      m_Serial(&m_Interrupt, kSerialUsesFiq, kSerialGpio14), m_Log(&m_Serial),
      m_Timer(&m_Interrupt),
      m_Logger(m_KernelOptions.GetLogLevel(), &m_Timer),
      m_CpuThrottle(CPUSpeedMaximum),
      m_Usb(&m_Interrupt, &m_Timer, TRUE),
      m_Console(&m_Serial, &m_Log),
      // The cores keep the board's address only, and start long after it is constructed.
      m_Cores(CMemorySystem::Get(), m_Core1Beat, m_Meters, m_Workers, {.spare = &m_SpareTask, .card = &m_CardTask},
              m_Log, m_LiveBoard),
      m_Av(m_Settings, m_Log, m_Core1Beat, m_Workers, m_Meters),
      m_BoardSource(m_Meters, m_Av.Sound()),
      m_LiveBoard(m_BoardSource, f12::kLiveReadingSeconds) {
  s_pThis = this;
}

bool Kernel::Start() {
  if (!StartLog()) {
    return false;
  }
  LogLine(kKernelLogSource, LogNotice) << "Previously " PRVSLY_VERSION " (" PRVSLY_COMMIT ", Previous "
                                          PRVSLY_PREVIOUS_REVISION ")";
  if (!m_Timer.Initialize()) {
    return StartFailed("the timer");
  }
  LogLine(kKernelLogSource, LogNotice) << "CPU clock " << m_CpuThrottle.GetClockRate() / kHzPerMHz << " MHz ("
                                       << m_CpuThrottle.GetMinClockRate() / kHzPerMHz << " to "
                                       << m_CpuThrottle.GetMaxClockRate() / kHzPerMHz << " MHz)";
  if (!StartCard() || !StartConsole()) {
    return false;
  }
  StartFans();
  // A card without a settings file is on its first start. The network the Imager chose and the hostname it wrote
  // are set before the network starts, which asks DHCP for the name and announces it, the Cockpit types with
  // the Imager's keyboard layout from its first opening on, and the admin has the Imager's password before it starts.
  if (!m_Settings.FileFound()) {
    PrepareFirstStartPassword();
    PrepareFirstStartNetwork(m_Settings);
    PrepareFirstStartKeyboard(m_Settings);
    PrepareFirstStartHostname(m_Settings);
  }
  StartNetwork(m_Settings);
  StartAdminServer(m_Settings, m_Meters, m_Av.Sound());
  m_Log.Flush();
  if (!StartUsb()) {
    return StartFailed("USB");
  }
  m_Log.Flush();
  // Without a display the Pi runs headless, so the display stops no start.
  m_Av.Initialize(m_Interrupt);
  m_bPictureStarted = true;
  f12::SetLiveBoardSource(m_LiveBoard);
#if PRVSLY_TEST_API
  // The profiler's handler is connected before the other cores start and enable its interrupt.
  profiler::Connect(m_Interrupt);
#endif
  const bool cores = m_Cores.Initialize();
  m_Log.Flush();
  return cores || StartFailed("the cores");
}

bool Kernel::StartLog() {
  // The serial port connects its interrupt as it starts, so the interrupt system starts first.
  if (!m_Interrupt.Initialize() || !m_Serial.Initialize(kSerialBaud)) {
    return false;
  }
  // The log device writes each line end itself (serial_text::kLineEnd), so the count the port answers names exactly
  // the bytes it took.
  m_Serial.SetOptions(m_Serial.GetOptions() & ~static_cast<unsigned>(SERIAL_OPTION_ONLCR));  // NOLINT(bugprone-signed-bitwise): Circle's macro is (1 << 0)
  if (!m_Logger.Initialize(&m_Log)) {
    return false;
  }
  m_Logger.RegisterPanicHandler(PanicHandler);
  return true;
}

void Kernel::DrainSerial() {
  const ClockTicks start = ClockNow();
  while (m_Serial.IsTransmitting() && ClockNow() - start < kSerialDrainLimit) {
    // A write of no bytes moves the buffer on into the port while it has room, also where interrupts are masked.
    static_cast<void>(m_Serial.Write(&kNoSerialBytes, 0));
  }
}

bool Kernel::StartUsb() {
  if (!m_UsbStarted.has_value()) {
    m_UsbStarted = m_Usb.Initialize() != FALSE;
  }
  return *m_UsbStarted;
}

bool Kernel::OpenStorage(card::Device device) {
  if (device == card::Device::UsbDrive) {
    return StartUsb() && m_DeviceNames.GetDevice(kUsbDriveDevice, TRUE) != nullptr;
  }
  if (m_Emmc.has_value()) {
    // Circle's CEMMCDevice keeps its name emmc1 after it goes, so a second one would be found under the first's name.
    return false;
  }
  const bool embedded = device == card::Device::EmbeddedMmc;
  m_Emmc.emplace(&m_Interrupt, &m_Timer, &m_ActLed, embedded ? CEMMCDevice::EmbeddedMMC : CEMMCDevice::SDCardOnBoard);
  if (m_Emmc->Initialize()) {
    return true;
  }
  m_Emmc.reset();
  return false;
}

Kernel::CardOpening Kernel::OpenCard(std::span<const card::Device> devices) {
  CardOpening opening = CardOpening::NoStorage;
  for (const card::Device device : devices) {
    if (!OpenStorage(device)) {
      continue;
    }
    GrowPartition(device);
    if (card::Mount(m_FileSystem, device) == card::Result::Ok) {
      card::mounted_device = device;
      if (device == card::Device::EmbeddedMmc && m_Emmc.has_value()) {
        card::OpenEmmc(m_Emmc.value());
      }
      LogLine(kKernelLogSource, LogNotice) << "Card on the " << StorageName(device);
      return CardOpening::Mounted;
    }
    LogLine(kKernelLogSource, LogWarning) << "No file system on the " << StorageName(device);
    opening = CardOpening::NoFileSystem;
  }
  return opening;
}

void Kernel::GrowPartition(card::Device device) {
  if (!card::GrowsPartition(device) || !m_Emmc.has_value()) {
    return;
  }
  const CardGrowthReport report = card::GrowPartition(m_Emmc.value());
  switch (report.growth) {
  case CardGrowth::Grown:
    LogLine(kKernelLogSource, LogNotice) << "Card partition on the " << StorageName(device) << " grown from "
                                         << report.sectors_before / kSectorsPerMib << " MiB to "
                                         << report.sectors_after / kSectorsPerMib << " MiB";
    break;
  case CardGrowth::Failed:
    LogLine(kKernelLogSource, LogWarning) << "Card partition on the " << StorageName(device)
                                          << " not grown: a sector could not be read or written";
    break;
  case CardGrowth::Whole:
  case CardGrowth::NotGrowable:
    break;
  }
}

bool Kernel::StartCard() {
  const std::optional<std::uint32_t> boot_mode = BootloaderWord(kBootModeProperty);
#if PRVSLY_TEST_API
  // Capture the firmware's choice over UART even if mounting the card fails.
  for (const char *name : {"partition", "tryboot"}) {
    if (const auto value = BootloaderWord(name)) {
      LogLine(kKernelLogSource, LogNotice) << "Bootloader " << name << "=" << *value;
    } else {
      LogLine(kKernelLogSource, LogNotice) << "Bootloader " << name << " unavailable";
    }
  }
#endif
  if (boot_mode.has_value()) {
    LogLine(kKernelLogSource, LogNotice) << "Boot mode " << *boot_mode;
  } else {
    LogLine(kKernelLogSource, LogNotice) << "No boot mode in the device tree";
  }
  // DevicesToTry() never gives an empty list.
  const std::span<const card::Device> devices = card::DevicesToTry(prvsly_which_board(), boot_mode);
  const bool usb_first = devices.front() == card::Device::UsbDrive;
  switch (OpenCard(devices)) {
  case CardOpening::NoStorage:
    return StartFailed(usb_first ? kUsbDriveStep : kSdCardStep);
  case CardOpening::NoFileSystem:
    return StartFailed(usb_first ? kUsbDriveFileSystemStep : kSdCardFileSystemStep);
  case CardOpening::Mounted:
    break;
  }
  m_Settings.Load(kSettingsFile);
  // What the admin reads on core 0 while core 1's Cockpit rewrites the settings.
  prvsly_next_settle_card_root();
  SetUtcpOpen(m_Settings.On(PRVSLY_SETTING_UTCP, PRVSLY_SETTING_UTCP_DEFAULT));
  StoreFanSetting(ReadFanSetting({.mode = m_Settings.Text(PRVSLY_SETTING_FAN, nullptr),
                                  .target = m_Settings.Text(PRVSLY_SETTING_FAN_TARGET, nullptr),
                                  .on = m_Settings.Text(PRVSLY_SETTING_FAN_ON_TEMP, nullptr),
                                  .off = m_Settings.Text(PRVSLY_SETTING_FAN_OFF_TEMP, nullptr)}));
  const int configured = m_Settings.Integer(PRVSLY_SETTING_SCSI_LED_GPIO, PRVSLY_SETTING_SCSI_LED_GPIO_DEFAULT);
  if (const std::optional<unsigned> pin = ScsiLedPin(configured, FanPin{m_KernelOptions.GetGPIOFanPin()})) {
    static_cast<void>(m_ScsiActivity.Start(*pin));
    LogLine(kKernelLogSource, LogNotice) << "SCSI activity LED on GPIO " << *pin;
  } else if (configured >= 0) {
    LogLine(kKernelLogSource, LogWarning) << "SCSI activity LED: GPIO " << configured << " is not available";
  }
  return true;
}

void Kernel::StartFans() {
  const unsigned throttle_fan = m_KernelOptions.GetGPIOFanPin();
  m_bThrottleSwitchesFan = throttle_fan != kNoFanPin;
#if RASPPI >= 5
  // The settings are stored, so the fan starts at their mode's start level;
  // its first look waits for core 3's first temperature, once `Run()` launched
  // the cores.
  static_cast<void>(m_Fan.Start());
  // The fan connector's pin is the PWM's once it starts, whatever Circle's
  // CPU throttle set it to as it was constructed.
  m_bThrottleSwitchesFan = m_bThrottleSwitchesFan && !m_Fan.Drives(throttle_fan);
#endif
}

bool Kernel::StartConsole() {
  // Until here the log went to the serial port; without the setting it goes
  // nowhere.
  const LogDestination destination =
      LogDestinationFor(m_Settings.Text(PRVSLY_SETTING_LOGGING, PRVSLY_SETTING_LOGGING_DEFAULT));
  if (destination != LogDestination::Uart) {
    SetLogDestination(destination);
  }
  if (!m_Console.Initialize()) {
    return StartFailed("stdio");
  }
  CGlueStdioInit(m_Console);
  m_Log.Flush();
  return true;
}

void Kernel::AttachUsbDevices() {
  m_Keyboards.Attach(m_DeviceNames);
  m_Mouse.Attach(m_DeviceNames);
  m_Av.AttachUsbSound(m_DeviceNames);
}

void Kernel::Run() {
  AttachUsbDevices();
  m_Log.Flush();
  m_bStarting.store(false, std::memory_order_release);
  m_Cores.Launch();
  m_bCardCoreOpen.store(true, std::memory_order_release);

  // Interrupts keep being handled on core 0, between the looks below.
  Core1Watch watch;
  for (;;) {
    if (m_Usb.UpdatePlugAndPlay()) {
      AttachUsbDevices();
    }
    const ClockTicks now = ClockNow();
    // The activity output extends or ends the LED's pulse on this clock.
    m_ScsiActivity.Update(now);
    ReportCore1(watch.Look(m_Core1Beat.Count(), now));
    m_Av.Sound().FollowDisplay(now);
    m_Av.WatchDisplays(now);
#if RASPPI >= 5
    if (m_PowerButton.Update(Pi5PowerButtonDown(), now)) {
      LogLine(kKernelLogSource, LogNotice) << "Power button: Shut Down";
      // The person at the Pi pressed it, and answers NeXTSTEP's Power panel.
      prvsly_next_press_power();
    }
    m_Fan.Update(m_LiveBoard.TemperatureCelsius(), now);
#endif
    if (m_bThrottleSwitchesFan) {
      // With a fan of its own, every 4 s it switches the fan on above
      // `socmaxtemp` and off 5 C below it, and leaves the clock alone
      // (Circle, `lib/cputhrottle.cpp:182` to `:208`); in between it returns
      // at once.
      static_cast<void>(m_CpuThrottle.Update());
    }
    // Core 3 writes the log file and takes the Cockpit's slow readings, and
    // waits for an event, not an interrupt, so a line, a sync or a reading
    // that is due waits one round of this loop at most.
    if (m_Core0Task.RunIfGiven() || m_Log.HasWork() || m_LiveBoard.Due(Seconds(now))) {
      WakeWaitingCores();
    }
    // Core 0 is a worker too, between its interrupts, which keep their order
    // since they interrupt a job as they interrupt anything else. Core 0
    // waits for interrupts, not events, so a post wakes the other workers
    // first, and core 0 runs what is left at its next interrupt.
    m_Workers.RunAll();
    // The Wi-Fi driver counts each turn it gives after which it can go on at once; the count stays the same on Ethernet.
    const unsigned wifi_busy_before = CBcm4343Device::GetBusyYields();
    // Core 0 is the only owner of Circle's cooperative scheduler and its tasks.
    CScheduler::Get()->Yield();
    // The wait ends when its interrupt is taken, so the handlers' time is core 0's busy time.
    // It is left out after a round in which the Wi-Fi driver gave such a turn, because no interrupt ends that turn and each would wait for the next tick, and for a short while after a request arrived at the admin or a piece of its answer waited (`PromptRoundsWanted()`), so a frame that crosses several tasks does not wait for a tick at each hand-over.
    if (CBcm4343Device::GetBusyYields() == wifi_busy_before && !PromptRoundsWanted(ClockNowCount())) {
      AwaitInterrupt(m_Meters, kKernelCore);
    }
  }
}

void Kernel::RunCore0(CoreTask::Function function, void *context) {
  if (CMultiCoreSupport::ThisCore() == kKernelCore) {
    function(context);
    return;
  }
  // Core 0 sends the event once a call returned, which also ends the wait for a free task.
  m_Core0Task.HandOver(
      function, context, [] { CMultiCoreSupport::SendIPI(kKernelCore, kCore0CallIpi); },
      [this] {
        const IdleWait wait(m_Meters, kEmulatorCore);
        WaitForEvent();
      });
}

void Kernel::RunCardCall(CoreTask::Function function, void *context) {
  if (CMultiCoreSupport::ThisCore() != kKernelCore || !m_bCardCoreOpen.load(std::memory_order_acquire)) {
    function(context);
    return;
  }
  // Core 3 waits for the workers' event; core 0's other tasks run while it waits.
  m_CardTask.HandOver(function, context, [] { WakeWaitingCores(); }, [this] { m_pCardWait(); });
}

void Kernel::YieldForCardCall() { CScheduler::Get()->Yield(); }

void Kernel::ReportCore1(const WatchEvent &event) {
  switch (event.kind) {
  case WatchEvent::Kind::None:
    break;
  case WatchEvent::Kind::Resumed:
    LogLine(kKernelLogSource, LogNotice) << "Emulator running again after " << event.stalled_for.count() << " ms";
    break;
  case WatchEvent::Kind::Stalled:
    LogLine(kKernelLogSource, LogWarning) << "Emulator has not moved for " << Core1Watch::kStall.count()
                                          << " s; last seen: " << Core1StageName(m_Core1Beat.Stage());
    // Core 3 writes the line to the file. Core 0 never writes the file
    // itself: core 1 may be stuck inside FatFs with the card's volume
    // locked, reading the NeXT's disk, and this loop would wait until core 1
    // lets go, with USB's plug and play and the Pi 5's power button. Core 3
    // waits there instead.
    break;
  }
}

void Kernel::Reboot() {
  LogLine(kKernelLogSource, LogNotice) << "Rebooting";
  m_Log.Close();
  DrainSerial();
  reboot();
}

void Kernel::PowerOff() {
  LogLine(kKernelLogSource, LogNotice) << "Powering off";
  m_Log.Close();
  m_Av.Blank();
  DrainSerial();
  // First tell the firmware, as Linux does before every reboot, halt or
  // power off (drivers/firmware/raspberrypi.c, rpi_firmware_notify_reboot
  // and rpi_firmware_shutdown). Circle's GetTag() needs room for at least
  // one value, so the simple tag.
  {
    CBcmPropertyTags tags;
    TPropertyTagSimple tag{};
    tags.GetTag(kTagNotifyReboot, &tag, sizeof tag, 0);
  }
  // Then a restart into "partition 63", which the firmware takes as a halt,
  // as Linux's power off on the Raspberry Pi does (bcm2835_wdt.c,
  // bcm2835_power_off). The Pi 4 B's bootloader then halts, waking on GPIO3
  // (WAKE_ON_GPIO=1, its default; with 0 and POWER_OFF_ON_HALT=1 it
  // switches its outputs off); the Pi 400's switches off, and its power key
  // turns it back on (rpi-eeprom firmware-2711/release-notes.md). The Pi 5,
  // 500 and 500+ halt until their power button or key is pressed (Raspberry
  // Pi documentation, "Raspberry Pi 5 power button").
  CBcmWatchdog watchdog;
  watchdog.Restart(CBcmWatchdog::PartitionHalt);
}

// A panic on any core halts them all (Circle's CMultiCoreSupport::HaltAll),
// so the log, with the panic's message, goes out now or never.
void Kernel::PanicHandler() {
  Kernel *kernel = Kernel::Get();
  if (kernel != nullptr) {
    // Core 3 may be halted already, so the log's card calls run where the panic is.
    kernel->m_bCardCoreOpen.store(false, std::memory_order_release);
    kernel->m_Log.FlushAfterPanic();
    kernel->DrainSerial();
  }
}

bool Kernel::SetLogDestination(LogDestination destination) {
  // Read before the change, which SetDestination() makes alone: core 0 calls
  // this as the Pi starts, before core 1 runs.
  const bool becomes_file = destination == LogDestination::File && m_Log.GetDestination() != LogDestination::File;
  if (!m_Log.SetDestination(destination)) {
    return false;
  }
  if (becomes_file) {
    // The file starts with what was logged since the Pi started, once: the
    // lines after that reach the file as they are logged.
    std::array<char, kLogCopyBytes> text{};
    int length = 0;
    while ((length = m_Logger.Read(text.data(), text.size())) > 0) {
      m_Log.WriteFile(std::span<const char>(text).first(static_cast<std::size_t>(length)));
    }
  }
  return true;
}

void RunOnCore0(CoreTask::Function function, void *context) { Kernel::Get()->RunCore0(function, context); }

void RunOnCardCore(CoreTask::Function function, void *context) { Kernel::Get()->RunCardCall(function, context); }

}  // namespace prvsly

/**
 * @brief During the start, writes the log to the card now if it goes to the
 *        file (see `prvsly::LogDevice::Flush()`); afterwards does nothing.
 *
 * A crash during the start then leaves the log so far, with the crash
 * report, on the card before the Pi halts. The display's start calls it
 * (`boards/raspberry-pi/picture/video_output.cpp`), and `main()` before the
 * cores halt after a failed start, so the line that says which step failed
 * reaches the card (`boards/raspberry-pi/kernel/boot.cpp`).
 */
void FlushStartupLog() {
  prvsly::Kernel *kernel = prvsly::Kernel::Get();
  if (kernel != nullptr && kernel->m_bStarting.load(std::memory_order_acquire)) {
    kernel->m_Log.Flush();
  }
}
