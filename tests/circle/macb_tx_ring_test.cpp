//
// macb_tx_ring_test.cpp
//
// Tests of how Circle's driver for the Pi 5's Ethernet controller, CMACBDevice
// (lib/macb.cpp), hands frames to the controller. The network layer sends a
// frame while IsSendFrameAdvisable() says so, in each pass of the network
// task. A driver that hands the controller one frame at a time sends one frame
// per pass, however fast the link is. These tests check that a pass hands over
// several frames, that each frame goes out whole and in order around the ring
// of descriptors, that a controller which stopped just before a frame was
// handed over is started again, and that a frame the controller never sends
// does not hold the driver for ever.
//
// The real macb.cpp runs against a stand-in of the controller in this file,
// which every register access reaches (tests/circle/macb_stubs/circle/memio.h).
// It works the transmit descriptors as the controller does: it sends the frame
// of each descriptor whose TX_USED bit is clear, sets that bit once the frame
// is sent, stops at a descriptor whose bit is set, and ignores TSTART while it
// is still transmitting. It sends only when the test says so. The test calls
// only what Circle's develop branch has, so it also builds from the Circle
// commit before the change (tests/circle/red_run.py).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/bcm2712.h>
#include <circle/macb.h>
#include <circle/memio.h>
#include <circle/netdevice.h>
#include <circle/timer.h>
#include <circle/types.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <map>
#include <vector>

#include "core/testing/check.hpp"

/// @brief Registers a net device with the network layer, which the test has
/// none of; `lib/netdevice.cpp` defines it on the board.
void CNetDevice::AddNetDevice() {}

