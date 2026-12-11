/**
 * @file pi_kernel.hpp
 * @brief The Pi's kernel: brings the hardware up, then runs the emulator
 *        on core 1 while core 0 looks after the rest.
 *
 * Core 0 starts everything in `Kernel::Start()`, step by step.
 * `Kernel::Run()` then hands core 1 the emulator and keeps core 0 for USB
 * devices coming and going, for watching that core 1 keeps going, for the
 * fan, for the sound once HDMI's display is gone and, on the Pi 5, for the
 * power button. What the emulator asks of
 * the machine (`host/`) is done by the kernel's parts: the settings, the
 * picture and sound (`host_av.hpp`), the input devices, the SCSI activity
 * LED (`gpio/activity.hpp`) and the log (`host_entry.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI_KERNEL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI_KERNEL_HPP_

#include "boards/raspberry-pi/admin/pi_board_source.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/circle/workers.hpp"
#include "boards/raspberry-pi/gpio/activity.hpp"
#include "boards/raspberry-pi/input/keyboards.hpp"
#include "boards/raspberry-pi/input/mouse.hpp"
#include "boards/raspberry-pi/kernel/host_av.hpp"
#include "boards/raspberry-pi/kernel/pi5_fan.hpp"
#include "boards/raspberry-pi/log/log_device.hpp"
#include "boards/raspberry-pi/settings/card_settings.hpp"
#include "boards/raspberry-pi/storage/card_devices.hpp"
#include "core/concurrency/core_task.hpp"
#include "core/watch/core1_watch.hpp"
#include "core/watch/held_signal.hpp"
#include "interface/admin-board/cached_board.hpp"
#include "prvsly_test_api.h"

#if RASPPI >= 5
#include "boards/raspberry-pi/kernel/pi5_power_button.hpp"
#endif

#include <SDCard/emmc.h>
#include <circle/actled.h>
#include <circle/cputhrottle.h>
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/nulldevice.h>
#include <circle/sched/scheduler.h>
#include <circle/serial.h>
#include <circle/timer.h>
#include <fatfs/ff.h>

#include <atomic>
#include <optional>
#include <span>
#include <string_view>

// The emulator runs on core 1 (PRVSLY_CIRCLE_OPTIONS in scripts/build/circle_options.mk).
#ifndef ARM_ALLOW_MULTI_CORE
#error "Circle must be built with ARM_ALLOW_MULTI_CORE, which scripts/build/libraries.mk gives configure: run make pi4 or make pi5"
#endif

namespace prvsly {

/** @brief The tasks two cores run before they take jobs from the work queue, each named for its core. */
struct CoreTasks {
  CoreTask *spare = nullptr;  ///< The function the emulator gives the spare core, `kSpareCore` (`host/spare_core.h`); `nullptr` by default, which `EmulatorCores` never takes.
  CoreTask *card = nullptr;   ///< The card call core 0 gives the card's core, `kCardCore` (`Kernel::RunCardCall()`); `nullptr` by default, which `EmulatorCores` never takes.
};

/** @brief The cores besides core 0: core 1 runs the emulator, core 2 the function the emulator gives the spare core, core 3 core 0's card calls, the Control Board's slow readings and the log file, and the others take jobs from the work queue. */
class EmulatorCores : public CMultiCoreSupport {
public:
  /**
   * @brief Takes what the cores need.
   * @param memory Circle's memory system.
   * @param beat Core 1's beat, which core 0 watches.
   * @param meters What each core keeps of the time it waits.
   * @param workers The work queue the other cores take jobs from.
   * @param tasks The spare core's and the card's core's tasks, neither `nullptr`; both live as long as the cores.
   * @param log The log, whose file core 3 writes once the emulator runs; it lives as long as the cores.
   * @param live_board The board the Control Board reads, whose slow readings core 3 takes once the emulator runs; it
   *        lives as long as the cores.
   */
  EmulatorCores(CMemorySystem *memory, Core1Beat &beat, PiCoreMeters &meters, Workers &workers, const CoreTasks &tasks,
                LogDevice &log, admin::CachedBoard &live_board);

