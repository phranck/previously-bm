/**
 * @file i860.hpp
 * @brief Previous's board-facing adapter around the standalone NeXTdimension i860.
 *
 * The i860 runs on the machine's spare core where Previous asks for a thread
 * of its own (`bI860Thread`, which it sets where `host_num_cpus()` in
 * `emulator/previous/host/host_calls.cpp` counts a spare core), and on the
 * emulator's thread otherwise.
 *
 * On the spare core it runs in the loop of `prvsly::dimension::I860Runner`,
 * which takes the board's messages and runs the cycles it is granted. The
 * emulator's thread grants them each time the m68k has run a slice, as many
 * as the i860's clock gives it in that time. Where the i860 is then more than
 * a millisecond of its clock behind, the emulator's core waits idle until it
 * is within a millisecond again, so the two keep their clocks' ratio. On the
 * emulator's thread the i860 runs those cycles each of
 * those times instead, after the board's messages
 * (`I860Runner::RunHere()`).
 *
 * On either, an i860 that only waits rests
 * (`emulator/dimension/i860_rest.hpp`): it runs no cycle until the board has
 * a message for it or the rest's span has passed, a millisecond of its clock
 * at most, and the cycles that pass meanwhile count as run. The board tells
 * the adapter of each message it sends (`message_sent()`), so a rest ends
 * for a message that nobody has taken yet.
 *
 * The core reads and writes the board's RAM and its video memory in place,
 * without a call into Previous, once `BoardBus` has checked at the board's
 * start that their bytes lie as the core expects (`BoardBus::CheckPlainRam()`,
 * `BoardBus::CheckVideoMemory()`). After each store in place to the video
 * memory it marks the rows of the picture the store reached
 * (`BoardBus::VideoStored()`), as Previous's own stores into it do.
 *
 * Where the core takes a snapshot of a trap for an instruction access fault
 * or an unknown instruction, the emulator's thread writes it to the log at
 * its next tick (`i860_cpu_device::LogActiveSnapshot()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_

#include "emulator/dimension/i860.hpp"
#include "emulator/dimension/i860_runner.hpp"
#include "emulator/previous/dimension/i860cfg.h"

#include <host.h>

#include <atomic>
#include <cstdint>
#include <optional>

class NextDimension;

/** @brief The signature Previous uses for one m68k-timed i860 run. */
extern "C" {
typedef void (*i860_run_func)(int);
/** @brief The active board's run function, or a no-op without a board. */
extern i860_run_func i860_Run;
}

/**
 * @brief The mask of a byte's offset in the NeXTdimension's 4 MiB of video memory: Previous's `ND_VRAM_MASK`.
 *
 * Previous defines `ND_VRAM_MASK` inside its `src/dimension/nd_mem.cpp` alone, and
 * `patches/previous/nd_vram_mask.diff` defines this there from it, so the mask has that one definition. `BoardBus`
 * finds a page of the video memory and marks the rows a store in place reached with it, as `ND_VRAM`'s get and put
 * functions reach their bytes and mark theirs with `ND_VRAM_MASK`.
 */
extern const std::uint32_t kDimensionVideoMask;

/** @brief The NeXTdimension callbacks as an `NdI860` bus. */
class BoardBus final : public prvsly::dimension::NdI860::Bus {
public:
  /** @brief Gives the bus its board. @param nd The board, which outlives the bus. */
  explicit BoardBus(NextDimension *nd) : m_Nd(nd) {}

