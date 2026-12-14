# Tools for the headless WebKit checks of the pinned browser interface.
PYTHON ?= python3
PYTHON_VERSION := $(shell cat ../.python-version)
# The test backend lives in the Raspberry Pi OS repository.
LINUX_ROOT ?= ../../previously-linux

.PHONY: help lock venv python-version browser lint

help:
	@echo 'lock     refresh the browser test dependencies'
	@echo 'venv     install the locked dependencies into .venv'
	@echo 'browser  run the headless WebKit tests'
	@echo 'lint     check the browser tests with flake8'

# Every package the checks need, what each of them needs in turn, and the hash
# of each of their files, for every platform the checks may run on and for the
# Python the Pi runs. Needs uv (`brew install uv`), and only here: `make venv`
# installs from what this writes with pip alone.
lock:
	uv pip compile --quiet --universal --generate-hashes --python-version $(PYTHON_VERSION) \
		--custom-compile-command 'make -C admin lock' --output-file requirements-check.txt requirements-check.in

# pip refuses any file whose hash requirements-check.txt does not hold, and
# installs nothing the file does not name.
venv:
	python$(PYTHON_VERSION) -m venv --clear .venv
	.venv/bin/pip install --quiet --require-hashes --no-deps -r requirements-check.txt

python-version:
	@$(PYTHON) -c 'import sys; have = "%d.%d" % sys.version_info[:2]; sys.exit(have != "$(PYTHON_VERSION)" and "$(PYTHON) is Python " + have + ", and the checks need $(PYTHON_VERSION): make venv")'

browser: python-version
	@test -f "$(LINUX_ROOT)/admin/previously/server.py" || { echo "Set LINUX_ROOT to the Raspberry Pi OS checkout"; exit 1; }
	$(PYTHON) -m playwright install webkit
	PYTHONPATH="$(LINUX_ROOT)/admin" $(PYTHON) -m pytest browser -q

lint: python-version
	$(PYTHON) -m flake8 browser
