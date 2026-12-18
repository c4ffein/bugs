# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#   make HEGEL=<built hegeldev/hegel checkout> run     (or INCLUDE= and LIB=, see ../libhegel.mk)
include ../libhegel.mk

run: repro
	./repro 4242

clean:
	rm -f repro

.PHONY: run clean