  std::uint8_t Read8(std::uint32_t address, bool big_endian) override;
  std::uint16_t Read16(std::uint32_t address, bool big_endian) override;
  std::uint32_t Read32(std::uint32_t address, bool big_endian) override;
  std::array<std::uint32_t, 2> Read64(std::uint32_t address, bool big_endian) override;
  std::array<std::uint32_t, 4> Read128(std::uint32_t address, bool big_endian) override;
  void Write8(std::uint32_t address, std::uint8_t value, bool big_endian) override;
  void Write16(std::uint32_t address, std::uint16_t value, bool big_endian) override;
  void Write32(std::uint32_t address, std::uint32_t value, bool big_endian) override;
  void Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) override;
  void Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) override;
  std::uint32_t ReadCs8(std::uint32_t address) override;
  std::uint8_t *PlainPage(std::uint32_t address) override;
  std::uint8_t *VideoPage(std::uint32_t address) override;

  /**
   * @brief Marks the rows of the board's picture a store the core made in place to the video memory reached, with
   *        `prvsly::MarkDimensionStore()`, as `ND_VRAM`'s put functions mark theirs.
   * @param address The physical address of the store's first byte, as `Bus::VideoStored()` names it.
   * @param bytes How many bytes from there the store wrote.
   */
  void VideoStored(std::uint32_t address, std::uint32_t bytes) override;

  /**
   * @brief Decides whether the board's RAM is offered to the core as plain pages.
   *
   * In the first page of each RAM bank it writes sixteen bytes through the page's host memory and reads them through
   * `Read128()`, writes sixteen others through `Write128()` and reads the host memory, and puts the bank's own bytes
   * back. Where both agree with what `Bus::PlainPage()` promises for every bank, `PlainPage()` offers the RAM's
   * pages. Where one does not, or the board has no RAM, it offers none, every access stays a call, and Previous's log
   * names the bank. The board calls it once its memory exists and before its i860 runs.
   */
  void CheckPlainRam();

  /**
   * @brief Decides whether the board's video memory is offered to the core in place.
   *
   * In the video memory's first page it writes sixteen bytes through the page's host memory and reads them through
   * `Read128()`, writes sixteen others through `Write128()` and reads the host memory, and puts the page's own bytes
   * back. Where both agree with what `Bus::VideoPage()` promises, `VideoPage()` offers the video memory's pages. Where
   * one does not, or Previous maps no video memory, it offers none and every access stays a call; Previous's log says
   * so where the bytes disagree. The board calls it once its memory exists and before its i860 runs.
   */
  void CheckVideoMemory();

private:
  /**
   * @brief Finds the host memory of a RAM page the way Previous's RAM banks reach their bytes.
   * @param address A physical address.
   * @return The first byte of the address's 4 KiB page, or `nullptr` where the address is in no RAM bank.
   */
  [[nodiscard]] std::uint8_t *RamPage(std::uint32_t address) const;

  /**
   * @brief Finds the host memory of a page of video memory the way Previous's video bank reaches its bytes.
   * @param address A physical address.
   * @return The first byte of the address's 4 KiB page, or `nullptr` where Previous maps no video memory there.
   */
  [[nodiscard]] std::uint8_t *VideoMemoryPage(std::uint32_t address) const;

  /**
   * @brief Tests one page's host memory against the bus's own 128-bit calls, as `CheckPlainRam()` and
   *        `CheckVideoMemory()` describe.
   * @param page The page's host memory.
   * @param address The page's physical address.
   * @param layout How the bus promises the page's bytes lie: `PageLayout::Plain` for RAM (`Bus::PlainPage()`),
   *        `PageLayout::Video` for video memory (`Bus::VideoPage()`).
   * @return Whether the read and the write both met the bytes the layout promises.
   */
  [[nodiscard]] bool LiesAsPromised(std::uint8_t *page, std::uint32_t address, prvsly::dimension::PageLayout layout);

  NextDimension *m_Nd;        ///< The board whose callbacks serve the bus.
  bool m_PlainRam = false;    ///< Whether `PlainPage()` offers the RAM's pages: `false` until `CheckPlainRam()` has found every RAM bank to lie as the core expects, and where one does not.
  bool m_VideoPages = false;  ///< Whether `VideoPage()` offers the video memory's pages: `false` until `CheckVideoMemory()` has found the video memory to lie as the core expects, and where it does not.
};

/** @brief The `i860_cpu_device` Previous's NeXTdimension expects. */
class i860_cpu_device {
public:
  /** @brief Constructs the board's CPU adapter. @param nd The board, which outlives the adapter. */
  explicit i860_cpu_device(NextDimension *nd);
  i860_cpu_device(const i860_cpu_device &) = delete;
  i860_cpu_device &operator=(const i860_cpu_device &) = delete;
  i860_cpu_device(i860_cpu_device &&) = delete;
  i860_cpu_device &operator=(i860_cpu_device &&) = delete;
  /** @brief Stops the i860, on the spare core too, and detaches its run function. */
  ~i860_cpu_device();

