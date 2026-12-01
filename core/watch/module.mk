# core/watch: Core 0's watch over core 1, the power button's debouncing, and
# the ports a cable was plugged into, and where the picture goes as displays
# come and go.

MODULES += core/watch
core/watch.interface := core/watch/core1_watch.hpp core/watch/held_signal.hpp core/watch/display_plan.hpp core/watch/plug_watch.hpp
core/watch.sources := 
core/watch.depends := 
core/watch.test_depends := core/testing
core/watch.tests := core/watch/watch_test
core/watch/watch_test.sources := core/watch/watch_test.cpp
