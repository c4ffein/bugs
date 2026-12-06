# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
# The kernel builds every architecture with unsigned plain char (top Makefile,
# "KBUILD_CFLAGS += -funsigned-char"); amiga.c compares a plain char holding an
# on-disk byte with ' ', so the tests build it the same way.
CFLAGS    += -funsigned-char
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include
# The kernel files are compiled straight from the checkout, never copied:
# common.h includes amiga.c (which finds check.h next to itself), and
# shim/linux/affs_hardblocks.h forwards to the self-contained UAPI header.
CPPFLAGS  += -DKERNEL_AMIGA_C='"$(KERNEL)/block/partitions/amiga.c"' \
             -DKERNEL_AFFS_HARDBLOCKS_H='"$(KERNEL)/include/uapi/linux/affs_hardblocks.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
