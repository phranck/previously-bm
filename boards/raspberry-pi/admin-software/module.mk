# boards/raspberry-pi/admin-software: The software catalog's file of changes and its kept covers on the card.

MODULES += boards/raspberry-pi/admin-software
boards/raspberry-pi/admin-software.interface := boards/raspberry-pi/admin-software/card_software_store.hpp
boards/raspberry-pi/admin-software.sources := boards/raspberry-pi/admin-software/card_software_store.cpp
boards/raspberry-pi/admin-software.depends := boards/raspberry-pi/storage core/text interface/admin-software
boards/raspberry-pi/admin-software.tests :=
