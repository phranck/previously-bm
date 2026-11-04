# boards/desktop/settings: The desktop simulator's settings, from a command line and the settings file in its card's folder.

MODULES += boards/desktop/settings
boards/desktop/settings.desktop := 1
boards/desktop/settings.interface := boards/desktop/settings/desktop_settings.hpp
boards/desktop/settings.sources := boards/desktop/settings/desktop_settings.cpp
boards/desktop/settings.depends := core/settings
boards/desktop/settings.test_depends := core/testing
boards/desktop/settings.tests := boards/desktop/settings/desktop_settings_test
boards/desktop/settings/desktop_settings_test.sources := boards/desktop/settings/desktop_settings_test.cpp boards/desktop/settings/desktop_settings.cpp core/settings/settings_store.cpp core/settings/settings_table.cpp core/text/span_writer.cpp
