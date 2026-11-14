# core/screenshot: What a display shows of the emulated screen, with a picture over it, that as a binary PPM, and the copy of it taken between two frames.

MODULES += core/screenshot
core/screenshot.interface := core/screenshot/screen_capture.hpp core/screenshot/screenshot.h
core/screenshot.sources := core/screenshot/screen_capture.cpp
core/screenshot.depends := core/concurrency core/memory core/picture
core/screenshot.test_depends := core/testing
core/screenshot.tests := core/screenshot/screen_capture_test core/screenshot/screen_capture_threads_test core/screenshot/screenshot_test
core/screenshot/screen_capture_test.sources := core/screenshot/screen_capture_test.cpp core/screenshot/screen_capture.cpp core/testing/allocation_failure.cpp
core/screenshot/screen_capture_threads_test.sources := core/screenshot/screen_capture_threads_test.cpp core/screenshot/screen_capture.cpp
core/screenshot/screen_capture_threads_test.sanitizers := thread
core/screenshot/screenshot_test.sources := core/screenshot/screenshot_test.cpp
