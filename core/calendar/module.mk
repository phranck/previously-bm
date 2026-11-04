# core/calendar: The seconds since 1970 that a date and time in UTC stand for.

MODULES += core/calendar
core/calendar.interface := core/calendar/utc_seconds.hpp
core/calendar.sources := core/calendar/utc_seconds.cpp
core/calendar.depends :=
core/calendar.test_depends := core/testing
core/calendar.tests := core/calendar/utc_seconds_test
core/calendar/utc_seconds_test.sources := core/calendar/utc_seconds_test.cpp core/calendar/utc_seconds.cpp
