# interface/f12/administration: The Control Board's Administration panel beyond its values: its switches as the menu opened, from Previously's settings and the HTTP admin's start counter, and the counter it resets as the menu closes.

MODULES += interface/f12/administration
interface/f12/administration.interface := interface/f12/administration/administration_panel.hpp
interface/f12/administration.sources := interface/f12/administration/administration_panel.cpp
interface/f12/administration.depends := core/settings host interface/admin-frame interface/f12
interface/f12/administration.test_depends := core/testing
interface/f12/administration.tests := interface/f12/administration/administration_panel_test
# The panel, and the values and settings it fills (interface/f12/settings_sources), with the admin's start rule.
interface/f12/administration/administration_panel_test.sources = $(sort interface/f12/administration/administration_panel_test.cpp \
  interface/f12/administration/administration_panel.cpp $(interface/f12/settings_sources) interface/admin-frame/start_guard.cpp)
