# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# tools/counter: counter_watch_events.c is #included from the kernel checkout
# with main() renamed and open/ioctl/read/close redirected to fakes
# (counter_harness.h).  Include setup mirrors tools/counter/Makefile:
# -D_GNU_SOURCE, tools/include, and include/linux/counter.h as a symlink to
# the kernel's uapi header (made at build time, never copied).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -D_GNU_SOURCE -I$(CURDIR)/gen -I$(REPO_ROOT) -I$(KERNEL)/tools/counter \
             -I$(KERNEL)/tools/include
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
gen/linux/counter.h:
	mkdir -p gen/linux
	ln -sf $(KERNEL)/include/uapi/linux/counter.h $@
%: %.c counter_harness.h gen/linux/counter.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
	rm -rf gen
.PHONY: all test clean
