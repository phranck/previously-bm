# emulator/previous/profile: Where the emulator's thread spends its time besides the NeXT's CPU, added up for the log.

MODULES += emulator/previous/profile
emulator/previous/profile.interface := emulator/previous/profile/profile.h
emulator/previous/profile.sources := emulator/previous/profile/profile.cpp
emulator/previous/profile.depends := core/memory
emulator/previous/profile.test_depends := core/testing
emulator/previous/profile.tests := emulator/previous/profile/profile_test
emulator/previous/profile/profile_test.sources := emulator/previous/profile/profile_test.cpp emulator/previous/profile/profile.cpp
