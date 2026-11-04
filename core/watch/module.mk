# core/watch: Core 0's watch over core 1, and the power button's debouncing.

MODULES += core/watch
core/watch.interface := core/watch/core1_watch.hpp core/watch/power_button.hpp
core/watch.sources := 
core/watch.depends := 
core/watch.test_depends := core/testing
core/watch.tests := core/watch/watch_test
core/watch/watch_test.sources := core/watch/watch_test.cpp