  /**
   * @brief Each core's work, from Circle once the cores are started
   *        (`Kernel::Start`); never returns.
   * @param nCore The core, `1` up to Circle's `CORES` less one: `1`,
   *        `kEmulatorCore`, waits for `Launch()`, beats `StartingEmulator`,
   *        tells the meters the emulator begins and runs it
   *        (`prvsly_next_main()`), and waits for interrupts for ever once it
   *        returns; every other core runs the queued jobs and waits for the
   *        event of the next post, for ever, and `2`, `kSpareCore`, first runs
   *        the function the emulator gave it, if any, until that returns,
   *        while `3`, `kCardCore`, first runs core 0's card call, if any, and
   *        wakes core 0 with an IPI once it returned, and once core 1 runs
   *        the emulator, after the jobs, takes the Control Board's slow readings
   *        while they are due (`admin::CachedBoard::Take()`), so core 1
   *        never waits for the firmware or the card for them, and writes the
   *        log file, a piece at a time with a look for a card call between
   *        (`LogDevice::Drain()`), until nothing is due. Every wait is told
   *        to the meters.
   */
  void Run(unsigned nCore) override;

  /**
   * @brief Lets core 1 start the emulator; core 0, once the start is done
   *        (`Kernel::Run`).
   *
   * Everything core 0 set up before is then seen by core 1.
   */
  void Launch();

#if PRVSLY_TEST_API
  /**
   * @brief Takes an inter-processor interrupt on the core it was sent to; any core, in that interrupt.
   *
   * A test build's profiler starts and stops each core's recording with one (`profiler::HandleIpi()`). Every
   * other one is Circle's, which halts the cores with it.
   *
   * @param nCore The core that takes it.
   * @param nIPI Its number.
   */
  void IPIHandler(unsigned nCore, unsigned nIPI) override;
#endif

private:
  Core1Beat *m_pBeat;                  ///< Core 1's beat, from the constructor.
  PiCoreMeters *m_pMeters;             ///< The cores' meters, from the constructor.
  Workers *m_pWorkers;                 ///< The work queue, from the constructor; never null.
  CoreTasks m_Tasks;                   ///< The spare core's function and core 0's card call, from the constructor; neither null.
  LogDevice *m_pLog;                   ///< The log, from the constructor; never null.
  admin::CachedBoard *m_pLiveBoard;    ///< The Control Board's board, whose slow readings core 3 takes, from the constructor; never null.
  /// Whether core 1 may start: `false` at the start, `true` from `Launch()`
  /// on, and from then on core 3 takes the Control Board's slow readings and
  /// writes the log file.
  std::atomic<bool> m_bLaunch{false};
};

/**
 * @brief The kernel: Circle's devices, the emulator's cores and the parts
 *        that serve the emulator.
 *
 * Its members are in the order they are constructed in, which is the order
 * they depend on each other, not the one that pads least; there is one
 * kernel.
 */
class Kernel {  // NOLINT(clang-analyzer-optin.performance.Padding): see above
public:
  /**
   * @brief Constructs Circle's devices and the kernel's parts in the order
   *        of the members, without starting them; the settings read
   *        `cmdline.txt` here, and the CPU throttle sets the highest clock
   *        and switches on the fan `gpiofanpin` names, if any.
   */
  Kernel();
  Kernel(const Kernel &) = delete;
  Kernel &operator=(const Kernel &) = delete;
  Kernel(Kernel &&) = delete;
  Kernel &operator=(Kernel &&) = delete;
  ~Kernel() = default;

