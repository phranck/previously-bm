# boards/raspberry-pi/storage: The SD card's files and folders, through FatFs, its partition grown to the card, which storage holds them, and a file on it as the body of an admin's answer.

MODULES += boards/raspberry-pi/storage
boards/raspberry-pi/storage.interface := boards/raspberry-pi/storage/card.hpp boards/raspberry-pi/storage/card_devices.hpp boards/raspberry-pi/storage/card_file_body.hpp boards/raspberry-pi/storage/card_growth.hpp boards/raspberry-pi/storage/card_hold.hpp boards/raspberry-pi/storage/replaced_file.hpp
boards/raspberry-pi/storage.sources := boards/raspberry-pi/storage/card.cpp boards/raspberry-pi/storage/card_file_body.cpp boards/raspberry-pi/storage/card_growth.cpp boards/raspberry-pi/storage/replaced_file.cpp
boards/raspberry-pi/storage.depends := boards/raspberry-pi/circle core/concurrency core/storage core/text host interface/admin-frame
boards/raspberry-pi/storage.test_depends := core/testing boards/raspberry-pi/admin boards/raspberry-pi/log
boards/raspberry-pi/storage.tests := boards/raspberry-pi/storage/replaced_file_test boards/raspberry-pi/storage/card_devices_test
boards/raspberry-pi/storage/card_devices_test.sources := boards/raspberry-pi/storage/card_devices_test.cpp
boards/raspberry-pi/storage/replaced_file_test.sources := boards/raspberry-pi/storage/replaced_file_test.cpp boards/raspberry-pi/storage/replaced_file.cpp boards/raspberry-pi/storage/card_file_body.cpp boards/raspberry-pi/admin/card_listed_file_store.cpp interface/admin-listed-files/listed_files.cpp core/storage/shared_files.cpp core/text/text_line.cpp
boards/raspberry-pi/storage/replaced_file_test.flags := -isystem third_party/circle-stdlib/libs/circle/addon -isystem third_party/circle-stdlib/libs/circle/include
