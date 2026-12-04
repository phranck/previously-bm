# core/next: The choices a NeXT's settings offer: its machines, the memory each takes, the mouse's speeds and what it starts from; the disk images its drives take and the blank ones New Blank Disk... makes, a folder on the card as Insert Disk... lists it, a list's chosen row, and the browser that moves through such folders; the Pi's switching off or restart, waiting while the NeXT shuts down; when the NeXT's written files are pushed out to the card; a small file found by its path in the UFS of a disk image, and such an image built in memory for the tests; NeXTSTEP's zone pointed at its own file of the Pi's time zone, checked by its length and CRC-32, while the switch that applies it is on; the dialog the NeXT waits in, by its stable name; and which of the pictures a test waits for NeXTSTEP shows, by its stable name.

MODULES += core/next
core/next.interface := core/next/file_sync.hpp core/next/memory_next_image.hpp core/next/next_blanks.hpp core/next/next_browser.hpp core/next/next_choices.hpp core/next/next_dialog.hpp core/next/next_folder.hpp core/next/next_images.hpp core/next/next_rows.hpp core/next/next_screen.hpp core/next/next_shutdown.hpp core/next/next_ufs.hpp core/next/next_zone.hpp
core/next.sources := core/next/file_sync.cpp core/next/next_blanks.cpp core/next/next_browser.cpp core/next/next_choices.cpp core/next/next_dialog.cpp core/next/next_folder.cpp core/next/next_images.cpp core/next/next_rows.cpp core/next/next_screen.cpp core/next/next_shutdown.cpp core/next/next_ufs.cpp core/next/next_zone.cpp
core/next.depends := core/memory core/text
core/next.test_depends := core/testing
core/next.tests := core/next/file_sync_test core/next/next_blanks_test core/next/next_browser_test core/next/next_choices_test core/next/next_dialog_test core/next/next_folder_test core/next/next_images_test core/next/next_rows_test core/next/next_screen_test core/next/next_shutdown_test core/next/next_ufs_test core/next/next_zone_test
core/next/file_sync_test.sources := core/next/file_sync_test.cpp core/next/file_sync.cpp
core/next/next_blanks_test.sources := core/next/next_blanks_test.cpp core/next/next_blanks.cpp core/next/next_images.cpp core/text/any_case.cpp
core/next/next_browser_test.sources := core/next/next_browser_test.cpp core/next/next_browser.cpp core/next/next_folder.cpp core/next/next_rows.cpp core/text/any_case.cpp
core/next/next_choices_test.sources := core/next/next_choices_test.cpp core/next/next_choices.cpp
core/next/next_dialog_test.sources := core/next/next_dialog_test.cpp core/next/next_dialog.cpp
core/next/next_folder_test.sources := core/next/next_folder_test.cpp core/next/next_folder.cpp core/text/any_case.cpp
core/next/next_images_test.sources := core/next/next_images_test.cpp core/next/next_images.cpp core/text/any_case.cpp
core/next/next_rows_test.sources := core/next/next_rows_test.cpp core/next/next_rows.cpp
core/next/next_screen_test.sources := core/next/next_screen_test.cpp core/next/next_screen.cpp
core/next/next_shutdown_test.sources := core/next/next_shutdown_test.cpp core/next/next_shutdown.cpp
core/next/next_ufs_test.sources := core/next/next_ufs_test.cpp core/next/next_ufs.cpp
core/next/next_zone_test.sources := core/next/next_zone_test.cpp core/next/next_zone.cpp core/next/next_ufs.cpp core/text/text_line.cpp
core/next/next_zone_test.flags := -lz
