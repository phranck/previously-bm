/**
 * @file owner.hpp
 * @brief The C++ Core Guidelines' mark of a pointer that owns what it points
 *        to.
 *
 * `gsl::owner<T>` is the Guidelines Support Library's alias (C++ Core
 * Guidelines I.11 and R.3). It is the pointer itself, and it tells readers
 * and clang-tidy's `cppcoreguidelines-owning-memory` that whoever holds it
 * frees what it points to, once. The check knows the alias by its name,
 * `::gsl::owner`, so it is declared there, as the GSL declares it, and the
 * tree takes nothing else from the GSL. A class that holds a C resource
 * keeps it in one, so the check follows it from the call that makes it to the
 * call that frees it: `prvsly::OpenFile` in `core/storage/open_file.hpp`
 * holds a `std::FILE *` from `std::fopen()` to `std::fclose()` this way.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MEMORY_OWNER_HPP_
#define PRVSLY_CORE_MEMORY_OWNER_HPP_

#include <type_traits>

namespace gsl {

/**
 * @brief A pointer that owns what it points to, and frees it once.
 * @tparam T A pointer type, such as `std::FILE *`; any other type does not
 *         compile.
 */
template <typename T>
  requires std::is_pointer_v<T>
using owner = T;

}  // namespace gsl

#endif  // PRVSLY_CORE_MEMORY_OWNER_HPP_
