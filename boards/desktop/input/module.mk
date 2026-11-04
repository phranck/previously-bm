# boards/desktop/input: The desktop simulator's keyboard and mouse, and text typed on a US keyboard a key at a time.

MODULES += boards/desktop/input
boards/desktop/input.desktop := 1
boards/desktop/input.interface := boards/desktop/input/sim_input.hpp boards/desktop/input/us_typing.hpp
boards/desktop/input.sources := boards/desktop/input/sim_input.cpp boards/desktop/input/us_typing.cpp
boards/desktop/input.depends := core/concurrency core/input
boards/desktop/input.test_depends := core/testing
boards/desktop/input.tests := boards/desktop/input/input_test
boards/desktop/input/input_test.sources := boards/desktop/input/input_test.cpp boards/desktop/input/sim_input.cpp boards/desktop/input/us_typing.cpp core/input/us_layout.cpp