  /** @brief Decides whether the core reads and writes the board's RAM and its video memory in place (`BoardBus::CheckPlainRam()`, `BoardBus::CheckVideoMemory()`), and resets the core, after the board's memory exists and before the i860 is started anywhere. */
  void init();
  /**
   * @brief Stops the i860: ends its loop on the spare core and waits for it,
   *        halts the core, and detaches the run function. Does no more than
   *        halt the core where nothing was started, so the board's
   *        constructor and destructor both call it.
   */
  void uninit();
  /**
   * @brief Makes this board the one the m68k's slices reach, at each reset
   *        of the NeXT. The first time Previous wants the i860's thread
   *        (`ConfigureParams.Dimension.bI860Thread`) it starts the loop on the
   *        spare core, which keeps it until `uninit()`; where the core gave
   *        none, the i860 runs on the emulator's thread.
   */
  void set_run_func();
  /**
   * @brief Pauses or resumes the i860, as the emulator pauses or resumes
   *        (`NextBus_Pause()`).
   * @param pause `true` parks the loop on the spare core and returns once it
   *        is parked, so the board no longer changes; on the emulator's thread
   *        it halts the core. `false` lets either go on.
   */
  void pause(bool pause);
  /**
   * @brief Applies reset, interrupt and debugger messages; the core the i860
   *        runs on.
   * @param msg The message bits (`i860cfg.h`). A debugger break halts the
   *        core until the next reset of the i860, or on the emulator's thread
   *        until `pause(false)`.
   * @return `true`: the i860 goes on.
   */
  bool handle_msgs(int msg);
  /**
   * @brief Notes that the board has a message for the i860; any thread.
   *
   * `NextDimension::send_msg()` calls it once the message is in the board's
   * port (`patches/previous/nd_message_hook.diff`), which nothing outside the
   * board can read. Whoever lets a waiting i860 rest asks for the note
   * (`I860Runner::Board::MessageWaits()`), and it goes as the messages are
   * taken.
   */
  void message_sent() { m_bMessageWaits.store(true); }
  /** @brief Supplies the optional performance report. @param realTime The real elapsed cycles, unused. @param hostTime The host elapsed cycles, unused. @return An empty report for now. */
  const char *reports(std::uint64_t realTime, std::uint64_t hostTime);

  /// The i860's clock in megahertz: `33`. `Run()` scales the m68k's cycles by it, and the log's speed line measures the cycles run against it (`ReportSpeed` in `emulator/previous/machine/front_end.cpp`).
  static constexpr int kMegahertz = 33;

  /**
   * @brief How many cycles of its clock the active board's i860 has kept: the instruction pairs it executed and the cycles it rested.
   *
   * The pairs are the core's count (`NdI860::CyclesRun()`) and the cycles rested the runner's (`I860Runner::Rested()`), so the sum starts again from `0` with a new board. An i860 that only waits keeps its clock by resting, and one that is halted keeps none of it.
   *
   * @return The count since the active board's adapter was constructed, or `std::nullopt` while no board is active.
   */
  [[nodiscard]] static std::optional<std::uint64_t> ActiveCyclesRun();

  /**
   * @brief Whether the active board's i860 is halted (`NdI860::IsHalted()`); the emulator's thread asks.
   * @return `true` while it is; `false` while it runs and while no board is active.
   */
  [[nodiscard]] static bool ActiveHalted();

  /**
   * @brief The traps the active board's i860 has taken for a fault (`NdI860::Faults()`); the emulator's thread asks.
   * @return The counts and the last fault since the board's adapter was constructed; none while no board is active.
   */
  [[nodiscard]] static prvsly::dimension::I860Faults ActiveFaults();

  /**
   * @brief Writes the snapshot the active board's i860 took of a trap (`NdI860::TakeSnapshot()`) to the log, where one
   *        waits; the emulator's thread calls it at each of its ticks (`Main_EventHandler()` in
   *        `emulator/previous/machine/previous_run.cpp`).
   *
   * A board writes its first `kSnapshotsLogged` snapshots (`i860.cpp`) and leaves the next waiting in the core, so an
   * i860 that takes the same fault again and again fills the log with no more than those. Each snapshot is a line
   * naming the fault and the control registers, the integer registers `kRegistersPerLine` to a line, the
   * floating-point registers `kFloatRegistersPerLine` to a line, each with the address of the instruction that last
   * wrote it and how many cycles before the trap, and a line for each cycle it names, the oldest first. Does nothing
   * while no board is active.
   */
  static void LogActiveSnapshot();

