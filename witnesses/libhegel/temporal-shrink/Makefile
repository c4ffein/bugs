# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#   make HEGEL=<built hegeldev/hegel checkout> run     (or INCLUDE= and LIB=, see ../libhegel.mk)
include ../libhegel.mk

# One program, one mode per bug: pair, gap, leap (README).
SEEDS ?= 20

run: pair gap leap

pair gap leap: temporal_shrink
	./temporal_shrink $@ $(SEEDS)

cost: lower_and_bump_cost
	./lower_and_bump_cost

clean:
	rm -f temporal_shrink lower_and_bump_cost

.PHONY: run pair gap leap cost clean