namespace {

using prvsly::test::Check;

constexpr const char *kName = "macb tx ring";

// The controller's registers, as offsets from ARM_MACB_BASE (lib/macb.cpp).
constexpr uintptr kRegisterNCR = 0x0000;    ///< Network control.
constexpr uintptr kRegisterNSR = 0x0008;    ///< Network status.
constexpr uintptr kRegisterTSR = 0x0014;    ///< Transmit status.
constexpr uintptr kRegisterTBQP = 0x001c;   ///< The transmit descriptors' address, low 32 bits.
constexpr uintptr kRegisterMAN = 0x0034;    ///< PHY maintenance.
constexpr uintptr kRegisterMID = 0x00fc;    ///< Module ID.
constexpr uintptr kRegisterDCFG6 = 0x0294;  ///< Design configuration 6.
constexpr uintptr kRegisterTBQPH = 0x04c8;  ///< The transmit descriptors' address, high 32 bits.

// The bits the stand-in reads and answers with (lib/macb.cpp).
constexpr u32 kNCRStart = 1U << 9;      ///< NCR TSTART: start transmitting.
constexpr u32 kNCRHalt = 1U << 10;      ///< NCR THALT: stop transmitting.
constexpr u32 kNSRIdle = 1U << 2;       ///< NSR IDLE: the PHY maintenance is done.
constexpr u32 kTSRGo = 1U << 3;         ///< TSR TGO: the controller transmits.
constexpr u32 kModuleGEM = 2U << 16;    ///< MID with IDNUM `2`: the controller is a GEM.
constexpr u32 kDCFG6Address64 = 1U << 23;  ///< DCFG6 DAW64: the DMA takes 64-bit addresses.
constexpr unsigned kMANDataBits = 16;   ///< MAN: the data field, bits 0 to 15.
constexpr unsigned kMANRegisterShift = 18;  ///< MAN: where the PHY register's number starts.
constexpr unsigned kMANOperationShift = 28;  ///< MAN: where the operation starts, `2` for a read.
constexpr u32 kMANFieldMask = 0x1f;     ///< MAN: the bits of a register number.
constexpr u32 kMANOperationMask = 0x3;  ///< MAN: the bits of the operation.
constexpr u32 kMANRead = 2;             ///< MAN: the operation that reads.
constexpr u32 kTxUsed = 1U << 31;       ///< Descriptor TX_USED: the descriptor is the driver's.
constexpr u32 kTxWrap = 1U << 30;       ///< Descriptor TX_WRAP: the last descriptor of the ring.
constexpr u32 kTxLengthMask = 0x3fff;   ///< Descriptor: the frame's length.
constexpr unsigned kHighWordShift = 32;  ///< Where the high 32 bits of a 64-bit address start.

// The PHY's registers the stand-in answers, which bring a link of 1000 Mbit/s up.
constexpr u32 kPHYStatus = 1;           ///< BMSR.
constexpr u32 kPHYIdentifier = 2;       ///< PHYSID1.
constexpr u32 kPHYControl1000 = 9;      ///< CTRL1000.
constexpr u32 kPHYStatus1000 = 10;      ///< STAT1000.
constexpr u32 kPHYLinkUp = 0x0004;      ///< BMSR: the link is up.
constexpr u32 kPHYSomeIdentifier = 0x600d;  ///< PHYSID1 of a PHY that is there.
constexpr u32 kPHYAdvertise1000Full = 0x0200;  ///< CTRL1000: 1000 Mbit/s full duplex advertised.
constexpr u32 kPHYPartner1000Full = 0x0800;    ///< STAT1000: the partner does 1000 Mbit/s full duplex.

/// The pass of the network task this test plays at most, so a driver that never says no ends the loop: `64`.
constexpr unsigned kPassFramesMax = 64;
/// The frames the ring test sends: `100`, several times around a ring of descriptors.
constexpr unsigned kRingFrames = 100;
/// The frames the stand-in sends between two passes in the ring test: `3`.
constexpr unsigned kFramesBetweenPasses = 3;
/// The bytes of the test's shortest frame: `60`, the shortest Ethernet frame without its checksum.
constexpr unsigned kFrameBytesMin = 60;
/// The bytes the frames' lengths step through above the shortest: `1454`, so the longest has `1514`.
constexpr unsigned kFrameBytesSpread = 1454;
/// The bytes one frame's length lies above the one before, modulo `kFrameBytesSpread`: `97`, a prime, so the lengths
/// spread over the whole range.
constexpr unsigned kFrameLengthStep = 97;
/// The step of the byte pattern from one frame to the next: `31`, so two frames of the same length differ.
constexpr unsigned kFramePatternStep = 31;
/// The bits of a byte: `8`, by which the frame's number is split over its first two bytes.
constexpr unsigned kByteBits = 8;
/// The ticks after which the driver gives a frame up, as lib/macb.cpp's MACB_TX_TIMEOUT: `1000` microseconds.
constexpr unsigned kTxTimeoutTicks = 1000;

/// @brief A transmit descriptor, as the controller reads it (TDMADescriptor in lib/macb.cpp's header).
struct Descriptor {
  u32 addr = 0;    ///< The buffer's address, low 32 bits.
  u32 ctrl = 0;    ///< The frame's length and the descriptor's bits.
  u32 addrh = 0;   ///< The buffer's address, high 32 bits.
  u32 unused = 0;  ///< Nothing.
};

/// @brief A stand-in of the Pi 5's Ethernet controller: its registers, its PHY, and its transmit DMA.
class FakeController final : public CRegisterSpace {
 public:
  /// @brief The controller, behind every register address from now on.
  FakeController() { CRegisterSpace::Current() = this; }

  FakeController(const FakeController &) = delete;
  FakeController &operator=(const FakeController &) = delete;
  FakeController(FakeController &&) = delete;
  FakeController &operator=(FakeController &&) = delete;

  /// @brief No controller behind the addresses any longer.
  ~FakeController() override { CRegisterSpace::Current() = nullptr; }

