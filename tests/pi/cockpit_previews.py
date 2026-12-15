#!/usr/bin/env python3
"""Exercise the release Cockpit on the leased CM4 without accepting creation."""

import argparse
import http.client
import json
import os
import re
import sys
import time

sys.dont_write_bytecode = True
import pilock  # noqa: E402

WHO = "cockpit-previews"
STATE = "/api/cockpit"
ACTION = "/api/cockpit/action"
SYSTEM = "/api/test/system-state"
TOOLS = {"get_cockpit": STATE, "operate_cockpit": ACTION, "get_system_state": SYSTEM}
MODES = ("images", "single", "multiple")


class Refused(Exception):
    """Only fixed messages, never credentials or response bodies."""


def require(condition, reason):
    if not condition:
        raise Refused(reason)


def transport(host, path, body=None):
    """Check the live lease on every request. Never follow redirects or retry POST."""
    token = os.environ.get(pilock.TOKEN_VARIABLE)
    require(host in pilock.CM4_HOSTS and token and
            pilock.lease_matches(pilock.LOCK_ROOT, pilock.pi_name(host), WHO, token), "CM4 lease required")
    session = os.environ.get("PRVSLY_ADMIN_SESSION", "")
    require(re.fullmatch("[0-9a-f]{64}", session), "valid PRVSLY_ADMIN_SESSION required")
    headers = {"Cookie": "previously_session=" + session, "Origin": f"http://{host}:8810"}
    connection = http.client.HTTPConnection(host, 8810, timeout=5)
    try:
        if body is not None:
            headers["Content-Type"] = "application/json"
        connection.request("POST" if body else "GET", path, json.dumps(body) if body else None, headers)
        response = connection.getresponse()
        require(response.status == 200, f"{path} returned HTTP {response.status}")
        return json.loads(response.read(131072))
    finally:
        connection.close()


def discover(request):
    """Resolve the UTCP templates only to the same authenticated native routes."""
    manual = request("/utcp")
    paths = {}
    for tool in manual["tools"]:
        name = tool["name"]
        if name not in TOOLS:
            continue
        template = tool["tool_call_template"]
        path = template["url"].removeprefix("${PRVSLY_ADMIN_ORIGIN}")
        require(name not in paths and path == TOOLS[name] and
                template["http_method"] == ("POST" if path == ACTION else "GET") and
                template["auth"]["var_name"] == "previously_session", "unexpected UTCP template")
        if path == ACTION:
            require(template["body_field"] == "body" and template["headers"]["Origin"] == "${PRVSLY_ADMIN_ORIGIN}",
                    "unexpected UTCP POST")
        paths[name] = path
    require(paths == TOOLS, "missing release tools")
    return paths


def step(request, paths, state, action):
    """Wait for this exact revision to be applied. Never rebase a stale action."""
    require(not state["pending"] and action in state["actions"], f"{action} unavailable")
    revision = state["revision"]
    reply = request(paths["operate_cockpit"], {"revision": revision, "action": action})
    require(reply["ok"] is True, "action refused")
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        current = request(paths["get_cockpit"])
        if current["revision"] != revision:
            require(current["revision"] == revision + 1 and current["applied"] == revision and
                    not current["pending"] and current["remote"] is (action != "close") and
                    current["open"] is (action != "close"), "local intervention or conflicting operation")
            require(current["storage"] == state["storage"], "mounted storage changed")
            return current
        time.sleep(0.05)
    raise Refused("no acknowledgement")


def verify(request, commit):
    """Compare the mounted layout, pending confirmation and guest drives."""
    paths = discover(request)
    before = request(paths["get_system_state"])
    kernel = before["kernel"]
    require(kernel["test_build"] is False and kernel["model"] == "Raspberry Pi CM4" and
            kernel["commit"] == commit and kernel["boot"] and before["menu"] is False, "unexpected kernel or open menu")
    state = request(paths["get_cockpit"])
    storage = state["storage"]
    require(not state["open"] and storage["state"] == "available" and storage["confirmed"] is False and
            storage["target_mask"] == 0 and 0 < storage["boot_mib"] < storage["capacity_mib"] and
            storage["free_mib"] == storage["capacity_mib"] - storage["boot_mib"], "unexpected initial layout")
    state = step(request, paths, state, "open")
    state = step(request, paths, state, "emmc")
    results = {}
    for mode in MODES:
        state = step(request, paths, state, mode)
        while not state["preview"]["available"] and "smaller" in state["actions"]:
            state = step(request, paths, state, "smaller")
        preview = state["preview"]
        mask = preview["target_mask"]
        count = mask.bit_count()
        disk = preview["disk_mib"]
        used = preview["used_mib"]
        require(state["panel"] == "eMMC-Memory" and preview["mode"] == mode and preview["available"] is True and
                0 <= mask < 128 and 0 < used <= storage["free_mib"] and
                preview["remaining_mib"] == storage["free_mib"] - used, "invalid preview")
        if mode == "images":
            require(count == disk == 0 and used == storage["free_mib"], "invalid FAT32 offer")
        else:
            require((count == 1 if mode == "single" else count >= 2) and
                    disk in (512, 1024, 2047) and used == 1 + count * disk, "invalid native offer")
        state = step(request, paths, state, "preview")
        require(state["dialog"] == "emmc" and state["focus"] == "cancel" and state["actions"] == ["cancel"] and
                state["preview"] == preview, "unsafe confirmation state")
        state = step(request, paths, state, "cancel")
        require(not state["dialog"] and state["panel"] == "eMMC-Memory" and
                state["preview"] == preview, "Cancel did not restore preview")
        results[mode] = {key: preview[key] for key in ("used_mib", "remaining_mib", "target_mask", "disk_mib")}
    state = step(request, paths, state, "cancel")
    step(request, paths, state, "close")
    after = request(paths["get_system_state"])
    require(after["kernel"]["boot"] == kernel["boot"] and after["menu"] is False and
            before["drives"] == after["drives"], "boot, menu or drives changed unexpectedly")
    return {"commit": commit, "previews_cancelled": results,
            **{key: storage[key] for key in ("capacity_mib", "boot_mib", "free_mib")}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", choices=pilock.CM4_HOSTS)
    parser.add_argument("--commit", required=True)
    args = parser.parse_args()
    try:
        require(re.fullmatch("[0-9a-f]{7,40}", args.commit), "expected a clean kernel commit")
        print(json.dumps(verify(lambda *params: transport(args.host, *params), args.commit)))
    except Refused as error:
        sys.exit(str(error))
    except (OSError, http.client.HTTPException, ValueError, KeyError, TypeError, AttributeError):
        sys.exit("Transport or response error. Inspect Cockpit state before continuing.")


if __name__ == "__main__":
    main()
