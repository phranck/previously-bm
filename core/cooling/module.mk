# core/cooling: how fast the fan runs from the SoC's temperature, and the fan's settings as values any core reads.
MODULES += core/cooling
core/cooling.interface := core/cooling/fan_policy.hpp core/cooling/fan_settings.hpp
core/cooling.sources := core/cooling/fan_policy.cpp core/cooling/fan_settings.cpp
core/cooling.depends := core/settings
core/cooling.test_depends := core/testing
core/cooling.tests := core/cooling/cooling_test
core/cooling/cooling_test.sources := core/cooling/cooling_test.cpp core/cooling/fan_policy.cpp core/cooling/fan_settings.cpp
