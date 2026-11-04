/**
 * @file connection_table.hpp
 * @brief Which clients the admin keeps connected: a table of slots, a share of them for each source, and the oldest idle one that gives way.
 *
 * One client that opens connections and keeps them idle must not lock the
 * others out. So a source holds at most `kConnectionsPerSource` slots, and a
 * connection from a source that holds its share takes the slot of that
 * source's own connection idle the longest. A connection that arrives when
 * the table is full takes the slot of the one that has been idle the longest.
 * A connection is refused only when every connection that could give way is
 * busy with a request. The table decides and keeps no socket: the
 * server owns a connection for each slot. Pure, so `connection_table_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_TABLE_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_TABLE_HPP_

#include "interface/admin-access/source_address.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::admin {

/// The connections the admin keeps at once: `16`.
inline constexpr std::size_t kConnectionSlots = 16;

/// The slots one source holds at most: `4`.
inline constexpr unsigned kConnectionsPerSource = 4;

/// What the table decided about a connection that arrived.
enum class AdmissionKind : std::uint8_t {
  kRefused,   ///< Every connection that could give way is busy with a request; the server closes the new connection. The default.
  kAdmitted,  ///< `Admission::slot` was free; the server serves the new connection there.
  kReplaced,  ///< `Admission::slot` was held by the connection idle the longest, among its source's if the source held its share; the server closes that one and serves the new one there.
};

/** @brief What the table decided, and where. */
struct Admission {
  AdmissionKind kind = AdmissionKind::kRefused;  ///< The decision; `kRefused` by default.
  std::size_t slot = 0;                          ///< The slot for `kAdmitted` and `kReplaced`, from `0` to `kConnectionSlots - 1`; `0` by default.
};

/** @brief The slots of the connections, and who holds them. */
class ConnectionTable {
public:
  /**
   * @brief Decides about a connection that arrived, and takes its slot.
   * @param source The address it connected from.
   * @param now The time in seconds; the new connection counts as busy from it.
   * @return Where it is served, or that it is refused.
   */
  [[nodiscard]] Admission Admit(SourceAddress source, double now);

  /**
   * @brief Frees a slot, as the server does when it closes the connection there.
   * @param slot A slot from `Admit()`; a slot that is free stays free.
   */
  void Release(std::size_t slot);

  /**
   * @brief Says whether the connection in a slot waits for a request or is busy with one.
   * @param slot A slot from `Admit()`.
   * @param idle `true` while the connection waits for the first byte of a request, `false` while it is busy.
   * @param now The time in seconds; a connection that turns idle is idle from it.
   */
  void SetIdle(std::size_t slot, bool idle, double now);

  /**
   * @brief How many slots a source holds.
   * @param source Any address.
   * @return The slots it holds, from `0` to `kConnectionsPerSource`.
   */
  [[nodiscard]] unsigned HeldBy(SourceAddress source) const;

private:
  /**
   * @brief The slot whose connection has been idle the longest.
   * @param source Only the slots this source holds count; every slot counts if none.
   * @return The slot; `std::nullopt` if no connection counted is idle.
   */
  [[nodiscard]] std::optional<std::size_t> IdlestSlot(std::optional<SourceAddress> source) const;

  /**
   * @brief Gives a slot to a new connection in place of the one served there.
   * @param slot The slot; none means nothing can give way.
   * @param source The address of the new connection.
   * @param now The time in seconds.
   * @return `kReplaced` with the slot, or `kRefused` for none.
   */
  [[nodiscard]] Admission Replace(std::optional<std::size_t> slot, SourceAddress source, double now);

  /** @brief One slot. */
  struct Slot {
    bool used = false;         ///< Whether a connection is served there; `false` by default.
    bool idle = false;         ///< Whether it waits for a request; `false` by default.
    SourceAddress source = 0;  ///< Where it came from; `0` by default.
    double idle_since = 0.0;   ///< The time it turned idle, in seconds; `0` by default.
  };

  std::array<Slot, kConnectionSlots> m_Slots{};  ///< The slots, all free at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_CONNECTION_TABLE_HPP_
