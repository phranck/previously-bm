/**
 * @file cockpit.hpp
 * @brief A single outstanding Cockpit operation against a published F12 frame.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_COCKPIT_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_COCKPIT_HPP_

#include "core/concurrency/turn.hpp"
#include "core/settings/utcp_open.hpp"

#include "core/storage/boot_medium.hpp"
#include "core/storage/emmc_runtime.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::cockpit {
/// Only semantic actions. Confirm opens a panel, never answers a question.
enum class Action : std::uint8_t {
  Open, ///< Request F12.
  Close, ///< Hide the Cockpit.
  Menu, ///< Focus the menu.
  Next, ///< Move forward.
  Previous, ///< Move backward.
  Confirm, ///< Open the lit panel.
  Cancel, ///< Dismiss without accepting.
  Emmc, ///< Raise eMMC-Memory.
  Images, ///< Choose FAT32.
  Single, ///< Choose one disk.
  Multiple, ///< Choose several disks.
  Smaller, ///< Reduce disk size.
  Larger, ///< Increase disk size.
  Fewer, ///< Reduce disk count.
  More, ///< Increase disk count.
  Preview, ///< Ask with Cancel focused.
};
/// Wire names in Action order.
inline constexpr std::array<std::string_view, static_cast<unsigned>(Action::Preview) + 1> names{
    "open", "close", "menu", "next", "previous", "confirm", "cancel", "emmc", "images", "single",
    "multiple", "smaller", "larger", "fewer", "more", "preview"};

/// Storage geometry from the mounted layout, independent of tentative choices.
struct Storage {
  std::string_view state = "absent"; ///< Boot inspection result.
  unsigned capacity = 0; ///< Whole MiB.
  unsigned boot = 0; ///< MiB through the boot partition.
  unsigned free = 0; ///< Unallocated MiB.
  unsigned allocated = 0; ///< Published target mask.
  bool confirmed = false; ///< A local allocation awaits shutdown.
};

/// Mounted layout, as distinct from the pending preview.
/// @return Storage figures in the same whole MiB as the panel.
inline Storage MountedStorage() {
  if (card::mounted_device != card::Device::EmbeddedMmc) {
    return {};
  }
  const auto &layout = emmc::medium.layout;
  constexpr std::array<std::string_view, 5> states{"unsafe", "available", "full", "interrupted", "ready"};
  Storage storage{.state = states.at(static_cast<unsigned>(layout.state))};
  if (layout.state != emmc::State::Unsafe) {
    const auto &plan = layout.plan;
    storage.capacity = plan.capacity / emmc::unit;
    storage.boot = plan.start / emmc::unit;
    storage.free = (plan.capacity - plan.start) / emmc::unit;
    if (layout.state == emmc::State::Ready) {
      storage.free -= plan.Partition().length / emmc::unit;
      storage.allocated = plan.targets;
    }
  }
  storage.confirmed = emmc::medium.confirmed.has_value();
  return storage;
}

/// Maximum enabled controls in a panel.
inline constexpr std::size_t kControls = 16;

/// One bounded view. All strings refer to static labels, never typed text.
struct View {
  bool open = false; ///< Whether the Cockpit is shown.
  std::string_view panel{}; ///< Key window.
  std::string_view selection{}; ///< Lit menu entry.
  std::string_view focus{}; ///< Active control or button.
  std::string_view dialog{}; ///< Modal interaction.
  std::array<std::string_view, kControls> controls{}; ///< Enabled panel controls.
  std::array<bool, names.size()> actions{}; ///< Remote operations allowed now.
  Storage storage{}; ///< Mounted layout.
  std::string_view mode{}; ///< Selected allocation mode.
  bool offered = false; ///< A validated preview is available.
  unsigned used = 0; ///< Preview partition MiB.
  unsigned targets = 0; ///< Preview target mask.
  unsigned disk = 0; ///< Preview MiB per disk.
  /// Allow a single action.
  /// @param action Operation enabled for this frame.
  void Allow(Action action) { actions.at(static_cast<unsigned>(action)) = true; }
};

/// One atomic copy for the HTTP handler.
struct Snapshot {
  View view{}; ///< Last frame.
  unsigned revision = 1; ///< Changes on input even when the focus returns.
  unsigned applied = 0; ///< Revision whose operation last reached the front.
  bool pending = false; ///< Awaiting the emulator's next publication.
  bool remote = false; ///< Opened remotely without subsequent local changes.
};

/// The admin queues one operation. Only the emulator consumes and publishes.
class Channel {
public:
  /// Read without holding the turn during JSON generation.
  /// @return A coherent copy.
  Snapshot Read() {
    const auto turn = Turn::Take(m_Busy);
    return m_State;
  }

  /// Queue only an operation advertised on this exact frame.
  /// @param revision Observed revision.
  /// @param action Requested operation.
  /// @return Whether accepted for processing.
  bool Post(unsigned revision, Action action) {
    const auto turn = Turn::Take(m_Busy);
    if (!UtcpOpen() || m_State.pending || revision != m_State.revision ||
        !m_State.view.actions.at(static_cast<unsigned>(action))) {
      return false;
    }
    m_State.pending = true;
    m_Action = action;
    m_Waiting.store(true, std::memory_order_release);
    return true;
  }

  /// Consume once and retain the reservation through redraw.
  /// @return A semantic operation if still enabled.
  std::optional<Action> Take() {
    if (!m_Waiting.load(std::memory_order_acquire)) {
      return {};
    }
    const auto turn = Turn::Take(m_Busy);
    if (!m_Action) {
      return {};
    }
    const auto action = m_Action;
    m_Waiting.store(false, std::memory_order_relaxed);
    m_Action.reset();
    if (!UtcpOpen()) {
      m_State.pending = false;
      ++m_State.revision;
      return {};
    }
    m_State.remote = true;
    return action;
  }

  /// Replace the previous frame, invalidating queued work on local input.
  /// @param view New state, empty after closing.
  /// @param local Local input has taken control.
  void Publish(View view = {}, bool local = false) {
    const auto turn = Turn::Take(m_Busy);
    if (m_State.pending && !m_Action && !local) {
      m_State.applied = m_State.revision;
    }
    m_Waiting.store(false, std::memory_order_relaxed);
    m_Action.reset();
    m_State.pending = false;
    m_State.remote = m_State.remote && view.open && !local;
    if (!m_State.remote) {
      view.actions.fill(false);
      if (!view.open) {
        view.Allow(Action::Open);
      }
    }
    m_State.view = view;
    ++m_State.revision;
  }

private:
  std::atomic<bool> m_Waiting{false}; ///< Keep idle ticks read-only.
  std::atomic_flag m_Busy{}; ///< Guards only bounded copies.
  Snapshot m_State{}; ///< No actions until the front is ready.
  std::optional<Action> m_Action{}; ///< Unconsumed request.
};

/// One F12 front per machine.
inline Channel channel; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): synchronized across cores
} // namespace prvsly::cockpit
#endif
