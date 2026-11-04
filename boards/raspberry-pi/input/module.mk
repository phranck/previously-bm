# boards/raspberry-pi/input: The Pi's USB keyboards and mice.

MODULES += boards/raspberry-pi/input
boards/raspberry-pi/input.interface := boards/raspberry-pi/input/keyboards.hpp boards/raspberry-pi/input/log_source.hpp boards/raspberry-pi/input/mouse.hpp
boards/raspberry-pi/input.sources := boards/raspberry-pi/input/keyboards.cpp boards/raspberry-pi/input/mouse.cpp
boards/raspberry-pi/input.depends := boards/raspberry-pi/circle boards/raspberry-pi/log core/concurrency core/input
boards/raspberry-pi/input.tests :=
