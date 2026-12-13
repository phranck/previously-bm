#!/usr/bin/env python3
"""Reads values from the Mac's own secrets file, ~/.secrets, without running anything of it.

The file holds `KEY=value` or `export KEY=value` lines of a shell's environment file. A caller names the keys it needs,
and only their lines are read. Each value is parsed as the shell quotes it (shlex) and nothing in it is expanded or
run. No failure ever shows a value, only the key.
"""

import os
import re
import shlex

# The Mac's secrets file: `~/.secrets`.
SECRETS_FILE = os.path.join(os.path.expanduser("~"), ".secrets")
# A line of the file that sets a key: an optional `export`, the key, `=` and the rest of the line as the value.
SECRET_LINE = re.compile(r"^\s*(?:export\s+)?([A-Za-z_][A-Za-z0-9_]*)=(.*)$")


class SecretError(Exception):
    """A secrets file that cannot be read or holds a value that is not one word, with a message naming keys only."""


def secret_values(text, keys):
    """The values KEYS, key names, have in TEXT, the lines of an environment file such as SECRETS_FILE: a dict from
    each key the text sets to its value. A key set twice has the value of its last line, as in a shell. Each value is
    parsed as the shell quotes it (shlex.split()) and has to come out as one word; nothing in it is expanded or run,
    and lines of other keys are passed over unread. Raises SecretError where a value of KEYS is not one word, naming
    the key and never the value."""
    values = {}
    for line in text.splitlines():
        found = SECRET_LINE.match(line)
        if found is None or found.group(1) not in keys:
            continue
        try:
            words = shlex.split(found.group(2), comments=True)
        except ValueError:
            words = []
        if len(words) != 1:
            raise SecretError("the value of %s is not one word as the shell quotes it" % found.group(1))
        values[found.group(1)] = words[0]
    return values


def read_secrets(keys, path=SECRETS_FILE):
    """The values of KEYS, key names, in the file PATH (SECRETS_FILE), as secret_values() reads them. Raises SecretError
    where the file cannot be read or sets one of KEYS not at all, naming the keys and never a value."""
    try:
        with open(path, encoding="utf-8") as file:
            text = file.read()
    except OSError as error:
        raise SecretError("%s cannot be read: %s" % (path, error.strerror)) from error
    values = secret_values(text, set(keys))
    missing = [key for key in keys if key not in values]
    if missing:
        raise SecretError("%s sets no %s" % (path, " and no ".join(missing)))
    return values
