# boards/raspberry-pi/settings: The Pi's settings, from cmdline.txt and the card's settings file.

MODULES += boards/raspberry-pi/settings
boards/raspberry-pi/settings.interface := boards/raspberry-pi/settings/card_settings.hpp
boards/raspberry-pi/settings.sources := boards/raspberry-pi/settings/card_settings.cpp
boards/raspberry-pi/settings.depends := boards/raspberry-pi/log boards/raspberry-pi/storage core/settings
boards/raspberry-pi/settings.tests :=
