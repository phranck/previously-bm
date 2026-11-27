# boards/raspberry-pi/posix: What the Pi's C library lacks of what Previous calls, stat() of the card's root, Previous's log lines from the spare core, which the library's stdio is not safe for, and <sys/un.h> for SLiRP (include/).

MODULES += boards/raspberry-pi/posix
boards/raspberry-pi/posix.interface := boards/raspberry-pi/posix/posix.h
boards/raspberry-pi/posix.sources := boards/raspberry-pi/posix/posix.cpp boards/raspberry-pi/posix/previous_log.cpp
boards/raspberry-pi/posix.depends := core/calendar core/storage core/text host
boards/raspberry-pi/posix.test_depends := core/testing
boards/raspberry-pi/posix.tests := boards/raspberry-pi/posix/previous_log_test
boards/raspberry-pi/posix/previous_log_test.sources := boards/raspberry-pi/posix/previous_log_test.cpp boards/raspberry-pi/posix/previous_log.cpp

# The log's test compiles previous_log.cpp, which includes Previous's configuration.h and log.h;
# recursive, as emulator/previous/host/module.mk, read after this one, sets PRVSLY_PREVIOUS_INCLUDE.
boards/raspberry-pi/posix/previous_log_test.flags =-isystem third_party/previous/src/includes -isystem third_party/previous/src/debug -isystem $(PRVSLY_PREVIOUS_INCLUDE)
