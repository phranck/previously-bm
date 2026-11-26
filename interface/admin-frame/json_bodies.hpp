/**
 * @file json_bodies.hpp
 * @brief JSON answers too large for an answer's own buffer, written into bodies a set of routes lends (`BodyLeases`) and handed to the answer as a `BodySource`.
 *
 * An answer's own body holds `kAnswerBodyBytesMax` bytes, and the tree of the
 * card, the state of the disks or the software catalog is more. A connection
 * reads a body source piece by piece while other connections are served in
 * between, so a body must stay as it is until its answer is out. A set of
 * routes therefore lends its bodies (`BodyLeases`): a request takes one that
 * no answer holds, writes its JSON into it in a room that doubles while the
 * value does not fit (`json::WriteGrowingText()`), and the connection gives it
 * back when it is done with it. Pure, so `json_bodies_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_

#include "interface/admin-frame/answer.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-http/response_head.hpp"
#include "interface/admin-json/json_text.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstddef>
#include <span>
#include <string>

namespace prvsly::admin {

/// The room a JSON answer is first written into: `65536` bytes, which doubles while the answer does not fit.
inline constexpr std::size_t kJsonBodyRoomStart = std::size_t{64} * 1024;

/// The most room a JSON answer is given: `8388608` bytes. An answer that does not fit is `500` with `kReasonServerError`.
inline constexpr std::size_t kJsonBodyRoomMost = std::size_t{8} * 1024 * 1024;

/// The room `SendJson()` and `SendJsonIn()` write an answer into unless the caller names another: from `kJsonBodyRoomStart` up to `kJsonBodyRoomMost`, on one line.
inline constexpr json::TextRoom kJsonBodyRoom{.start = kJsonBodyRoomStart, .most = kJsonBodyRoomMost};

/// How many bodies one set of routes lends at once: `4`. A request finding all of them lent is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kJsonBodiesMax = 4;

/**
 * @brief One JSON answer, kept as text.
 *
 * Its text keeps the room of the largest answer it held, so a body lent again
 * and again allocates only when a larger answer comes.
 */
class JsonBody final : public BodySource {
public:
  JsonBody() = default;

  /**
   * @brief Writes a new answer over what the body held.
   * @tparam WriteValue Something callable with a `json::Writer &` at a value's place, which writes the whole value each time it is called.
   * @param room The room to start with and the most room (`json::WriteGrowingText()`).
   * @param write_value Writes the value, once for each room tried.
   * @return `true` once the value fits; `false` if it fits no room up to `room.most` or the writer was misused, and then the body is empty.
   */
  template <typename WriteValue>
  [[nodiscard]] bool Write(const json::TextRoom &room, const WriteValue &write_value) {
    return json::WriteGrowingText(m_Text, room, write_value);
  }

  /**
   * @brief How many bytes the body has.
   * @return The bytes of the answer `Write()` wrote; `0` at the start and after a `Write()` that failed.
   */
  [[nodiscard]] std::size_t Size() const override { return m_Text.size(); }

  /**
   * @brief Copies a piece of the body.
   * @param offset Where the piece starts.
   * @param out Where the piece goes.
   * @return The bytes copied; `0` if @p offset is not inside the body.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override;

private:
  std::string m_Text{};  ///< The answer; empty at the start.
};

/// The JSON bodies one set of routes lends, `kJsonBodiesMax` of them.
using JsonBodies = BodyLeases<JsonBody, kJsonBodiesMax>;

/**
 * @brief Writes a JSON answer into a body already lent to it and hands the body to the answer.
 *
 * The answer's status and reason stay as the caller set them; where the value
 * does not fit, the body is given back and the answer is `500` with
 * `kReasonServerError` instead.
 *
 * @tparam Lease A `BodyLeases<JsonBody, Count>::Lease`.
 * @tparam WriteValue Something callable with a `json::Writer &` at a value's place, which writes the whole value each time it is called.
 * @param lease The body, taken for this answer.
 * @param answer Where the answer goes.
 * @param write_value Writes the value.
 * @param room The room to write it into; `kJsonBodyRoom` by default.
 */
template <typename Lease, typename WriteValue>
void SendJsonIn(Lease &lease, Answer &answer, const WriteValue &write_value, const json::TextRoom &room = kJsonBodyRoom) {
  if (!lease.Held().Write(room, write_value)) {
    lease.Release();  // no answer reads it, so no connection gives it back
    answer.Refuse(http::kStatusServerError, kReasonServerError);
    return;
  }
  answer.SetSource(lease, kJsonContentType);
}

/**
 * @brief Sends one JSON value through a body lent to the answer.
 * @tparam Count How many bodies @p bodies lends.
 * @tparam WriteValue Something callable with a `json::Writer &` at a value's place, which writes the whole value each time it is called.
 * @param answer Where the answer goes: `503` with `kReasonBodiesBusy` where every body is lent, otherwise as `SendJsonIn()` has it.
 * @param bodies The bodies to lend.
 * @param write_value Writes the value.
 * @param room The room to write it into; `kJsonBodyRoom` by default.
 */
template <std::size_t Count, typename WriteValue>
void SendJson(Answer &answer, BodyLeases<JsonBody, Count> &bodies, const WriteValue &write_value, const json::TextRoom &room = kJsonBodyRoom) {
  typename BodyLeases<JsonBody, Count>::Lease *lease = bodies.Take();
  if (lease == nullptr) {
    answer.Refuse(http::kStatusUnavailable, kReasonBodiesBusy);
    return;
  }
  SendJsonIn(*lease, answer, write_value, room);
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_
