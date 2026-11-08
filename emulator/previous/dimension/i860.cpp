/**
 * @file i860.cpp
 * @brief Previous's board-facing i860 adapter: see `i860.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/dimension/i860.hpp"

#include "emulator/previous/dimension/i860cfg.h"

#include <configuration.h>

#include "third_party/previous/src/dimension/dimension.hpp"
#include "third_party/previous/src/dimension/nd_nbic.hpp"

namespace {

/// The i860's clock in megahertz: `33`.
constexpr int kI860Mhz = 33;
/// The second byte's shift in a little-endian instruction word.
constexpr unsigned kSecondByteShift = 8U;
/// The third byte's shift.
constexpr unsigned kThirdByteShift = 16U;
/// The fourth byte's shift.
constexpr unsigned kFourthByteShift = 24U;

/** @brief Ignores the m68k cycle budget while no NeXTdimension is active. @param cycles The m68k cycles, ignored. */
extern "C" void NoI860(int cycles) {
  static_cast<void>(cycles);
}

}  // namespace

extern "C" {
/** @brief Runs the active board, or does nothing without one. */
i860_run_func i860_Run = &NoI860;
}
i860_cpu_device *i860_cpu_device::s_Active = nullptr;

std::uint8_t BoardBus::Read8(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd8_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd8_le(m_Nd, address, &value);
  }
  return static_cast<std::uint8_t>(value);
}

std::uint16_t BoardBus::Read16(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd16_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd16_le(m_Nd, address, &value);
  }
  return static_cast<std::uint16_t>(value);
}

std::uint32_t BoardBus::Read32(std::uint32_t address, bool big_endian) {
  std::uint32_t value = 0;
  if (big_endian) {
    NextDimension::i860_rd32_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_rd32_le(m_Nd, address, &value);
  }
  return value;
}

std::array<std::uint32_t, 2> BoardBus::Read64(std::uint32_t address, bool big_endian) {
  std::array<std::uint32_t, 2> value{};
  if (big_endian) {
    NextDimension::i860_rd64_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_rd64_le(m_Nd, address, value.data());
  }
  return value;
}

std::array<std::uint32_t, 4> BoardBus::Read128(std::uint32_t address, bool big_endian) {
  std::array<std::uint32_t, 4> value{};
  if (big_endian) {
    NextDimension::i860_rd128_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_rd128_le(m_Nd, address, value.data());
  }
  return value;
}

void BoardBus::Write8(std::uint32_t address, std::uint8_t value, bool big_endian) {  // NOLINT(bugprone-easily-swappable-parameters): the Bus interface keeps address before value
  const std::uint32_t word = value;
  if (big_endian) {
    NextDimension::i860_wr8_be(m_Nd, address, &word);
  } else {
    NextDimension::i860_wr8_le(m_Nd, address, &word);
  }
}

void BoardBus::Write16(std::uint32_t address, std::uint16_t value, bool big_endian) {  // NOLINT(bugprone-easily-swappable-parameters): the Bus interface keeps address before value
  const std::uint32_t word = value;
  if (big_endian) {
    NextDimension::i860_wr16_be(m_Nd, address, &word);
  } else {
    NextDimension::i860_wr16_le(m_Nd, address, &word);
  }
}

void BoardBus::Write32(std::uint32_t address, std::uint32_t value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr32_be(m_Nd, address, &value);
  } else {
    NextDimension::i860_wr32_le(m_Nd, address, &value);
  }
}

void BoardBus::Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr64_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_wr64_le(m_Nd, address, value.data());
  }
}

void BoardBus::Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) {
  if (big_endian) {
    NextDimension::i860_wr128_be(m_Nd, address, value.data());
  } else {
    NextDimension::i860_wr128_le(m_Nd, address, value.data());
  }
}

std::uint32_t BoardBus::ReadCs8(std::uint32_t address) {
  const std::uint32_t first = NextDimension::i860_cs8get(m_Nd, address);
  const std::uint32_t second = NextDimension::i860_cs8get(m_Nd, address + 1);
  const std::uint32_t third = NextDimension::i860_cs8get(m_Nd, address + 2);
  const std::uint32_t fourth = NextDimension::i860_cs8get(m_Nd, address + 3);
  return first | (second << kSecondByteShift) | (third << kThirdByteShift) | (fourth << kFourthByteShift);
}

i860_cpu_device::i860_cpu_device(NextDimension *nd) : m_Nd(nd), m_Bus(nd), m_Core(m_Bus) {}

i860_cpu_device::~i860_cpu_device() { uninit(); }

void i860_cpu_device::init() { m_Core.Reset(); }

void i860_cpu_device::uninit() {
  m_Core.Pause(true);
  if (s_Active == this) {
    s_Active = nullptr;
    i860_Run = &NoI860;
  }
}

void i860_cpu_device::set_run_func() {
  s_Active = this;
  i860_Run = &Run;
}

void i860_cpu_device::pause(bool pause) { m_Core.Pause(pause); }

bool i860_cpu_device::handle_msgs(int msg) {
  const auto messages = static_cast<unsigned>(msg);
  if ((messages & static_cast<unsigned>(MSG_I860_RESET)) != 0) {
    m_Core.Reset();
  }
  if ((messages & static_cast<unsigned>(MSG_RAISE_INTR)) != 0) {
    m_Core.SetExternalInterrupt(true);
  }
  if ((messages & static_cast<unsigned>(MSG_LOWER_INTR)) != 0) {
    m_Core.SetExternalInterrupt(false);
  }
  if ((messages & static_cast<unsigned>(MSG_DBG_BREAK)) != 0) {
    m_Core.Pause(true);
  }
  return true;
}

const char *i860_cpu_device::reports(std::uint64_t realTime, std::uint64_t hostTime) {  // NOLINT(bugprone-easily-swappable-parameters): Previous's report API supplies real time before host time
  static_cast<void>(realTime);
  static_cast<void>(hostTime);
  return "";
}

void i860_cpu_device::Run(int cycles) {
  if (s_Active == nullptr) {
    return;
  }
  NextDimension *nd = s_Active->m_Nd;
  static_cast<void>(nd->handle_msgs());
  const int host_mhz = ConfigureParams.System.nCpuFreq;
  const int count = host_mhz > 0 ? cycles * kI860Mhz / host_mhz : 0;
  for (int cycle = 0; cycle < count; ++cycle) {
    s_Active->m_Core.RunCycle();
  }
  nd_nbic_interrupt();
}
