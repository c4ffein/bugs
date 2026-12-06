# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# fs/ubifs/scan.c (with fs/ubifs/io.c, the sibling it validates nodes with).
# Each test includes the kernel .c files through common.h; nothing of the
# kernel is copied here.  $(KERNEL)/fs/ubifs is LAST on the include path: it
# only supplies scan.c, io.c, ubifs-media.h and key.h.  The real ubifs.h is
# in that directory too and scan.c / io.c include it by name; common.h
# defines its include guard first, so it expands to nothing and
# shim/ubifs_shim.h stands in for it.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
             -I$(KERNEL)/fs/ubifs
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
