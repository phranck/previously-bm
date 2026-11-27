/**
 * @file body_leases.hpp
 * @brief Bodies a set of routes lends to one answer each, and takes back only once that answer's connection is done with it.
 *
 * A connection reads a body from its source piece by piece while other
 * connections are served in between, so a body that a second request wrote
 * over would reach the first browser as part of the wrong file. Every body
 * that changes from one answer to the next is therefore lent: a request takes
 * one that no answer holds, and the connection gives it back when it has read
 * it whole, stopped reading it, or ended (`BodySource::Release()`). Where
 * every body is lent or a body's buffer cannot be allocated, the request is
 * answered `503` with `kReasonBodiesBusy`, never with another request's body.
 * Pure, so `body_leases_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_BODY_LEASES_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_BODY_LEASES_HPP_

#include "interface/admin-frame/body_source.hpp"
#include "interface/admin-frame/connection_table.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::admin {

/// How many bodies of a kind that is cheap to hold, such as a file on the card read piece by piece, a set lends at once: `kConnectionSlots`, `16`, one for each connection the admin keeps, so such a body is never refused.
inline constexpr std::size_t kBodiesPerConnection = kConnectionSlots;

/** @brief What came of opening a body to lend. */
enum class BodyOpen : std::uint8_t {
  kOpened,  ///< The body is lent to the answer.
  kAbsent,  ///< There is nothing of that name, or it cannot be opened, and nothing is lent; the default.
  kBusy,    ///< Every body is lent or its buffer cannot be allocated; the request is answered `503` with `kReasonBodiesBusy`.
};

/** @brief A body opened to be lent to an answer. */
struct OpenedBody {
  const BodySource *body = nullptr;     ///< The body, lent until its connection releases it; `nullptr` by default and unless `outcome` is `kOpened`.
  BodyOpen outcome = BodyOpen::kAbsent;  ///< What came of the opening; `kAbsent` by default.
};

/**
 * @brief A fixed number of bodies of one kind, each lent to one answer at a time.
 * @tparam Body The kind of body, a `BodySource` that can be made without arguments.
 * @tparam Count How many there are, at least `1`; a request that finds them all lent gets none.
 */
template <typename Body, std::size_t Count>
class BodyLeases {
public:
  static_assert(Count > 0, "a set lends at least one body");

  /** @brief One body, and whether an answer holds it. */
  class Lease final : public BodySource {
  public:
    /**
     * @brief The body itself, for the route to fill before it hands the lease to the answer.
     * @return It.
     */
    [[nodiscard]] Body &Held() { return m_Body; }

    /**
     * @brief How many bytes the body has.
     * @return The body's `Size()`.
     */
    [[nodiscard]] std::size_t Size() const override { return m_Body.Size(); }

    /**
     * @brief Reads a piece of the body.
     * @param offset Where the piece starts.
     * @param out Where the piece goes.
     * @return The body's `Read()`.
     */
    [[nodiscard]] std::size_t Read(std::size_t offset, std::span<char> out) const override { return m_Body.Read(offset, out); }

    /**
     * @brief Releases the held body and gives its slot back exactly once per lease.
     *
     * The body's hook closes resources such as a card file. Bodies without one,
     * including duck-typed recorder bodies, need no call. Repeated Release()
     * calls do nothing.
     */
    void Release() const override {
      if (m_bLent) {
        if constexpr (requires { m_Body.Release(); }) {
          m_Body.Release();
        }
        m_bLent = false;
      }
    }

    /**
     * @brief Whether an answer holds the body.
     * @return `true` from `BodyLeases::Take()` to `Release()`; `false` at the start.
     */
    [[nodiscard]] bool Lent() const { return m_bLent; }

  private:
    friend class BodyLeases;

    Body m_Body{};  ///< The body; as `Body` makes it at the start.
    // Giving the body back changes nothing a reader of it sees, so `Release()` stays `const`, as `BodySource` has it.
    mutable bool m_bLent = false;  ///< Whether an answer holds it; `false` at the start.
  };

  /**
   * @brief Lends a body that no answer holds.
   * @return The lease, held until `Lease::Release()`; `nullptr` if all `Count` are lent.
   */
  [[nodiscard]] Lease *Take() {
    for (Lease &lease : m_Leases) {
      if (!lease.m_bLent) {
        lease.m_bLent = true;
        return &lease;
      }
    }
    return nullptr;
  }

  /**
   * @brief How many bodies are lent now.
   * @return From `0`, at the start, to `Count`.
   */
  [[nodiscard]] std::size_t LentCount() const {
    std::size_t lent = 0;
    for (const Lease &lease : m_Leases) {
      if (lease.Lent()) {
        ++lent;
      }
    }
    return lent;
  }

private:
  std::array<Lease, Count> m_Leases{};  ///< The bodies; none lent at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_BODY_LEASES_HPP_
