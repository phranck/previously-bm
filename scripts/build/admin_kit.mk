#
# The admin's interface and the kit it is made of.
#
#   make sync-interface
#                   the interface and the kit, taken from the newest main of
#                   phranck/previously (scripts/build/sync_interface.py)
#   make kit        design/kit/ into admin/interface/nextstep.css, nextstep.js
#                   and elements.d.ts (design/build.py)
#   make web        admin/interface/ into admin/web/, what the kernel serves
#                   (admin/build_web.py; needs esbuild and node)
#   make kit-test   the kit's and the page's tests in Node against happy-dom,
#                   and the tests that the generated files are what their
#                   sources say (admin/tests/kit_built_test.py)
#   make kit-lint   oxlint and the type check over the interface
#
# The generated files are committed. `make kit` and `make web` write them, and
# `make kit-test` fails where either has drifted from its sources.
#
# Node's packages come from admin/package-lock.json and are put into
# admin/node_modules the first time a target needs them.
#

PRVSLY_ADMIN := admin
PRVSLY_ADMIN_MODULES := $(PRVSLY_ADMIN)/node_modules

.PHONY: sync-interface kit web kit-test kit-lint

# The interface and the kit are developed in phranck/previously. This takes
# its newest main (the clone beside this tree, or PRVSLY_INTERFACE_CLONE) and
# records the commit and the digests in admin/interface-source.txt. Run it
# before building the kernel for a test Pi.
sync-interface:
	python3 scripts/build/sync_interface.py

kit:
	python3 design/build.py

web:
	python3 $(PRVSLY_ADMIN)/build_web.py

$(PRVSLY_ADMIN_MODULES): $(PRVSLY_ADMIN)/package-lock.json
	@echo "  NPM   $(PRVSLY_ADMIN)"
	@npm ci --prefix $(PRVSLY_ADMIN) --no-audit --no-fund --loglevel=error
	@touch $@

kit-test: $(PRVSLY_ADMIN_MODULES)
	@python3 $(PRVSLY_ADMIN)/tests/kit_built_test.py
	@cd $(PRVSLY_ADMIN) && node --test tests/kit/*.test.js tests/page/*.test.js

kit-lint: $(PRVSLY_ADMIN_MODULES)
	@cd $(PRVSLY_ADMIN) && node_modules/.bin/oxlint --deny-warnings interface tests/kit tests/page
	@cd $(PRVSLY_ADMIN) && node_modules/.bin/tsc -p tsconfig.json
