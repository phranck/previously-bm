/**
 * @file json_bodies.hpp
 * @brief JSON bodies too large for an answer's own buffer, written by a route into bodies it keeps and handed to the answer as a `BodySource`.
 *
 * An answer's own body holds `kAnswerBodyBytesMax` bytes, and the tree of the
 * card or the state of the disks is more. A connection reads a body source
 * piece by piece while other connections are served in between, so a body
 * must stay as it is until its answer is out. A set of routes therefore keeps
 * a few bodies, and a request takes one that is not held: one never taken, or
 * one its connection gave back (`BodySource::Release()`) because it was read
 * whole, could not be read on, or the connection ended. A body that goes out
 * slowly is held for as long as it takes. Pure, so `json_bodies_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_

#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::admin {

/// The bytes of one kept JSON body: `65536`. A route whose body grows past it answers `500`.
inline constexpr std::size_t kJsonBodyBytesMax = std::size_t{64} * 1024;

/// How many bodies one set of routes keeps: `4`. A request finding all of them held is answered `503` with `kReasonBodiesBusy`.
inline constexpr std::size_t kJsonBodiesMax = 4;

/** @brief One kept JSON body. */
class JsonBody final : public BodySource {
public:
  JsonBody() = default;

  /**
   * @brief Takes the body for a new answer: what it held goes, and it is held until `Release()`.
   * @return The writer of the new body, valid until the body is taken again.
   */
  [[nodiscard]] json::Writer &Begin();

  /**
   * @brief Ends the body written since `Begin()`.
   * @return `true` if it is whole JSON; `false` if the writer ran out of room or was misused, and then the body is empty.
   */
  [[nodiscard]] bool Finish();

  /**
   * @brief Whether a request may take the body.
   * @return `true` if it was never taken or was given back since `Begin()`; `false` while an answer holds it, however long that takes.
   */
  [[nodiscard]] bool Free() const { return !m_bTaken; }

  /**
   * @brief How many bytes the body has.
   * @return The bytes of the body `Finish()` ended; `0` before.
   */
  [[nodiscard]] std::size_t Size() const override { return m_nSize; }

  /**
   * @brief Copies a piece of the body.
   * @param offset Where the piece starts.
   * @param out Where the piece goes.
   * @return The bytes copied; `0` if @p offset is not inside the body.
   */
  [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override;

  /** @brief Gives the body back, so the next request may take it: the connection calls it when it is done, and a route that took it and hands it to no answer calls it as well. */
  void Release() const override { m_bTaken = false; }

private:
  std::array<char, kJsonBodyBytesMax> m_Bytes{};  ///< The body; all `0` at the start.
  std::optional<json::Writer> m_Writer;           ///< The writer since `Begin()`; none at the start.
  std::size_t m_nSize = 0;                        ///< The bytes of the ended body; `0` at the start.
  // Giving the body back changes nothing a reader of it sees, so `Release()` stays `const`, as `BodySource` has it.
  mutable bool m_bTaken = false;                  ///< Whether an answer holds the body; `false` at the start.
};

/** @brief The bodies one set of routes keeps. */
class JsonBodies {
public:
  /**
   * @brief A body that is free, for the caller to begin at once (`JsonBody::Begin()`), which holds it.
   * @return The body; `nullptr` if every one is held.
   */
  [[nodiscard]] JsonBody *Take();

private:
  std::array<JsonBody, kJsonBodiesMax> m_Bodies{};  ///< The bodies; none taken at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_JSON_BODIES_HPP_