  /**
   * @brief Brings up the serial port and the log, the timer, the card and
   *        the settings, stdio, the fans, the network, the HTTP admin (if the `admin`
   *        setting and its start counter allow it), USB, the picture and
   *        sound, and the cores, in that order; core 0. When `OpenCard()`
   *        tries the USB drive, USB starts with the card, and the later step
   *        then does nothing.
   *
   * The log hears the version first, `"Previously "` with `PRVSLY_VERSION`,
   * `PRVSLY_COMMIT` and Previous's revision, then the CPU's clock and its
   * range in MHz. Between the steps the log is written to the card if it
   * goes there. The network's start can't fail the start; without sound
   * the emulator still runs.
   *
   * @return `true` once the Pi can run the emulator; `false`, with
   *         `"Cannot start "` and the step that failed logged, if it can't,
   *         and `main()` then halts.
   */
  bool Start();

  /**
   * @brief Starts the emulator on core 1 and looks after core 0's work, for
   *        ever; core 0. `Reboot()` and `PowerOff()` end the kernel.
   *
   * It takes the USB keyboards and mouse plugged in, ends the start, so the
   * log is no longer written to the card from core 0, launches core 1, and
   * from then on gives core 0's card calls to core 3 (`RunCardCall()`).
   * Then, between interrupts, it takes new USB devices, updates the SCSI
   * activity LED, wakes core 3 while the log has text or a due sync for the
   * file (`LogDevice::HasWork()`) and while the Control Board's slow readings are
   * due (`admin::CachedBoard::Due()`), watches core 1's beat, moves the sound off HDMI once its display is gone
   * (`Pi4Sound::FollowDisplay()`), hangs the picture onto a display plugged into an HDMI port
   * (`HostAv::WatchDisplays()`) and, on the Pi 5, watches the power button, whose press of 50 ms or more
   * logs `"Power button: Shut Down"` and asks the emulator to switch off,
   * sets the speed of the fan on the fan connector every 2 s by the SoC's
   * temperature core 3 took last (`Pi5Fan::Update()`), lets the CPU throttle switch the fan
   * `gpiofanpin` names, where the fan connector does not drive that pin
   * (`CCPUThrottle::Update()`), and runs the jobs queued for the worker
   * cores (`Workers`).
   */
  [[noreturn]] void Run();

  /**
   * @brief Writes the log out and restarts the Pi: logs `"Rebooting"`,
   *        closes the log file, lets the serial port send what it holds
   *        (`DrainSerial()`) and restarts through Circle's `reboot()`.
   *        `prvsly_reboot()` calls it.
   */
  [[noreturn]] void Reboot();

  /**
   * @brief Writes the log out and switches the Pi off, or halts it.
   *
   * `prvsly_power_off()` calls it. It logs `"Powering off"`, closes the log
   * file, blanks the screen, lets the serial port send what it holds
   * (`DrainSerial()`), tells the firmware, and restarts into the halt
   * partition: the Pi 4 B then waits for GPIO3, the Pi 400 switches off, and
   * the Pi 5, 500 and 500+ wait for their power button or key.
   */
  void PowerOff();

  /**
   * @brief Lets the serial port send what its transmit buffer holds, before
   *        the cores halt or the Pi restarts or switches off; any core, also
   *        with its interrupts masked.
   *
   * The port's interrupt empties the buffer on core 0, which takes it no
   * longer once the Pi halts. So this moves the buffer into the port itself
   * until the port has sent the last byte, or `kSerialDrainLimit` has
   * passed. `Reboot()`, `PowerOff()` and the panic handler call it, and
   * `main()` after a failed start.
   */
  void DrainSerial();

  /**
   * @brief Changes where the log goes, as `StartConsole()` reads it from
   *        `enable_logging`.
   * @param destination `LogDestination::Off` nowhere,
   *        `LogDestination::Uart` the serial port, and
   *        `LogDestination::File` `/previously.log` only. Switching to the
   *        file copies what Circle's logger held since the Pi started into
   *        it, once, `512` bytes at a time (`kLogCopyBytes`).
   * @return `true` once the log goes there; `false` if the log file can't be
   *         opened, and the log is then off.
   */
  bool SetLogDestination(LogDestination destination);

  /**
   * @brief The picture and sound.
   * @return Them; `host/picture.h`'s and `host/sound_output.h`'s calls
   *         reach them.
   */
  HostAv &GetAv() { return m_Av; }

