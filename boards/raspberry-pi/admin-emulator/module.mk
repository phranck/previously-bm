# boards/raspberry-pi/admin-emulator: The Pi's side of the admin's routes about the NeXT: the emulator the kernel runs, its keys and screen, and the kept pictures on the card.

MODULES += boards/raspberry-pi/admin-emulator
boards/raspberry-pi/admin-emulator.interface := boards/raspberry-pi/admin-emulator/card_pictures.hpp boards/raspberry-pi/admin-emulator/pi_emulator.hpp
boards/raspberry-pi/admin-emulator.sources := boards/raspberry-pi/admin-emulator/card_pictures.cpp boards/raspberry-pi/admin-emulator/pi_emulator.cpp
boards/raspberry-pi/admin-emulator.depends := boards/raspberry-pi/circle boards/raspberry-pi/storage core/input core/screenshot core/text emulator/previous/input emulator/previous/machine host interface/admin-emulator interface/admin-frame
boards/raspberry-pi/admin-emulator.tests :=
