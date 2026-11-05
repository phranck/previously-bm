# emulator/previous/sound: The NeXT's sound kept to the output's pace, its volume and a test tone, and Previous's sound calls.

MODULES += emulator/previous/sound
emulator/previous/sound.interface := emulator/previous/sound/next_sound.h emulator/previous/sound/sound_pacing.hpp
emulator/previous/sound.sources := emulator/previous/sound/sound_calls.cpp emulator/previous/sound/sound_pacing.cpp emulator/previous/sound/test_tone.cpp
emulator/previous/sound.depends := core/memory core/settings core/text emulator/previous/profile host
emulator/previous/sound.test_depends := core/testing
emulator/previous/sound.tests := emulator/previous/sound/sound_test
emulator/previous/sound/sound_test.sources := emulator/previous/sound/sound_test.cpp emulator/previous/sound/sound_pacing.cpp emulator/previous/sound/test_tone.cpp