  /**
   * @brief The USB keyboards.
   * @return Them; `prvsly_key_event()`, `prvsly_key_down()` and
   *         `prvsly_key_modifiers()` read them.
   */
  input::Keyboards &GetKeyboards() { return m_Keyboards; }

  /**
   * @brief The USB mouse.
   * @return It; `prvsly_mouse_read()` reads it.
   */
  input::Mouse &GetMouse() { return m_Mouse; }

  /**
   * @brief Core 1's beat, which core 0 watches.
   * @return It; core 1 beats it as it reads keys and sleeps
   *         (`host_entry.cpp`), and around each picture call and each sound
   *         write (`host_av.cpp`, `host_av_pi4.cpp`).
   */
  Core1Beat &GetCore1Beat() { return m_Core1Beat; }

  /**
   * @brief What each core keeps of the time it waits.
   * @return The cores' meters; each core tells them as it waits
   *         (`IdleWait`, and `AwaitInterrupt()` for a wait for an
   *         interrupt), and the admin reads them (`PiBoardSource`).
   */
  PiCoreMeters &GetMeters() { return m_Meters; }

  /**
   * @brief The board the Control Board reads.
   * @return It; its ARM clock, temperature, power bits and card are those
   *         core 3 took last (`EmulatorCores::Run()`), so any core reads them
   *         without waiting, as `prvsly_cpu_status()` and the F12 live
   *         readings do on core 1.
   */
  const admin::CachedBoard &GetLiveBoard() const { return m_LiveBoard; }

  /**
   * @brief The external LED that shows the NeXT's SCSI disk activity.
   * @return It; `prvsly_scsi_activity()` triggers it on core 1, while core 0
   *         alone updates its pin. Without `scsi_led_gpio` it owns no pin.
   */
  GpioActivity &GetScsiActivity() { return m_ScsiActivity; }

  /**
   * @brief The function the emulator gives the spare core.
   * @return It; `host/spare_core.h`'s calls give it, and core 2 runs it
   *         (`EmulatorCores::Run()`).
   */
  CoreTask &GetSpareTask() { return m_SpareTask; }

  /**
   * @brief Runs one function on core 0 and waits for it on core 1.
   *
   * Core 0 runs it directly. Core 1 gives it to the core's own `CoreTask`,
   * wakes core 0 with an IPI and waits for the completion event. The context
   * stays on the caller's stack until then.
   *
   * @param function The function, not null.
   * @param context What it gets, valid until the call returns.
   */
  void RunCore0(CoreTask::Function function, void *context);

  /**
   * @brief Runs one call into the card's file system, on core 3 for core 0 once the emulator runs.
   *
   * FatFs's volume lock spins while core 1 reads or writes a disk image, and core 0 must keep USB, the network
   * and the Pi 5's power button going meanwhile. So from `Run()`'s launch on, until a panic, core 0 gives the call
   * to `kCardCore`'s `CoreTask`, wakes the workers and yields to Circle's scheduler until it has returned; core 3's
   * IPI wakes core 0 then. Every other core, and core 0 during the start and after a panic, runs it directly. No
   * interrupt handler makes a card call.
   *
   * @param function The call, not null.
   * @param context What it gets, valid until this returns.
   */
  void RunCardCall(CoreTask::Function function, void *context);

  /**
   * @brief The one kernel.
   * @return It, once constructed; `nullptr` before. The emulator's calls
   *         run only after it is.
   */
  static Kernel *Get() { return s_pThis; }

private:
  /**
   * @brief Starts the interrupts, the serial port at 115200 baud, which
   *        connects its interrupt to them and leaves the line ends to the log
   *        device, and the logger, and registers the panic handler.
   * @return `false` if one of them didn't start; nothing can be logged then.
   */
  bool StartLog();

