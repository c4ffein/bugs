# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/lz4: the three kernel files are compiled straight from the checkout into
# objects (shim/ first on the path, the real include/linux/lz4.h through -I$(KERNEL)),
# then linked into every test.  lz4_decompress.c gets its internal assert()s turned
# into a recorded check (shim/linux/kernel.h).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(CURDIR) -I$(KERNEL) -DCONFIG_64BIT \
             -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
KOBJS      = k_lz4_compress.o k_lz4_decompress.o k_lz4hc_compress.o
SHIMS      = $(wildcard shim/linux/*.h)

all: $(TESTS)

k_%.o: $(KERNEL)/lib/lz4/%.c $(SHIMS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(TESTS): %: %.c lz4_gen.h $(KOBJS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(KOBJS) $(LDLIBS)

test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS) $(KOBJS)
.PHONY: all test clean
