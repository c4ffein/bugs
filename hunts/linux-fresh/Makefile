# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The fresh hunts on Linux, run from here.  Each run directory (2026-11-09,
# 2026-11-30) is as its agents left it in hegel-c, Makefiles included: they
# expect to sit in the hegel-c tree, so this one hands them the two paths
# they derive from that (REPO_ROOT, KERNEL) on the command line.
#
#   make night   RUN=2026-11-30     build every module, run what built
#   make build   RUN=2026-11-30     build only
#   make summary RUN=2026-11-30     tally the logs
#   make module  RUN=2026-11-30 M=lib__string [T=test]
#                                   one module: build it (T=test: run it)
#
# hegel-c is a checkout next to this repository (HEGEL_C=<path> otherwise);
# the kernel tree is the full v7.4-rc2 checkout the hunts were written
# against, in hunts/.cache (KERNEL=<path> otherwise; README.md says how to
# get one).

HEGEL_C ?= $(abspath ../../../hegel-c)
KERNEL  ?= $(abspath ../.cache/targets/linux-fresh@v7.4-rc2)
RUN     ?=
M       ?=
T       ?= all
PASS     = REPO_ROOT=$(HEGEL_C) KERNEL=$(KERNEL)

.PHONY: help night build run summary clean module check

help:
	@sed -n '4,18p' Makefile | sed 's/^# \{0,1\}//'
	@echo ""
	@echo "runs:    $(sort $(patsubst %/Makefile,%,$(wildcard */Makefile)))"
	@echo "hegel-c: $(HEGEL_C)"
	@echo "kernel:  $(KERNEL)"

check:
	@[ -n "$(RUN)" ] && [ -f "$(RUN)/Makefile" ] || { echo "usage: make <target> RUN=<run>  (see make help)" >&2; exit 2; }
	@[ -f $(HEGEL_C)/hegel_c.h ] || { echo "no hegel-c checkout at $(HEGEL_C): set HEGEL_C" >&2; exit 1; }
	@[ -f $(KERNEL)/Makefile ] || { echo "no kernel tree at $(KERNEL): set KERNEL" >&2; exit 1; }

night build run summary clean: check
	@$(MAKE) --no-print-directory -C $(RUN) $@ $(PASS)

module: check
	@[ -n "$(M)" ] && [ -f "$(RUN)/tests/$(M)/Makefile" ] || { echo "usage: make module RUN=<run> M=<slug> [T=test]" >&2; exit 2; }
	@$(MAKE) --no-print-directory -C $(HEGEL_C) lib
	$(MAKE) --no-print-directory -C $(RUN)/tests/$(M) $(T) $(PASS)
