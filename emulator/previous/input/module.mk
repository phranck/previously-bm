# emulator/previous/input: The keyboards and the mouse given to the NeXT, as its own keyboard and mouse or Apple's over ADB, and Previous's keymap calls.

MODULES += emulator/previous/input
emulator/previous/input.interface := emulator/previous/input/next_input.h
emulator/previous/input.sources := emulator/previous/input/input_calls.cpp emulator/previous/input/key_codes.cpp emulator/previous/input/key_name.cpp emulator/previous/input/key_queue.cpp emulator/previous/input/mouse_scale.cpp
emulator/previous/input.depends := core/input core/memory core/text host
emulator/previous/input.test_depends := core/testing
emulator/previous/input.tests := emulator/previous/input/input_test
emulator/previous/input/input_test.sources := emulator/previous/input/input_test.cpp emulator/previous/input/key_codes.cpp emulator/previous/input/key_name.cpp emulator/previous/input/key_queue.cpp emulator/previous/input/mouse_scale.cpp core/text/copy_text.cpp core/text/text_line.cpp

# The test checks the key codes against Previous's kms.h and adb.h.
emulator/previous/input/input_test.flags := -isystem third_party/previous/src/includes
