# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/comedi/drivers: several authors (H10 and its sub-agents H10.a/b/c)
# share this directory, each with its own shim directory.  A test picks its
# include path through a per-test variable set in a flags_*.mk fragment:
#
#   CPPFLAGS_test_foo = -I$(CURDIR)/shim_a -I$(KERNEL)/tools/include
#
# A test without one gets -I$(CURDIR)/shim (H10's).  The per-test flags come
# first, then the common ones: the repo root (hegel_c.h) and the kernel root
# (so a test can #include "drivers/comedi/drivers/x.c" from the checkout).
# A test may also list extra kernel / local .c files to compile with it in
# SRCS_test_foo (paths absolute or relative to this directory).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(REPO_ROOT) -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

-include $(wildcard flags_*.mk)

all: $(TESTS)
%: %.c
	$(CC) $(if $(CPPFLAGS_$@),$(CPPFLAGS_$@),-I$(CURDIR)/shim) $(CPPFLAGS) $(CFLAGS) \
	  -o $@ $< $(SRCS_$@) $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
