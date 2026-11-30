MODULES += core/cooling
core/cooling.interface := core/cooling/fan_policy.hpp core/cooling/fan_regulator.hpp core/cooling/fan_settings.hpp
core/cooling.sources := core/cooling/fan_policy.cpp core/cooling/fan_regulator.cpp core/cooling/fan_settings.cpp
core/cooling.depends := core/settings
core/cooling.test_depends := core/testing
core/cooling.tests := core/cooling/cooling_test
core/cooling/cooling_test.sources := core/cooling/cooling_test.cpp core/cooling/fan_policy.cpp core/cooling/fan_regulator.cpp \
	core/cooling/fan_settings.cpp core/settings/settings_table.cpp core/text/span_writer.cpp
