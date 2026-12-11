# interface/f12/disks: What the Control Board's Insert Disk... and New Blank Disk... do with the card: a disk image the browser chose, or a blank disk made in the card's disks folder, put into the drive the Disks panel shows.

MODULES += interface/f12/disks
interface/f12/disks.interface := interface/f12/disks/disk_actions.hpp
interface/f12/disks.sources := interface/f12/disks/disk_actions.cpp
interface/f12/disks.depends := core/next core/text emulator/previous/machine host interface/f12
interface/f12/disks.test_depends := core/memory core/testing
interface/f12/disks.tests := interface/f12/disks/disk_actions_test
# The actions, the drives the values choose (interface/f12/menu_settings.cpp with what it builds on), the browser and
# the blank disk's writer, each source once, as the settings' and the writer's share some.
interface/f12/disks/disk_actions_test.sources = $(sort interface/f12/disks/disk_actions_test.cpp interface/f12/disks/disk_actions.cpp \
  interface/f12/menu_settings.cpp interface/f12/menu_structure.cpp core/cooling/fan_policy.cpp core/settings/settings_table.cpp interface/f12/menu_values.cpp core/text/utf8.cpp core/network/wifi_config.cpp \
  interface/admin-frame/start_guard.cpp core/next/next_images.cpp core/text/span_writer.cpp core/text/text_line.cpp \
  interface/admin-machine/previous_config.cpp $(interface/admin-machine/settings_sources) core/next/next_browser.cpp \
  core/next/next_folder.cpp core/next/next_rows.cpp emulator/previous/machine/blank_disks.cpp emulator/previous/machine/machine_rules.cpp \
  core/next/next_blanks.cpp core/storage/open_file.cpp)
# The test build's switch, as interface/f12's tests have it.
interface/f12/disks/disk_actions_test.flags := -DPRVSLY_TEST_API=1
