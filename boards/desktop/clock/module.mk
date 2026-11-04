# boards/desktop/clock: The desktop simulator's clock, virtual time or the host's, and a display's refreshes on it.

MODULES += boards/desktop/clock
boards/desktop/clock.desktop := 1
boards/desktop/clock.interface := boards/desktop/clock/sim_clock.hpp
boards/desktop/clock.sources := boards/desktop/clock/sim_clock.cpp
boards/desktop/clock.depends :=
boards/desktop/clock.test_depends := core/testing
boards/desktop/clock.tests := boards/desktop/clock/sim_clock_test
boards/desktop/clock/sim_clock_test.sources := boards/desktop/clock/sim_clock_test.cpp boards/desktop/clock/sim_clock.cpp