  /// @brief Reads a register.
  /// @param ulAddress The register's address.
  /// @return NSR always idle, TSR with TGO while the controller transmits, MID of a GEM, DCFG6 with 64-bit DMA, MAN
  /// with the PHY register last read, and what was written for the others.
  u32 Read32(uintptr ulAddress) override {
    switch (ulAddress - ARM_MACB_BASE) {
      case kRegisterNSR:
        return kNSRIdle;
      case kRegisterTSR:
        return m_bGoing ? kTSRGo : 0;
      case kRegisterMID:
        return kModuleGEM;
      case kRegisterDCFG6:
        return kDCFG6Address64;
      default:
        return m_Registers[ulAddress - ARM_MACB_BASE];
    }
  }

  /// @brief Writes a register: TSTART starts a controller that does not transmit, THALT stops it, TBQP sets where
  /// it reads the next descriptor, and MAN reads or writes a PHY register.
  /// @param ulAddress The register's address.
  /// @param nValue The value.
  void Write32(uintptr ulAddress, u32 nValue) override {
    const uintptr offset = ulAddress - ARM_MACB_BASE;
    if (offset == kRegisterNCR) {
      if ((nValue & kNCRHalt) != 0) {
        m_bGoing = false;
        m_bStopping = false;
      } else if ((nValue & kNCRStart) != 0 && !m_bGoing) {
        m_bGoing = true;
      }
      nValue &= ~(kNCRStart | kNCRHalt);
    } else if (offset == kRegisterTBQP) {
      m_nIndex = 0;
    } else if (offset == kRegisterMAN) {
      nValue = Maintain(nValue);
    }
    m_Registers[offset] = nValue;
  }

  /// @brief Sends frames as the controller does, while it transmits: the frame of each descriptor whose TX_USED is
  /// clear, setting TX_USED once the frame is sent, and stops at a descriptor whose TX_USED is set.
  /// @param nFrames The frames it sends at most.
  void Transmit(unsigned nFrames) {
    for (unsigned sent = 0; m_bGoing && !m_bStopping && sent < nFrames; ++sent) {
      Descriptor &descriptor = Ring()[m_nIndex];
      if ((descriptor.ctrl & kTxUsed) != 0) {
        m_bGoing = false;
        return;
      }
      const uintptr address = (static_cast<uintptr>(descriptor.addrh) << kHighWordShift) | descriptor.addr;
      const u8 *bytes = reinterpret_cast<const u8 *>(address);
      m_Sent.emplace_back(bytes, bytes + (descriptor.ctrl & kTxLengthMask));
      descriptor.ctrl |= kTxUsed;
      m_nIndex = (descriptor.ctrl & kTxWrap) != 0 ? 0 : m_nIndex + 1;
    }
  }

  /// @brief Sends the frames handed over, then reads the next descriptor, finds TX_USED set and is about to stop:
  /// it still transmits, so it ignores TSTART until `Settle()`.
  void TransmitAndStopLate() {
    while (m_bGoing && (Ring()[m_nIndex].ctrl & kTxUsed) == 0) {
      Transmit(1);
    }
    m_bStopping = m_bGoing;
  }

  /// @brief A controller that was about to stop has stopped.
  void Settle() {
    if (m_bStopping) {
      m_bStopping = false;
      m_bGoing = false;
    }
  }

  /// @brief The frames sent, in order.
  /// @return Each frame's bytes; none at the start.
  const std::vector<std::vector<u8>> &Sent() const { return m_Sent; }

 private:
  /// @brief The transmit descriptors, where TBQP and TBQPH point.
  /// @return The first of them.
  Descriptor *Ring() {
    const uintptr address = (static_cast<uintptr>(m_Registers[kRegisterTBQPH]) << kHighWordShift) | m_Registers[kRegisterTBQP];
    return reinterpret_cast<Descriptor *>(address);
  }

