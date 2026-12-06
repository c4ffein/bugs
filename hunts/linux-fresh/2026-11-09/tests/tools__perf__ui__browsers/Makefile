# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# The perf TUI browser .c files include the full perf build tree via quoted
# relative paths and cannot be compiled in isolation, so shim/perf_repro.h
# reproduces their self-contained logic verbatim (GPL-2.0, see that file) and
# the tests exercise it under ASan/UBSan.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
