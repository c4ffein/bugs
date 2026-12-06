# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# fs/crypto property tests.  Each test_*.c includes harness.h, which
# #includes fs/crypto/{crypto,fname,policy,hooks}.c and lib/base64.c from the
# kernel checkout; shim/ stands in for every kernel header they reach except
# include/linux/fscrypt.h, include/linux/base64.h and the fscrypt UAPI, which
# are used as-is ($(KERNEL) is on the include path for that).
# No tools/include: its headers would shadow glibc's view of <linux/errno.h>.
#
# -fno-sanitize=shift-base: the kernel is GNU C, where left-shifting a negative
# value is defined (lib/base64.c relies on it to detect invalid characters).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize=shift-base -fno-strict-aliasing -fno-strict-overflow \
             -Wno-unused-parameter -Wno-sign-compare -Wno-pointer-sign \
             -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) -D_GNU_SOURCE -D__KERNEL__=0 \
             -DCONFIG_FS_ENCRYPTION=1
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c harness.h $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
