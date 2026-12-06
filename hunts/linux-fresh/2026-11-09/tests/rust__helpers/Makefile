# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# rust/helpers: each test #includes the helper file(s) it covers plus the
# kernel .c they forward to, straight from the checkout.  Include strategy:
#   -include shim/kshim.h   libc first, then the kernel compiler/types/WARN
#                           vocabulary (written from scratch);
#   -I shim                 stand-ins only for names glibc never includes;
#   -iquote $(KERNEL)       "rust/helpers/x.c", "lib/x.c", "include/..." ;
#   -idirafter $(KERNEL)/include
#                           real kernel headers, searched after the system
#                           ones, so <linux/errno.h> & co stay glibc's uapi.
# tools/include is deliberately not on the path (its linux/*.h would shadow
# the real ones under test).  -fwrapv mirrors the kernel's
# -fno-strict-overflow.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -fwrapv -fno-strict-aliasing -Wno-pointer-sign -Wno-unused-function
CPPFLAGS  += -include $(CURDIR)/shim/kshim.h -I$(CURDIR)/shim -I$(REPO_ROOT) \
             -iquote $(KERNEL) -idirafter $(KERNEL)/include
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
