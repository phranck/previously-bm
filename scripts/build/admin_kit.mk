#
# The admin's interface and the kit it is made of.
#
#   make sync-interface
#                   the interface and the kit, taken from the newest main of
#                   phranck/previously (scripts/build/sync_interface.py)
#   make kit        design/kit/ into admin/interface/nextstep.css, nextstep.js
#                   and elements.d.ts (design/build.py)
#   make web        admin/interface/ into admin/web/, what the kernel serves
#                   (admin/build_web.py; needs node, and the esbuild
#                   admin/package-lock.json pins, which it installs first)
#   make kit-test   the tests that the generated files are what their sources
#                   say, admin/tests/test_kit.py and test_web.py, through the
#                   admin's Python, and the kit's and the page's tests in Node
#                   against happy-dom
#   make kit-lint   oxlint and the type check over the interface
#
# The generated files are committed. `make kit` and `make web` write them, and
# `make kit-test` fails where either has drifted from its sources.
#
# Node's packages come from admin/package-lock.json and are put into
# admin/node_modules the first time a target needs them. The admin's Python
# packages come from admin/requirements-check.txt and are put into admin/.venv
# by `make -C admin venv` the first time, and again whenever that lock is newer.
#

PRVSLY_ADMIN := admin
PRVSLY_ADMIN_MODULES := $(PRVSLY_ADMIN)/node_modules
# The admin's Python, with what its checks need. Its pyvenv.cfg is written as
# the venv is made, so it stands for the whole venv.
PRVSLY_ADMIN_VENV := $(PRVSLY_ADMIN)/.venv
PRVSLY_ADMIN_VENV_MADE := $(PRVSLY_ADMIN_VENV)/pyvenv.cfg

.PHONY: sync-interface kit web kit-test kit-lint

# The interface and the kit are developed in phranck/previously. This takes
# its newest main (the clone beside this tree, or PRVSLY_INTERFACE_CLONE) and
# records the commit and the digests in admin/interface-source.txt. Run it
# before building the kernel for a test Pi.
sync-interface:
	python3 scripts/build/sync_interface.py

kit:
	python3 design/build.py

web: $(PRVSLY_ADMIN_MODULES)
	python3 $(PRVSLY_ADMIN)/build_web.py

$(PRVSLY_ADMIN_MODULES): $(PRVSLY_ADMIN)/package-lock.json
	@echo "  NPM   $(PRVSLY_ADMIN)"
	@npm ci --prefix $(PRVSLY_ADMIN) --no-audit --no-fund --loglevel=error
	@touch $@

$(PRVSLY_ADMIN_VENV_MADE): $(PRVSLY_ADMIN)/requirements-check.txt
	@echo "  VENV  $(PRVSLY_ADMIN)"
	@$(MAKE) --no-print-directory -C $(PRVSLY_ADMIN) venv

kit-test: $(PRVSLY_ADMIN_MODULES) $(PRVSLY_ADMIN_VENV_MADE)
	@cd $(PRVSLY_ADMIN) && .venv/bin/python3 -m pytest tests/test_kit.py tests/test_web.py -q
	@cd $(PRVSLY_ADMIN) && node --test tests/kit/*.test.js tests/page/*.test.js

kit-lint: $(PRVSLY_ADMIN_MODULES)
	@cd $(PRVSLY_ADMIN) && node_modules/.bin/oxlint --deny-warnings interface tests/kit tests/page
	@cd $(PRVSLY_ADMIN) && node_modules/.bin/tsc -p tsconfig.json
