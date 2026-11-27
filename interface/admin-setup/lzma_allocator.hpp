/**
 * @file lzma_allocator.hpp
 * @brief The memory the LZMA SDK's decoder asks for, from the heap and checked.
 *
 * The decoder (`third_party/lzma-sdk/LzmaDec.h`) takes its allocator as an
 * `ISzAlloc` of two C functions. This one allocates with `std::nothrow`, so
 * a request the heap cannot meet is a null result, which the decoder answers
 * with `SZ_ERROR_MEM`, rather than an exception the kernel has no handler
 * for (SEI CERT MEM52-CPP). `seven_zip.cpp` unpacks the headers with it and
 * `disk_unpacker.cpp` keeps its probabilities there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_LZMA_ALLOCATOR_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_LZMA_ALLOCATOR_HPP_

#include <7zTypes.h>

namespace prvsly::admin {

/// The allocator every call of the LZMA SDK's decoder is given: the heap through `operator new` with `std::nothrow`, and `operator delete`.
extern const ISzAlloc kLzmaAllocator;

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_LZMA_ALLOCATOR_HPP_
