# boards/raspberry-pi/display/board: The direct display driver and registers of the board the kernel is built for.

MODULES += boards/raspberry-pi/display/board
boards/raspberry-pi/display/board.interface := boards/raspberry-pi/display/board/display.hpp boards/raspberry-pi/display/board/plugged_ports.hpp boards/raspberry-pi/display/board/regs.hpp
boards/raspberry-pi/display/board.sources := 
boards/raspberry-pi/display/board.depends := boards/raspberry-pi/display boards/raspberry-pi/display/pi4 boards/raspberry-pi/display/pi5
boards/raspberry-pi/display/board.tests := 