  /**
   * @brief Says that a step of the start failed: the log hears `"Cannot
   *        start "` and the step, as an error, and before the picture starts
   *        the screen shows `"Previously: Cannot start "` and the step in
   *        Circle's text output, so a Pi whose card fails is not just dark.
   *        Without a display the screen shows nothing.
   * @param step What failed, such as `"the timer"`, `"the SD card"`,
   *        `"the USB drive"`, `"stdio"`, `"USB"` or `"the cores"`.
   * @return `false`, for the start to return.
   */
  bool StartFailed(std::string_view step);

  /**
   * @brief Mounts the card from the medium the Pi started from, reads
   *        `/previously.cfg`, stores what core 0 reads of it once core 1
   *        runs (`utcp`, and the fan's `fan`, `fan_target`, `fan_on_temp` and `fan_off_temp`) and starts the SCSI activity LED where
   *        `scsi_led_gpio` names a free header pin.
   *
   * The log hears `"Boot mode "` and the bootloader's `boot-mode`, or
   * `"No boot mode in the device tree"`; `card::DevicesToTry()` orders the
   * card's storage by it.
   *
   * @return `false` if no storage of the card opens or none has a file system
   *         FatFs mounts, which is logged as `"the SD card"` or `"the SD
   *         card's file system"`, or after a start from USB as `"the USB
   *         drive"` or `"the USB drive's file system"`. An invalid LED pin is
   *         logged and left unused.
   */
  bool StartCard();

  /** @brief How `OpenCard()` ended. */
  enum class CardOpening {
    NoStorage,     ///< None of the storage it tried opened.
    NoFileSystem,  ///< One opened at least, and FatFs mounted none.
    Mounted,       ///< One opened and FatFs mounted it.
  };

  /**
   * @brief Mounts the first of the card's storage that opens and has a file
   *        system FatFs mounts, after growing the partition of the SD card or
   *        the eMMC to the storage's end where it holds the release's layout
   *        (`GrowPartition()`).
   *
   * The log hears `"Card on the eMMC"`, `"Card on the SD card"` or `"Card on
   * the USB drive"` for the one mounted, and a warning `"No file system on
   * the "` and the name for each that opened without one.
   *
   * @param devices The storage to try, in order, as `card::DevicesToTry()`
   *        gives it.
   * @return `CardOpening::Mounted` once one is mounted;
   *         `CardOpening::NoFileSystem` if one opened at least and none
   *         mounted; `CardOpening::NoStorage` if none opened.
   */
  CardOpening OpenCard(std::span<const card::Device> devices);

  /**
   * @brief Opens one storage of the card.
   *
   * The SD card and the eMMC are one `CEMMCDevice` in `m_Emmc`: one that
   * fails is closed again, and fails before Circle names it `emmc1`, so the
   * next takes the name. Circle keeps the name of one that opened, so once
   * one has opened, the other is not tried. The USB drive starts USB
   * (`StartUsb()`) and is Circle's `umsd1`.
   *
   * @param device The storage.
   * @return `true` if it opened; `false` if it is not there, it failed, or
   *         it is the SD card or the eMMC and one of those already opened.
   */
  bool OpenStorage(card::Device device);

  /**
   * @brief Grows the partition on the SD card or the eMMC, once it opened, to
   *        the storage's end, before FatFs mounts it (`card::GrowPartition()`).
   *
   * A USB drive is left alone, not one of its sectors read or written
   * (`card::GrowsPartition()`). A grown partition is logged as `"Card
   * partition on the SD card grown from 3580 MiB to 30524 MiB"`, with the
   * storage's name and the file system's lengths, and one that could not be
   * grown as a warning. A storage already grown, or holding another layout,
   * is not logged.
   *
   * @param device The storage, which `OpenStorage()` opened.
   */
  void GrowPartition(card::Device device);

  /**
   * @brief Starts USB, which finds the devices plugged in, the first time it
   *        is called, and answers how that went every time after.
   * @return `true` if USB started; `false` if it didn't.
   */
  bool StartUsb();

