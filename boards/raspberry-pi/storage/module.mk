# boards/raspberry-pi/storage: The SD card's files and folders, through FatFs, and a file on it as the body of an admin's answer.

MODULES += boards/raspberry-pi/storage
boards/raspberry-pi/storage.interface := boards/raspberry-pi/storage/card.hpp boards/raspberry-pi/storage/card_file_body.hpp boards/raspberry-pi/storage/replaced_file.hpp
boards/raspberry-pi/storage.sources := boards/raspberry-pi/storage/card.cpp boards/raspberry-pi/storage/card_file_body.cpp boards/raspberry-pi/storage/replaced_file.cpp
boards/raspberry-pi/storage.depends := core/storage core/text interface/admin-frame
boards/raspberry-pi/storage.tests :=
