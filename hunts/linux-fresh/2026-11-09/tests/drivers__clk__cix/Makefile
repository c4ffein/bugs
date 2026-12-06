# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
# drivers/clk/cix (Sky1 audio-subsystem clock controller).  Each test is
# one translation unit: sky1_harness.h includes drivers/clk/clk-mux.c,
# drivers/clk/clk-divider.c and drivers/clk/cix/clk-sky1-audss.c from the
# checkout (-I$(KERNEL)); every <linux/*.h> resolves to shim/linux/, and
# only <dt-bindings/...> falls through to the kernel tree (-idirafter, so
# system headers still win over kernel ones).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR) -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) -idirafter $(KERNEL)/include
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c sky1_harness.h shim/kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
