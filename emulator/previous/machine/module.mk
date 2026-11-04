# emulator/previous/machine: The NeXT as a machine: Previous started and run, paused, switched off and on, its display's pace, the requests to restart it or switch the Pi off, Previous's settings on the card and its dialogs.

MODULES += emulator/previous/machine
emulator/previous/machine.interface := emulator/previous/machine/next_machine.h emulator/previous/machine/front_calls.h emulator/previous/machine/next_settings.hpp emulator/previous/machine/card_folders.hpp emulator/previous/machine/blank_disks.hpp
emulator/previous/machine.sources := emulator/previous/machine/blank_disks.cpp emulator/previous/machine/card_folders.cpp emulator/previous/machine/machine_rules.cpp emulator/previous/machine/previous_run.cpp emulator/previous/machine/requests.cpp emulator/previous/machine/machine_settings.cpp emulator/previous/machine/next_ram.cpp emulator/previous/machine/front_end.cpp emulator/previous/machine/guest_zone.cpp emulator/previous/machine/dialog_calls.cpp emulator/previous/machine/next_settings.cpp
emulator/previous/machine.depends := core/memory core/network core/next core/settings core/text emulator/previous/host emulator/previous/input emulator/previous/network emulator/previous/profile emulator/previous/screen emulator/previous/sound host
emulator/previous/machine.test_depends := core/testing
emulator/previous/machine.tests := emulator/previous/machine/blank_disks_test emulator/previous/machine/card_folders_test emulator/previous/machine/machine_test emulator/previous/machine/next_ram_test
emulator/previous/machine/blank_disks_test.sources := emulator/previous/machine/blank_disks_test.cpp emulator/previous/machine/blank_disks.cpp emulator/previous/machine/machine_rules.cpp core/next/next_blanks.cpp core/text/any_case.cpp core/text/text_line.cpp
emulator/previous/machine/card_folders_test.sources := emulator/previous/machine/card_folders_test.cpp emulator/previous/machine/card_folders.cpp emulator/previous/machine/machine_rules.cpp core/next/next_folder.cpp core/next/next_images.cpp core/text/any_case.cpp
emulator/previous/machine/machine_test.sources := emulator/previous/machine/machine_test.cpp emulator/previous/machine/machine_rules.cpp core/text/any_case.cpp
emulator/previous/machine/next_ram_test.sources := emulator/previous/machine/next_ram_test.cpp emulator/previous/machine/next_ram.cpp
