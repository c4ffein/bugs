# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
# net/xfrm.  Each test is one translation unit that includes the kernel
# file it tests by path (-I$(KERNEL): net/xfrm/xfrm_replay.c,
# net/xfrm/xfrm_algo.c, net/xfrm/xfrm_hash.h).  <linux/*.h>, <net/xfrm.h>
# and <crypto/*.h> resolve to shim/ first; shim/linux/{xfrm,pfkeyv2,jhash}.h
# pull the kernel's own uapi/jhash headers by path, which use the system
# <linux/types.h>.  test_compat_* belong to sub-agent H15.a and are built
# by Makefile.compat (own shim_compat/), delegated to from here.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR) -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(filter-out test_compat_%.c,$(wildcard test_*.c)))
COMPAT     = $(wildcard Makefile.compat)

all: $(TESTS)
ifneq ($(COMPAT),)
	$(MAKE) -f Makefile.compat all
endif
%: %.c $(wildcard *_harness.h) $(wildcard shim/*.h shim/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
ifneq ($(COMPAT),)
	$(MAKE) -f Makefile.compat test
endif
clean:
	rm -f $(TESTS)
ifneq ($(COMPAT),)
	$(MAKE) -f Makefile.compat clean
endif
.PHONY: all test clean
