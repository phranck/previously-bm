# core/settings: The settings' keys, values and defaults, how a switch is read, the files of a card's first start, the admin password it takes, whether the UTCP routes answer as one switch every core reads, the settings as text, a machine's settings from its command line and its file, and a configuration file of sections, such as previous.cfg, read, written and compared.

MODULES += core/settings
core/settings.interface := core/settings/first_start_files.hpp core/settings/first_start_password.hpp core/settings/settings.h core/settings/settings_store.hpp core/settings/settings_table.hpp core/settings/config_text.hpp core/settings/utcp_open.hpp
core/settings.sources := core/settings/first_start_password.cpp core/settings/settings_store.cpp core/settings/settings_table.cpp core/settings/config_text.cpp core/settings/utcp_open.cpp
core/settings.depends := core/memory core/numbers core/text
core/settings.test_depends := core/testing
core/settings.tests := core/settings/first_start_files_test core/settings/first_start_password_test core/settings/settings_test core/settings/settings_store_test core/settings/settings_table_test core/settings/config_text_test core/settings/utcp_open_threads_test
core/settings/utcp_open_threads_test.sources := core/settings/utcp_open_threads_test.cpp core/settings/utcp_open.cpp
core/settings/utcp_open_threads_test.sanitizers := thread
core/settings/config_text_test.sources := core/settings/config_text_test.cpp core/settings/config_text.cpp
core/settings/settings_test.sources := core/settings/settings_test.cpp
core/settings/first_start_files_test.sources := core/settings/first_start_files_test.cpp
core/settings/first_start_password_test.sources := core/settings/first_start_password_test.cpp core/settings/first_start_password.cpp core/text/utf8.cpp core/text/yaml_line.cpp
core/settings/settings_store_test.sources := core/settings/settings_store_test.cpp core/settings/settings_store.cpp core/settings/settings_table.cpp core/text/span_writer.cpp
core/settings/settings_table_test.sources := core/settings/settings_table_test.cpp core/settings/settings_table.cpp core/text/span_writer.cpp