  /// @brief Does what a write to MAN asks of the PHY.
  /// @param nValue The value written to MAN.
  /// @return What MAN reads afterwards: for a read, the value with the PHY register's data.
  u32 Maintain(u32 nValue) {
    const u32 phy_register = (nValue >> kMANRegisterShift) & kMANFieldMask;
    if (((nValue >> kMANOperationShift) & kMANOperationMask) != kMANRead) {
      m_PHY[phy_register] = nValue & ((1U << kMANDataBits) - 1);
      return nValue;
    }
    u32 data = m_PHY[phy_register];
    switch (phy_register) {
      case kPHYStatus:
        data = kPHYLinkUp;
        break;
      case kPHYIdentifier:
        data = kPHYSomeIdentifier;
        break;
      case kPHYControl1000:
        data = kPHYAdvertise1000Full;
        break;
      case kPHYStatus1000:
        data = kPHYPartner1000Full;
        break;
      default:
        break;
    }
    return (nValue & ~((1U << kMANDataBits) - 1)) | data;
  }

  std::map<uintptr, u32> m_Registers;  ///< What was written to each register; none at the start.
  std::map<u32, u32> m_PHY;            ///< What was written to each PHY register; none at the start.
  bool m_bGoing = false;               ///< Whether the controller transmits; `false` at the start.
  bool m_bStopping = false;            ///< Whether it is about to stop and still ignores TSTART; `false` at the start.
  unsigned m_nIndex = 0;               ///< The descriptor it reads next; `0` at the start.
  std::vector<std::vector<u8>> m_Sent;  ///< The frames sent, in order; none at the start.
};

/// @brief A driver over the stand-in, with its link up.
struct Bench {
  FakeController controller;  ///< The controller, made first so it outlives the driver.
  CMACBDevice device;         ///< The driver under test.
  bool up = false;            ///< Whether the driver started and its link is up; `false` until the bench is made.

