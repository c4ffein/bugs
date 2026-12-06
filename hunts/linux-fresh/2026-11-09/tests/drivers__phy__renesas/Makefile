# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/phy/renesas: each test #includes one driver .c straight from the
# kernel checkout (found through -I$(KSRC)); every <linux/...> header it
# includes resolves to shim/ (one-line wrappers around shim/kshim.h).
# tools/include is deliberately NOT on the path: the shim provides every
# header these drivers include, so nothing mixes.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC       = $(KERNEL)/drivers/phy/renesas
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable \
             -Wno-unused-function -Wno-unused-but-set-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KSRC) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c shim/kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
