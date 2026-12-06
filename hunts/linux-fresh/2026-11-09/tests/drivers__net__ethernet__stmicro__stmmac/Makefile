# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# stmmac (drivers/net/ethernet/stmicro/stmmac): each test #includes one
# driver .c straight from the checkout, after shim/stmmac_shim.h, which
# swallows the driver's common.h / stmmac.h (by their include guards) and
# supplies the members the tested files use.  The real descs.h, hwif.h,
# dwmac4*.h, dwxgmac2.h, stmmac_vlan.h, stmmac_est.h, stmmac_ptp.h and
# include/linux/stmmac.h are used as they are.  tools/include is NOT on the
# path: every <linux/...> the tested files include has a stand-in in shim/.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
STMMAC    := $(KERNEL)/drivers/net/ethernet/stmicro/stmmac
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable -Wno-unused-but-set-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(STMMAC) -D__KERNEL__=0 \
             '-DKLINUX_STMMAC_H="$(KERNEL)/include/linux/stmmac.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
