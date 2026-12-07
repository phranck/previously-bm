# core/log: The log's text on its way to the log file and the serial port.

MODULES += core/log
core/log.interface := core/log/log_queue.hpp core/log/log_rotation.hpp core/log/log_sync.hpp core/log/serial_text.hpp
core/log.sources := core/log/log_rotation.cpp
core/log.depends := core/memory
core/log.test_depends := core/testing
core/log.tests := core/log/log_queue_test core/log/log_rotation_test core/log/log_sync_test core/log/serial_text_test
core/log/log_queue_test.sources := core/log/log_queue_test.cpp
core/log/log_sync_test.sources := core/log/log_sync_test.cpp
core/log/serial_text_test.sources := core/log/serial_text_test.cpp
core/log/log_rotation_test.sources := core/log/log_rotation_test.cpp core/log/log_rotation.cpp
