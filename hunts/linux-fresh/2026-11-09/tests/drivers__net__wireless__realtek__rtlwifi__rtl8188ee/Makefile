# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# rtl8188ee TX/RX descriptor accessors: each test #includes the real
# rtl8188ee/trx.h (all static-inline bit-field accessors) from the kernel
# checkout via rtl_trx_harness.h, over shim/kbits.h.  trx.h is standalone,
# so no driver sources and no tools/include are pulled in; -I$(KERNEL) lets
# the harness name trx.h by its in-tree path.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
DEPS       = rtl_trx_harness.h shim/kbits.h

all: $(TESTS)
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
