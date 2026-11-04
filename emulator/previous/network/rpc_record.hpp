/**
 * @file rpc_record.hpp
 * @brief An RPC record over TCP, its fragments joined.
 *
 * Over TCP, an RPC message is a record of one or more fragments, each a
 * 4-byte mark, big endian, whose top bit says the fragment is the record's
 * last and the rest its length, then the fragment's bytes (RFC 5531,
 * section 11). A record can arrive in pieces, an NFS write split over
 * several of the NeXT's packets, so what has arrived is kept until the
 * record's last fragment is whole (`PollStream` in `server_sockets.cpp`).
 * Pure, so `network_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_NETWORK_RPC_RECORD_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_NETWORK_RPC_RECORD_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly {

/// The bytes of a record's mark: `4`. A request is handed to its server
/// without them, and an answer gets them in front (`Deliver` and
/// `csocket_send` in `server_sockets.cpp`).
inline constexpr std::size_t kRecordMarkBytes = 4;
/// The mark's bit that says the fragment is the record's last:
/// `0x80000000`, the top one. The rest of the mark is the fragment's
/// length. `JoinRecord()` sets it in the mark of the record it joins, and
/// every answer is one fragment with it set (`csocket_send`).
inline constexpr std::uint32_t kRecordLastFragment = 0x80000000U;

/** @brief A whole record, as `JoinRecord()` found and joined it. */
struct JoinedRecord {
  /// The bytes of what arrived the record took, every fragment's mark with
  /// them; what arrived after them belongs to the next record.
  std::size_t received = 0;
  /// The record's bytes once joined: one mark, `kRecordMarkBytes`, and
  /// every fragment's bytes behind it, in their order. `Deliver` hands the
  /// server these less the mark.
  std::size_t joined = 0;
};

/**
 * @brief Joins a record's fragments, once its last one has arrived whole.
 *
 * Until then nothing in @p received changes. Then the fragments' bytes are
 * moved together behind the first mark, the other marks dropped, and the
 * first mark says their whole length with `kRecordLastFragment` set, so the
 * record looks as one of a single fragment does. A record of one fragment
 * stays as it came.
 *
 * @param received What arrived, from the record's first mark; any size.
 * @return The record's sizes once its last fragment is whole, at most the
 *         size of @p received; `std::nullopt` before that.
 */
[[nodiscard]] std::optional<JoinedRecord> JoinRecord(std::span<std::uint8_t> received);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_NETWORK_RPC_RECORD_HPP_
