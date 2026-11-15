//
// profiler_test.cpp
//
// Tests of host/profiler.hpp in a build without the profiler, as every build but a test build of the Pi's kernel
// is. The marks, the steps and a guest's program counter are called as the kernel and the emulator call them, and
// they do nothing: this program defines neither `WriteMark()` nor `RegisterGuestPc()`, so it links only because no
// call reaches them.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "host/profiler.hpp"
#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::profiler::GuestCpu;
using prvsly::profiler::Mark;
using prvsly::profiler::Step;
using prvsly::test::Check;

constexpr const char *kName = "profiler calls";
// The lane the admin's steps are given here, any but `0`.
constexpr std::uint8_t kLane = 3;

/**
 * @brief A guest's program counter, as the emulator names one.
 * @return `0`; nothing calls it without the profiler.
 */
std::uint32_t NoGuestPc(const void * /*context*/) { return 0; }

}  // namespace

int main() {
  prvsly::profiler::MarkBegin(Mark::NextFrame, 0);
  prvsly::profiler::MarkEnd(Mark::NextFrame, 0);
  { const Step request(Mark::AdminRequest, kLane); }
  { const Step write(Mark::FileWrite); }
  { const Step sync(Mark::FileSync); }
  { const Step scsi(Mark::ScsiWrite); }
  { const Step sound(Mark::SoundWrite); }
  { const Step read(Mark::FileRead); }
  { const Step look(Mark::ScreenLook); }
  prvsly::profiler::SetGuestPc(GuestCpu::M68k, NoGuestPc, nullptr);
  prvsly::profiler::SetGuestPc(GuestCpu::M68k, nullptr, nullptr);
  Check(!prvsly::profiler::kBuilt, kName,
        "a build without the profiler runs its marks, a step and a guest's program counter, and none reaches it");
  return prvsly::test::Finish();
}