  /// @brief Starts the driver and brings its link up, as the network layer does.
  Bench() { up = device.Initialize() && device.IsLinkUp(); }
};

/// @brief The bytes of a test frame, each frame unlike the others.
/// @param nFrame The frame's number.
/// @return Between `kFrameBytesMin` and `kFrameBytesMin + kFrameBytesSpread - 1` bytes, its number in the first two
/// and a pattern of it after them.
std::vector<u8> Frame(unsigned nFrame) {
  std::vector<u8> frame(kFrameBytesMin + (nFrame * kFrameLengthStep) % kFrameBytesSpread);
  for (std::size_t place = 0; place < frame.size(); ++place) {
    frame[place] = static_cast<u8>(nFrame * kFramePatternStep + place);
  }
  frame[0] = static_cast<u8>(nFrame);
  frame[1] = static_cast<u8>(nFrame >> kByteBits);
  return frame;
}

/// @brief Hands a frame to the driver.
/// @param bench The bench.
/// @param nFrame The frame's number.
/// @return What `SendFrame()` returned.
bool Send(Bench &bench, unsigned nFrame) {
  const std::vector<u8> frame = Frame(nFrame);
  return bench.device.SendFrame(frame.data(), static_cast<unsigned>(frame.size()));
}

/// @brief Whether the controller sent the frames from `0` to `nFrames - 1`, each whole and in order.
/// @param bench The bench.
/// @param nFrames The frames.
/// @return `true` if it did, and sent nothing else.
bool SentInOrder(const Bench &bench, unsigned nFrames) {
  if (bench.controller.Sent().size() != nFrames) {
    return false;
  }
  for (unsigned frame = 0; frame < nFrames; ++frame) {
    if (bench.controller.Sent()[frame] != Frame(frame)) {
      return false;
    }
  }
  return true;
}

/// @brief One pass of the network task hands the controller a frame for each free descriptor, not one frame.
void TestAPassHandsOverSeveralFrames() {
  Bench bench;
  Check(bench.up, kName, "the driver starts and its link comes up");
  unsigned handed = 0;
  while (handed < kPassFramesMax && bench.device.IsSendFrameAdvisable()) {
    Check(Send(bench, handed), kName, "a frame the driver advises to send is taken");
    ++handed;
  }
  Check(handed > 1, kName, "one pass hands the controller more than one frame while it has sent none");
  Check(handed < kPassFramesMax, kName, "and stops once the descriptors are taken");
  bench.controller.Transmit(handed);
  Check(SentInOrder(bench, handed), kName, "the controller sends every frame handed over, whole and in order");
}

/// @brief Frames keep their bytes while the driver goes round its descriptors many times.
void TestFramesKeepTheirBytesAroundTheRing() {
  Bench bench;
  unsigned handed = 0;
  while (handed < kRingFrames) {
    while (handed < kRingFrames && bench.device.IsSendFrameAdvisable()) {
      static_cast<void>(Send(bench, handed));
      ++handed;
    }
    bench.controller.Transmit(kFramesBetweenPasses);
  }
  for (unsigned pass = 0; pass < kRingFrames && bench.controller.Sent().size() < kRingFrames; ++pass) {
    static_cast<void>(bench.device.IsSendFrameAdvisable());
    bench.controller.Transmit(kRingFrames);
  }
  Check(SentInOrder(bench, kRingFrames), kName, "frames sent around the ring several times go out whole and in order");
}

/// @brief A controller that read a descriptor before the driver handed its frame over has stopped, and the driver
/// starts it again on its next pass.
void TestAControllerThatStoppedBeforeAFrameIsStartedAgain() {
  Bench bench;
  Check(Send(bench, 0), kName, "the first frame is taken");
  bench.controller.TransmitAndStopLate();
  Check(bench.device.IsSendFrameAdvisable() && Send(bench, 1), kName, "the second frame is taken while the controller is about to stop");
  bench.controller.Settle();
  static_cast<void>(bench.device.IsSendFrameAdvisable());
  bench.controller.Transmit(kPassFramesMax);
  Check(SentInOrder(bench, 2), kName, "the next pass starts the controller again, and the second frame goes out");
}

/// @brief The pass that starts a stopped controller again comes later than the driver's timeout, as the network task's
/// passes do, and the frame the controller is about to send still counts as handed over: every frame goes out.
void TestAControllerStartedAgainKeepsItsFrame() {
  Bench bench;
  CTimer::Get()->Advance(kTxTimeoutTicks);  // the clock of a board has run since it started, and never reads 0 here
  Check(Send(bench, 0), kName, "the first frame is taken");
  bench.controller.TransmitAndStopLate();
  Check(bench.device.IsSendFrameAdvisable() && Send(bench, 1), kName, "the second frame is taken while the controller is about to stop");
  bench.controller.Settle();
  CTimer::Get()->Advance(kTxTimeoutTicks + 1);
  unsigned handed = 2;
  while (handed < kPassFramesMax && bench.device.IsSendFrameAdvisable()) {
    static_cast<void>(Send(bench, handed));
    ++handed;
  }
  bench.controller.Transmit(kPassFramesMax);
  Check(SentInOrder(bench, handed), kName, "a pass after the timeout starts the controller again, and every frame handed over goes out in order");
}

/// @brief A frame the controller never sends is given up after the driver's timeout, so the driver takes frames again.
void TestAFrameTheControllerNeverSendsIsGivenUp() {
  Bench bench;
  CTimer::Get()->Advance(kTxTimeoutTicks);  // the clock of a board has run since it started, and never reads 0 here
  unsigned handed = 0;
  while (handed < kPassFramesMax && bench.device.IsSendFrameAdvisable()) {
    static_cast<void>(Send(bench, handed));
    ++handed;
  }
  Check(!bench.device.IsSendFrameAdvisable(), kName, "a driver whose descriptors are all taken advises no frame");
  CTimer::Get()->Advance(kTxTimeoutTicks + 1);
  Check(bench.device.IsSendFrameAdvisable(), kName, "and after its timeout it gives the oldest up and takes a frame again");
}

}  // namespace

/// @brief Runs the tests.
/// @return `0` when every check held, `1` when one failed.
int main() {
  TestAPassHandsOverSeveralFrames();
  TestFramesKeepTheirBytesAroundTheRing();
  TestAControllerThatStoppedBeforeAFrameIsStartedAgain();
  TestAControllerStartedAgainKeepsItsFrame();
  TestAFrameTheControllerNeverSendsIsGivenUp();
  return prvsly::test::Finish();
}
