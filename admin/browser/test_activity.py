"""The live-stream limit is said in words in Safari."""

import time

from selenium.webdriver.support.ui import WebDriverWait

ACTIVITY = "nx-window[name=activity]"


def test_the_fifth_stream_says_too_many(desk):
    """One source holds at most four streams. The fifth gets the catalog sentence."""
    first = desk.current_window_handle
    address = desk.current_url
    extras = []
    try:
        for index in range(4):
            desk.switch_to.new_window("tab")
            extras.append(desk.current_window_handle)
            desk.get(address)
            time.sleep(1)
            if index == 3:
                desk.execute_script("document.querySelector('nx-window[name=activity]').close()")
            desk.execute_script("document.querySelector('nx-window[name=activity]').open()")
            WebDriverWait(desk, 10).until(
                lambda d: d.execute_script(
                    "return document.querySelector('" + ACTIVITY + "').hidden === false"))
        WebDriverWait(desk, 10).until(
            lambda d: not d.find_element("id", "activity-note").text == "")
        note = desk.find_element("id", "activity-note").text
        assert "This machine is already sending as many live readings as it can." in note
    finally:
        for handle in extras:
            desk.switch_to.window(handle)
            desk.close()
        desk.switch_to.window(first)
