/**
 * @file debug_hex_dump.cpp
 * @brief What Circle's `CNetBuffer::Dump()` calls in the host tests of `tests/circle/`.
 *
 * Circle's `lib/net/netbuffer.cpp` dumps a buffer for debugging with
 * `DebugHexDump()`, which Circle's `lib/debug.cpp` defines with the Arm
 * kernel's symbols. The tests never dump a buffer, so this stand-in does
 * nothing. Every test that links Circle's TCP objects links it
 * (`CIRCLE_TCP_OBJECTS` in `tests/circle/module.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

/**
 * @brief Dumps memory; does nothing on the host.
 * @param pStart Unused.
 * @param nBytes Unused.
 * @param pSource Unused.
 * @param nFlags Unused.
 */
void DebugHexDump([[maybe_unused]] const void *pStart, [[maybe_unused]] unsigned nBytes,
                  [[maybe_unused]] const char *pSource, [[maybe_unused]] unsigned nFlags) {}
