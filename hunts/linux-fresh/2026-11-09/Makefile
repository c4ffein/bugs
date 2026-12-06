# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# The night run of the 2026-11-09 fresh hunt: build every module under
# tests/, run what built, keep one build log and one run log per module.
#
#   make -C fresh-hunt-2026-11-09 night        # build + run everything
#   make -C fresh-hunt-2026-11-09 build        # build only (-k: keep going)
#   make -C fresh-hunt-2026-11-09 summary      # tally the logs
#
# Each module's own Makefile has `all` and `test`.  Logs go to logs/.
# JOBS modules build in parallel (default 4); runs are sequential, each test
# binary capped by its module's own timeout.

REPO_ROOT := $(abspath ..)
MODULES   := $(patsubst tests/%/Makefile,%,$(wildcard tests/*/Makefile))
JOBS      ?= 4
LOGS      := logs

night: lib build run summary

lib:
	$(MAKE) -C $(REPO_ROOT) lib

build: lib
	@mkdir -p $(LOGS)
	@printf '%s\n' $(MODULES) | xargs -P $(JOBS) -I{} sh -c \
	  'if timeout 900 $(MAKE) -k -C tests/{} all > $(LOGS)/{}.build.log 2>&1; \
	   then echo "built  {}"; else echo "BROKEN {}"; fi'

run:
	@mkdir -p $(LOGS)
	@for m in $(MODULES); do \
	  echo "=== $$m"; \
	  timeout 7200 $(MAKE) -k -C tests/$$m test > $(LOGS)/$$m.run.log 2>&1; \
	  grep -c '^exit [^0]' $(LOGS)/$$m.run.log | sed 's/^/  non-zero exits: /'; \
	done

summary:
	@echo "modules: $(words $(MODULES))"
	@echo "tests:   $$(ls tests/*/test_*.c 2>/dev/null | wc -l)"
	@echo "built:   $$(ls -1 tests/*/test_* 2>/dev/null | grep -v '\.c$$' | wc -l) binaries"
	@echo "red (non-zero exit), by module:"
	@for f in $(LOGS)/*.run.log; do \
	  [ -f "$$f" ] || continue; \
	  n=$$(grep -c '^exit [^0]' "$$f"); [ "$$n" -eq 0 ] || echo "  $$n  $$f"; \
	done

clean:
	@for m in $(MODULES); do $(MAKE) -s -C tests/$$m clean; done
	rm -rf $(LOGS)

.PHONY: night lib build run summary clean
