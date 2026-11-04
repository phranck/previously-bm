# core/idle: How long a core has waited, kept by the core and read by any other, and what that makes of each of the Pi's cores and of the emulator on core 1.

MODULES += core/idle
core/idle.interface := core/idle/core_meters.hpp core/idle/idle_meter.hpp
core/idle.sources :=
core/idle.depends :=
core/idle.test_depends := core/testing
core/idle.tests := core/idle/core_meters_test core/idle/idle_meter_test
core/idle/core_meters_test.sources := core/idle/core_meters_test.cpp
core/idle/idle_meter_test.sources := core/idle/idle_meter_test.cpp
