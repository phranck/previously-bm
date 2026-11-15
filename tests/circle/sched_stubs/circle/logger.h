//
// logger.h
//
// Passes on the logger the host tests of `tests/circle/` share
// (`tests/circle/stubs/circle/logger.h`). The scheduler test builds without
// that folder on its include path, because the folder's stand-in for
// `CSynchronizationEvent` would take the place of Circle's own, which the
// test runs.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_SCHED_STUBS_LOGGER_H_
#define PRVSLY_TESTS_CIRCLE_SCHED_STUBS_LOGGER_H_

#include "../../stubs/circle/logger.h"

#endif  // PRVSLY_TESTS_CIRCLE_SCHED_STUBS_LOGGER_H_
