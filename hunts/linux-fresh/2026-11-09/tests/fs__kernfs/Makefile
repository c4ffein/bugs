# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# fs/kernfs: each test compiles the kernel's lib/rbtree.c, fs/kernfs/dir.c and
# fs/kernfs/symlink.c from the checkout (#include'd by kernfs_harness.h).
# shim/ comes first on the include path and answers every <linux/*.h>;
# -I$(KERNEL) only serves the quoted "fs/...", "lib/..." and the four
# forwarders to the real include/linux/{kernfs,rbtree,rbtree_types,
# rbtree_augmented}.h.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-pointer-sign
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
DEPS       = $(wildcard *.h shim/*.h shim/linux/*.h)

all: $(TESTS)
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
