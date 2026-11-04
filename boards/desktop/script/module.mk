# boards/desktop/script: A line of the desktop simulator's script, the frame it runs at, its command and the command's argument.

MODULES += boards/desktop/script
boards/desktop/script.desktop := 1
boards/desktop/script.interface := boards/desktop/script/script_line.hpp
boards/desktop/script.sources := boards/desktop/script/script_line.cpp
boards/desktop/script.depends := core/numbers
boards/desktop/script.test_depends := core/testing
boards/desktop/script.tests := boards/desktop/script/script_line_test
boards/desktop/script/script_line_test.sources := boards/desktop/script/script_line_test.cpp boards/desktop/script/script_line.cpp