  /// What Previous's own i860 thread may still run: Previous sets it at each
  /// of the board's blanks (`ND_VBL_Handler()` in `dimension.cpp`); `0` at
  /// the start. Nothing here reads it, as the m68k's slices grant the i860
  /// its cycles.
  atomic_int i860cycles{};  // NOLINT(cppcoreguidelines-non-private-member-variables-in-classes): Previous's VBL writer sets it

private:
  /** @brief The board as the loop on the spare core runs it. */
  class RunnerBoard final : public prvsly::dimension::I860Runner::Board {
  public:
    /** @brief The board of an adapter. @param device The adapter, which outlives this. */
    explicit RunnerBoard(i860_cpu_device &device) : m_pDevice(&device) {}

    void TakeMessages() override;
    [[nodiscard]] bool MessageWaits() override;
    [[nodiscard]] bool Halted() override;
    void RunCycles(int cycles) override;
    /** @brief Runs the batches in the core, whose blocks cross a batch end after an effect (`NdI860::RunBatches()`). @param batches The most batches. @return What ran. */
    BatchRun RunBatches(int batches) override;
    [[nodiscard]] std::uint64_t Effects() override;
    [[nodiscard]] prvsly::dimension::I860Fingerprint Fingerprint() override;

  private:
    i860_cpu_device *m_pDevice;  ///< The adapter; never null.
  };

  /** @brief The machine's spare core (`host/spare_core.h`) as the loop's core. */
  class SpareCore final : public prvsly::dimension::I860Runner::Core {
  public:
    /** @brief The spare core for one i860. @param core The i860, which outlives this. */
    explicit SpareCore(const prvsly::dimension::NdI860 &core) : m_pCore(&core) {}

    [[nodiscard]] bool Start(void (*run)(void *context), void *context) override;
    void Wait() override;
    void Wake() override;
    void Join() override;
    void EmulatorWait() override;
    void EmulatorWake() override;

  private:
    /**
     * @brief What the spare core runs: the loop `Start()` was given. Before it, it names the function that reads
     *        the i860's program counter to a test build's profiler, on the core whose samples hold it
     *        (`host/profiler.hpp`), and after it, it takes the name back.
     * @param context This `SpareCore`.
     */
    static void RunLoop(void *context);
    /**
     * @brief The i860's program counter, for the profiler's samples of the spare core.
     * @param context The `NdI860`.
     * @return `NdI860::Pc()`.
     */
    static std::uint32_t ProgramCounter(const void *context);

    const prvsly::dimension::NdI860 *m_pCore;  ///< The i860, from the constructor; never null.
    void (*m_pRun)(void *context) = nullptr;   ///< The loop `Start()` was given; none before.
    void *m_pContext = nullptr;                ///< What the loop is given; none before `Start()`.
  };

  /**
   * @brief Runs the active board here for one scaled m68k slice, after its
   *        messages (`I860Runner::RunHere()`), and raises the board's
   *        interrupt toward the m68k where the i860 asks for it.
   * @param cycles The m68k cycles.
   */
  static void Run(int cycles);
  /**
   * @brief Grants the active board's loop on the spare core the cycles of an
   *        m68k slice, waits while the i860 is too far behind
   *        (`I860Runner::Grant()`), and raises the board's interrupt toward
   *        the m68k where the i860 asks for it.
   * @param cycles The m68k cycles.
   */
  static void TellSpareCore(int cycles);

  static i860_cpu_device *s_Active;    ///< The board selected by `set_run_func()`; none before.
  NextDimension *m_Nd;                  ///< The board that owns this adapter.
  BoardBus m_Bus;                       ///< The board's bus callbacks.
  prvsly::dimension::NdI860 m_Core;     ///< The i860 core.
  RunnerBoard m_RunnerBoard{*this};     ///< The board as the loop runs it.
  SpareCore m_SpareCore{m_Core};        ///< The core the loop runs on.
  /// The loop on the spare core; not started until `set_run_func()` wants it. Where it is not started, `Run()` runs its rounds on the emulator's thread.
  prvsly::dimension::I860Runner m_Runner;
  /// Whether the board has sent a message since the messages were last taken: `false` at the start, `true` from `message_sent()` until `RunnerBoard::TakeMessages()` clears it before it takes them. So it is `true` whenever a message waits, and once more where a message came between the clearing and the taking.
  std::atomic<bool> m_bMessageWaits{false};
  /// How many snapshots of a trap `LogActiveSnapshot()` has written for this board: `0` at the start, up to
  /// `kSnapshotsLogged` (`i860.cpp`).
  unsigned m_nSnapshotsLogged = 0;
};

#endif  // PRVSLY_EMULATOR_PREVIOUS_DIMENSION_I860_HPP_