  /**
   * @brief Starts the fan on the fan connector, and decides whether the CPU
   *        throttle switches the fan `gpiofanpin` names; once `StartCard()`
   *        stored the fan's settings.
   *
   * On a board with a fan connector (`prvsly_fan_connector()`) the fan's PWM
   * starts, at the stored mode's start level (`Pi5Fan::Start()`). The CPU
   * throttle switches the fan where `gpiofanpin` names a pin and that pin is
   * not the one the fan connector's PWM drives. Without either, nothing
   * drives a fan.
   */
  void StartFans();

  /**
   * @brief Sends the log where the settings say, and starts stdio on it.
   *
   * Until here the log went to the serial port: `enable_logging=file` sends
   * it to the file instead, `uart` leaves it, and any other value, the
   * default `off` among them, turns it off.
   *
   * @return `false` if stdio didn't start, which is logged.
   */
  bool StartConsole();

  /**
   * @brief Takes the USB keyboards and mouse plugged in, and lets the sound
   *        follow the USB sound devices (`HostAv::AttachUsbSound()`); core
   *        0, as `Run()` starts and whenever USB's plug and play finds a
   *        change.
   */
  void AttachUsbDevices();

  /**
   * @brief Logs what core 0's watch saw of core 1.
   *
   * A stall is a warning, `"Emulator has not moved for 3 s; last seen: "`
   * and the stage; its end a notice, `"Emulator running again after "` and
   * the milliseconds. Nothing else is logged.
   *
   * @param event What changed.
   */
  void ReportCore1(const WatchEvent &event);

  /** @brief Writes the log so far, with a panic's message, before the cores halt. */
  static void PanicHandler();

  /**
   * @brief Gives Circle's other tasks a turn while core 3 runs core 0's card call; core 0 only.
   *
   * `RunCardCall()` calls it through `m_pCardWait`, and only after it found itself on core 0, so the scheduler gate
   * (`scripts/gates/scheduler_callers.py`) ends the card's chains at that pointer and reads this function as a top,
   * which `scripts/gates/scheduler_callers.txt` lists with that reason.
   */
  static void YieldForCardCall();

  /// Reads `m_bStarting` and writes `m_Log` out.
  friend void ::FlushStartupLog();

