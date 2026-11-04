# boards/raspberry-pi/admin-machine: The machine's configuration files on the card: previous.cfg and the configurations somebody saved, replaced whole.

MODULES += boards/raspberry-pi/admin-machine
boards/raspberry-pi/admin-machine.interface := boards/raspberry-pi/admin-machine/card_machine_store.hpp
boards/raspberry-pi/admin-machine.sources := boards/raspberry-pi/admin-machine/card_machine_store.cpp
boards/raspberry-pi/admin-machine.depends := boards/raspberry-pi/storage core/settings core/storage interface/admin-machine
boards/raspberry-pi/admin-machine.tests :=
