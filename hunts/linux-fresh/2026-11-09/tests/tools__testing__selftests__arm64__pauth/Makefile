# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arm64 pauth selftest (tools/testing/selftests/arm64/pauth/pac.c), compiled
# from the checkout on any host: shim/pauth_wrap.h #includes pac.c (with the
# kselftest harness) and replaces helper.c's arm64 asm with software
# stand-ins.  No tools/include and no __KERNEL__: pac.c is userspace code
# built against the system headers, as the selftest itself is.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -fno-sanitize-recover=undefined -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) -I$(KERNEL)/tools/testing/selftests
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c shim/pauth_wrap.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
