/**
 * @file kept.hpp
 * @brief Things a core gives up while the work on them may still be running,
 *        kept until they are idle.
 *
 * Core 0 gives up an output once core 1 has left it (`Handoff` in
 * `core/concurrency/handoff.hpp`). Where core 1 has not left it in time, or
 * where the output's driver is still running when it is stopped, destroying
 * it would free what the work still uses. A `Kept` holds such a thing until
 * the owner's check finds it idle, and destroys it then.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_KEPT_HPP_
#define PRVSLY_CORE_CONCURRENCY_KEPT_HPP_

#include <algorithm>
#include <cstddef>
#include <memory>
#include <vector>

namespace prvsly {

/**
 * @brief The things kept back, each destroyed only once it is idle.
 * @tparam Thing What is kept. The container owns it.
 */
template <typename Thing>
class Kept {
public:
  /**
   * @brief Keeps a thing until `DropIdle()` finds it idle.
   * @param thing What to keep; `nullptr` keeps nothing.
   */
  void Keep(std::unique_ptr<Thing> thing) {
    if (thing != nullptr) {
      m_Things.push_back(std::move(thing));
    }
  }

  /**
   * @brief Destroys each kept thing that @p idle says is idle, and keeps the
   *        others.
   * @tparam Idle A callable taking `const Thing &` and returning `bool`:
   *         `true` once the thing may be destroyed.
   * @param idle Asked of each kept thing.
   */
  template <typename Idle>
  void DropIdle(Idle idle) {
    std::erase_if(m_Things, [&idle](const std::unique_ptr<Thing> &thing) { return idle(*thing); });
  }

  /**
   * @brief How many things are kept.
   * @return The number of kept things; `0` when none is kept.
   */
  [[nodiscard]] std::size_t Count() const { return m_Things.size(); }

private:
  /// The kept things, in the order they were kept; empty at the start.
  std::vector<std::unique_ptr<Thing>> m_Things{};
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_KEPT_HPP_
