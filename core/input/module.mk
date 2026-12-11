# core/input: What the keyboards hold, the queue that passes their changes on without losing a release, what the mouse did and the movement it adds up across cores, the USB usages code names, the US keyboard's layout, the keyboard layouts the Control Board types through, and the layout Raspberry Pi Imager wrote onto the card.

MODULES += core/input
core/input.interface := core/input/usages.h core/input/held_keys.hpp core/input/key_change_queue.hpp core/input/key_state.hpp core/input/mouse_motion.hpp core/input/mouse_sums.hpp core/input/us_layout.hpp core/input/keyboard_layout.hpp core/input/keyboard_layout_table.hpp core/input/imager_keyboard.hpp
core/input.sources := core/input/key_state.cpp core/input/us_layout.cpp core/input/keyboard_layout.cpp core/input/imager_keyboard.cpp
core/input.depends := core/concurrency core/memory core/text
core/input.test_depends := core/testing
core/input.tests := core/input/input_test core/input/mouse_sums_test core/input/mouse_sums_threads_test core/input/us_layout_test core/input/keyboard_layout_test core/input/imager_keyboard_test
core/input/input_test.sources := core/input/input_test.cpp core/input/key_state.cpp
core/input/mouse_sums_test.sources := core/input/mouse_sums_test.cpp
core/input/mouse_sums_threads_test.sources := core/input/mouse_sums_threads_test.cpp
core/input/mouse_sums_threads_test.sanitizers := thread
core/input/us_layout_test.sources := core/input/us_layout_test.cpp core/input/us_layout.cpp
core/input/keyboard_layout_test.sources := core/input/keyboard_layout_test.cpp core/input/keyboard_layout.cpp core/input/us_layout.cpp
core/input/imager_keyboard_test.sources := core/input/imager_keyboard_test.cpp core/input/imager_keyboard.cpp core/input/keyboard_layout.cpp core/text/yaml_line.cpp core/text/utf8.cpp
