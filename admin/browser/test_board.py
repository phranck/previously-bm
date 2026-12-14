"""The power-off warning in a real browser, before any request is sent."""


def confirmation(desk, button):
    """Read the confirmation without accepting the board action."""
    desk.evaluate("() => document.querySelector('nx-window[name=pi]').open()")
    desk.locator(button).click()
    return desk.locator("#ask[data-open]").inner_text()


def test_poweroff_names_the_manual_power_restoration(desk):
    """The confirmation says that the Pi and its admin stay unreachable."""
    question = confirmation(desk, "#pi-poweroff")

    assert "The Pi stays off until its power is disconnected and restored." in question
    assert "The admin cannot be reached until then." in question


def test_restart_does_not_carry_the_poweroff_warning(desk):
    """A restart does not claim that the Pi stays off."""
    question = confirmation(desk, "#pi-reboot")

    assert "The Pi stays off until its power is disconnected and restored." not in question
