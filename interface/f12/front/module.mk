# interface/f12/front: The Cockpit's and its messages' turns on the emulator's thread, which answer the machine's front calls (emulator/previous/machine/front_calls.h): the menu's lifecycle and the keys and clicks it dispatches, the messages why the NeXT stopped, and the picture both draw into.

MODULES += interface/f12/front
interface/f12/front.interface :=
interface/f12/front.sources := interface/f12/front/front_picture.cpp interface/f12/front/menu_front.cpp interface/f12/front/message_front.cpp
interface/f12/front.depends := core/cooling core/input core/memory core/network core/next core/settings core/storage core/text emulator/previous/machine emulator/previous/sound host interface/admin-board interface/boot interface/f12 interface/f12/administration interface/f12/disks interface/f12/network interface/nextstep
interface/f12/front.test_depends := core/testing
interface/f12/front.tests := interface/f12/front/cockpit_control_test interface/f12/front/emmc_panel_test
interface/f12/front/emmc_panel_test.sources := interface/f12/front/emmc_panel_test.cpp interface/f12/menu_values.cpp core/storage/emmc.cpp core/text/text_line.cpp core/text/span_writer.cpp core/text/utf8.cpp
interface/f12/front/cockpit_control_test.sources = interface/f12/front/cockpit_control_test.cpp $(interface/f12/input_sources) core/storage/emmc.cpp core/text/text_line.cpp core/settings/utcp_open.cpp
