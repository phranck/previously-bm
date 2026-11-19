/**
 * @file debug.cpp
 * @brief What Circle's code calls of `lib/debug.cpp` in the host tests of `tests/circle/`.
 *
 * Circle's `lib/debug.cpp` dumps memory and scans the stack for return
 * addresses with the Arm kernel's symbols, which the host does not have.
 * `lib/net/netbuffer.cpp` dumps a buffer for debugging with `DebugHexDump()`,
 * which the tests never ask for, `lib/heapallocator.cpp` logs the stack
 * with `DebugStackTrace()` before it reports a block it does not free, and
 * `lib/bcmpropertytags.cpp` logs it after a call it refuses. The heap test and
 * the property tag test check the logger's message instead. So both
 * stand-ins do nothing. Every test that links Circle's TCP objects, its
 * heap allocator or its property tags links this file (`CIRCLE_DEBUG_OBJECT`
 * in `tests/circle/module.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include <circle/types.h>

/**
 * @brief Dumps memory; does nothing on the host.
 * @param pStart Unused.
 * @param nBytes Unused.
 * @param pSource Unused.
 * @param nFlags Unused.
 */
void DebugHexDump([[maybe_unused]] const void *pStart, [[maybe_unused]] unsigned nBytes,
                  [[maybe_unused]] const char *pSource, [[maybe_unused]] unsigned nFlags) {}

/**
 * @brief Logs the words on the stack that look like return addresses into the kernel; does nothing on the host.
 * @param pStackPtr Unused.
 * @param pSource Unused.
 */
void DebugStackTrace([[maybe_unused]] const uintptr *pStackPtr, [[maybe_unused]] const char *pSource) {}