  // Order matters: members are constructed in this order.
  CActLED m_ActLed;                         ///< The activity LED, for the SD card and the eMMC.
  /// Circle's own options in `cmdline.txt`; its `loglevel` sets the logger's
  /// level.
  CKernelOptions m_KernelOptions;
  CardSettings m_Settings;                  ///< The settings.
  /// The optional external SCSI activity LED; started after the settings load, then updated on core 0.
  GpioActivity m_ScsiActivity;
  CDeviceNameService m_DeviceNames;         ///< Circle's device names.
  CNullDevice m_NullDevice;                 ///< Circle's null device.
  CExceptionHandler m_ExceptionHandler;     ///< Circle's exception handler.
  CInterruptSystem m_Interrupt;             ///< Circle's interrupts.
  /// The serial port, GPIO14 and GPIO15, at 115200 baud, asked for by its
  /// device number `0` (`kSerialGpio14`). A write puts the text into its
  /// transmit buffer, which its interrupt empties on core 0, so the core
  /// that logs goes on at once while the buffer has room.
  CSerialDevice m_Serial;
  /// The logger and stdio write here; it passes it on to `m_Serial`, a file
  /// or nowhere.
  LogDevice m_Log;
  CTimer m_Timer;                           ///< Circle's timer.
  /// Circle's logger, at `cmdline.txt`'s `loglevel`, which drops the lines
  /// less severe.
  CLogger m_Logger;
  /// Without an operating system asking for more, the firmware leaves the
  /// ARM at its lowest clock; this sets the highest when it is constructed,
  /// before the SD card and Wi-Fi take their clocks. The firmware still
  /// slows it down if the chip gets too hot. It has a fan only where `gpiofanpin` names one, and
  /// `Run()` calls `Update()` only then (`m_bThrottleSwitchesFan`), which
  /// with a fan switches the fan and leaves the clock alone; without a fan
  /// it would slow the CPU down at `socmaxtemp`.
  CCPUThrottle m_CpuThrottle;
  CScheduler m_Scheduler;                   ///< Circle's tasks.
  /// The SD card or a Compute Module's eMMC, once `OpenStorage()` opened
  /// one; none before, when neither opened, and when the USB drive mounted
  /// before either was tried.
  std::optional<CEMMCDevice> m_Emmc;
  FATFS m_FileSystem{};                     ///< The card's file system.
  CUSBHCIDevice m_Usb;                      ///< USB, with plug and play.
  /// How USB's start went: none until `StartUsb()` first runs, then `true`
  /// if it started and `false` if it didn't.
  std::optional<bool> m_UsbStarted;
  CConsole m_Console;                       ///< stdio.
  Core1Beat m_Core1Beat;                    ///< What core 1 reports to core 0.
  PiCoreMeters m_Meters;                    ///< What each core keeps of the time it waits.
  /// The jobs every core but the emulator's runs: core 0 between its
  /// interrupts, the others between the events that wake them.
  Workers m_Workers;
  /// One function core 1 gives to core 0's scheduler and network owner.
  CoreTask m_Core0Task;
  CoreTask m_SpareTask;                     ///< The function core 2 runs for the emulator; none at the start.
  CoreTask m_CardTask;                      ///< Core 0's card call, which core 3 runs; none at the start.
  EmulatorCores m_Cores;                    ///< The other cores.
  HostAv m_Av;                              ///< The picture and sound.
  /// The real board behind the F12 live readings, which `m_LiveBoard` asks.
  /// The admin has its own source over the same hardware.
  PiBoardSource m_BoardSource;
  /// The board the F12 live readings read, registered before the emulator
  /// starts: `m_BoardSource` with its slow readings taken on core 3 every
  /// `f12::kLiveReadingSeconds`, which is how often the Control Board reads them.
  admin::CachedBoard m_LiveBoard;
  input::Keyboards m_Keyboards;             ///< The USB keyboards.
  input::Mouse m_Mouse;                     ///< The USB mouse.
#if RASPPI >= 5
  /// The Pi 5's power button, a press once held for `kPi5PowerButtonDebounce`;
  /// core 0 only.
  HeldSignal m_PowerButton{kPi5PowerButtonDebounce};
  /// The fan on the fan connector, started by `StartFans()` and updated on
  /// core 0 by `Run()`; on a board without the connector it drives nothing.
  Pi5Fan m_Fan;
#endif
  /// Whether `Run()` lets the CPU throttle switch the fan `gpiofanpin`
  /// names: `false` until `StartFans()`, then `true` where `gpiofanpin` names
  /// a pin the fan connector's PWM does not drive.
  bool m_bThrottleSwitchesFan = false;
  /// Whether the start goes on: `true` until `Run()` launches the emulator,
  /// `false` from then on. Until then core 0 alone writes the log file
  /// (`FlushStartupLog()`), and from then on core 3 does.
  std::atomic<bool> m_bStarting{true};
  /// Whether core 0's card calls go to core 3 (`RunCardCall()`): `false`
  /// during the start, `true` from `Run()`'s launch on, and `false` again
  /// once a panic halts the cores (`PanicHandler()`).
  std::atomic<bool> m_bCardCoreOpen{false};
  /// How core 0 waits for its card call on core 3: always `YieldForCardCall()`. A card call on core 1 reaches
  /// `RunCardCall()` too, and only this pointer keeps the scheduler gate from reading a way from core 1 into
  /// Circle's scheduler that `RunCardCall()`'s look at the core never takes.
  void (*m_pCardWait)() = YieldForCardCall;
  /// Whether `Start()` started the picture, which then holds the
  /// framebuffer: `false` until then, and `StartFailed()` writes to the
  /// screen only while it is.
  bool m_bPictureStarted = false;

  /// The one kernel; `nullptr` until it is constructed.
  static Kernel *s_pThis;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI_KERNEL_HPP_
