//
// scheduler.h
//
// Scheduler stand-in for Circle's NTP client test.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_SCHED_SCHEDULER_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_SCHED_SCHEDULER_H_

class CScheduler {
 public:
  static CScheduler *Get() {
    static CScheduler scheduler;
    return &scheduler;
  }

  void MsSleep([[maybe_unused]] unsigned milliseconds) {}
};

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_SCHED_SCHEDULER_H_
