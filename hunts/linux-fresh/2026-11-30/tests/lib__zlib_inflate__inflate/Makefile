# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/zlib_inflate/inflate.c (with inftrees.c and inffast.c, which it cannot
# run without).  The tests #include the three kernel .c files through
# common.h, so they are built with the sanitizers below.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
# shim/linux/{zlib,zutil,zconf}.h forward to the kernel's own headers by
# absolute path (the three are self-contained; $(KERNEL)/include itself must
# stay off the include path).  -I$(KERNEL)/lib/zlib_inflate is what lets
# common.h say #include "inflate.c".
KINC       = $(KERNEL)/include/linux
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
             -I$(KERNEL)/lib/zlib_inflate \
             -DZT_KERNEL_ZLIB_H='"$(KINC)/zlib.h"' \
             -DZT_KERNEL_ZUTIL_H='"$(KINC)/zutil.h"' \
             -DZT_KERNEL_ZCONF_H='"$(KINC)/zconf.h"'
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
