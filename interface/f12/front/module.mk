# interface/f12/front: The Control Board's and its messages' turns on the emulator's thread, which answer the machine's front calls (emulator/previous/machine/front_calls.h): the menu's lifecycle and the keys and clicks it dispatches, the messages why the NeXT stopped, and the picture both draw into.

MODULES += interface/f12/front
interface/f12/front.interface :=
interface/f12/front.sources := interface/f12/front/front_picture.cpp interface/f12/front/menu_front.cpp interface/f12/front/message_front.cpp
interface/f12/front.depends := core/cooling core/input core/memory core/network core/next core/settings core/text emulator/previous/machine emulator/previous/sound host interface/admin-board interface/boot interface/f12 interface/f12/administration interface/f12/disks interface/f12/network interface/nextstep
interface/f12/front.test_depends :=
interface/f12/front.tests :=
