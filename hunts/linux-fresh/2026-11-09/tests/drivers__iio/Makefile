# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/iio: each test #includes the kernel .c it exercises
# (<drivers/iio/...c>, <lib/kstrtox.c>) through the tree root on
# -idirafter; every <linux/*.h> the sources pull resolves to shim/ (one
# kshim.h), except linux/errno.h and linux/limits.h (system uapi copies,
# which glibc itself includes) and the kernel-internal headers we do not
# shim (linux/iio/*.h, linux/args.h, linux/kstrtox.h, uapi/...), found in
# $(KERNEL)/include through -idirafter.
#
# -fwrapv / no signed-overflow sanitizer: the kernel builds with
# -fno-strict-overflow, so signed wrap is defined there; the tests check
# values instead.  Every other UBSan finding aborts (no recover).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined -fno-sanitize=signed-integer-overflow \
             -fwrapv -fno-strict-aliasing -fpermissive \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable -Wno-unused-but-set-variable
CPPFLAGS  += -D_GNU_SOURCE -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) \
             -idirafter $(KERNEL)/include -idirafter $(KERNEL)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
HDRS       = $(wildcard *.h shim/*.h shim/*/*.h shim/*/*/*.h)

all: $(TESTS)
$(TESTS): %: %.c $(HDRS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
