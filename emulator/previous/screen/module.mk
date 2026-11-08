# emulator/previous/screen: The NeXT's display copied to the frame buffer, the lines that changed, and Previous's screen and status bar calls.

MODULES += emulator/previous/screen
emulator/previous/screen.interface := emulator/previous/screen/next_screen.h
emulator/previous/screen.sources := emulator/previous/screen/screen_calls.cpp emulator/previous/screen/screen_copy.cpp emulator/previous/screen/status_bar.cpp emulator/previous/screen/nd_sdl.cpp
emulator/previous/screen.depends := core/memory core/text host third_party/previous/src/dimension/nd_sdl.hpp third_party/previous/src/dimension/dimension.hpp
emulator/previous/screen.test_depends := core/testing
emulator/previous/screen.tests := emulator/previous/screen/screen_copy_test emulator/previous/screen/screen_calls_test
emulator/previous/screen/screen_copy_test.sources := emulator/previous/screen/screen_copy_test.cpp emulator/previous/screen/screen_copy.cpp
emulator/previous/screen/screen_calls_test.sources := emulator/previous/screen/screen_calls_test.cpp emulator/previous/screen/screen_calls.cpp emulator/previous/screen/screen_copy.cpp
emulator/previous/screen/screen_calls_test.flags := -isystem third_party/previous/src/includes -isystem third_party/previous/src/dimension -isystem third_party/previous/src/cpu -isystem third_party/previous/src/softfloat -isystem third_party/previous/src/debug -isystem emulator/previous/dimension -isystem emulator/previous/host/include
