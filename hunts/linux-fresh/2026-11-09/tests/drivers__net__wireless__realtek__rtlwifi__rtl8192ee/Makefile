# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/net/wireless/realtek/rtlwifi/rtl8192ee, in userspace.
# Include strategy (mixed): the REAL rtlwifi headers (wifi.h, pci.h, base.h,
# ...) are used as they are; every <linux/...> / <net/...> header they pull
# in is a stub in shim/ that includes shim/kshim.h (our minimal kernel +
# mac80211 surface).  Tests #include the driver .c straight from the
# checkout ("rtl8192ee/trx.c", "stats.c", ...) and define, after it, the
# few rtlwifi-core functions it calls that are not compiled in.
# tools/include is deliberately NOT on the path: shim/ must answer every
# kernel header, so nothing mixes with a second copy of the kernel types.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
RTL        = $(KERNEL)/drivers/net/wireless/realtek/rtlwifi
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
# Kernel code built as userspace C: keep GCC 14's new hard errors as warnings
# (a missing prototype then shows up at link time, below, instead of
# failing the whole file), and quiet the noise kernel style makes.
CFLAGS    += -std=gnu11 -fno-strict-aliasing -Wno-unused-function -Wno-unused-variable \
             -Wno-unused-but-set-variable -Wno-address-of-packed-member \
             -Wno-error=implicit-function-declaration -Wno-error=int-conversion \
             -Wno-error=incompatible-pointer-types -Wno-pointer-sign
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(RTL) -D__KERNEL__=0
# Safety net: a driver function the test never calls but forgot to stub
# still links (lazy binding: it would only fail if actually called).
LDFLAGS   += -Wl,--unresolved-symbols=ignore-in-object-files -Wl,-z,lazy
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard shim/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
