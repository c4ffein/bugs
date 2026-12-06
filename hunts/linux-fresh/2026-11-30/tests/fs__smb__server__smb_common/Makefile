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
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include
# The kernel sources are compiled straight from the checkout: common.h
# #includes these two paths.  fs/smb/server/ is deliberately not on the
# include path (it has a glob.h that would shadow libc's); smb_common.c finds
# its own headers next to itself, and shim/ksmbd_shim.h takes the include
# guards of the ksmbd-internal ones it replaces.
CPPFLAGS  += -DKSMBD_SMB_COMMON_C='"$(KERNEL)/fs/smb/server/smb_common.c"' \
             -DKERNEL_CTYPE_C='"$(KERNEL)/lib/ctype.c"'
# The kernel builds with -Wno-pointer-sign; smb_common.c relies on it.
CPPFLAGS  += -Wno-pointer-sign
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
