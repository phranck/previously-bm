"""The power-off warning in a real browser, before any request is sent."""

import time

from selenium.webdriver.support.ui import WebDriverWait


def test_poweroff_names_the_manual_power_restoration(desk):
    """The confirmation says that the Pi and its admin stay unreachable."""
    desk.execute_script("document.querySelector('nx-window[name=pi]').open()")
    WebDriverWait(desk, 10).until(lambda d: d.find_element("id", "pi-poweroff").is_enabled())
    desk.execute_script("document.getElementById('pi-poweroff').click()")
    time.sleep(0.2)
    question = desk.find_element("id", "ask").text

    assert "The Pi stays off until its power is disconnected and restored." in question
    assert "The admin cannot be reached until then." in question


def test_restart_does_not_carry_the_poweroff_warning(desk):
    """A restart does not claim that the Pi stays off."""
    desk.execute_script("document.querySelector('nx-window[name=pi]').open()")
    WebDriverWait(desk, 10).until(lambda d: d.find_element("id", "pi-reboot").is_enabled())
    desk.execute_script("document.getElementById('pi-reboot').click()")
    time.sleep(0.2)
    question = desk.find_element("id", "ask").text

    assert "The Pi stays off until its power is disconnected and restored." not in question
