# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/clk, written by three agents, one file prefix and one include
# setup each:
#   test_core_*  H14   (clk-mux, clk-gate, clk-multiplier, clk-fixed-factor)  shim_core/
#   test_div_*   H14.a (clk-divider, clk-fractional-divider)                  shim_div/
#   test_drv_*   H14.b (rate math of the chip drivers)                        shim_drv/
# Each prefix may add flags in <prefix>.mk (CORE_CPPFLAGS, DIV_CPPFLAGS,
# DRV_CPPFLAGS); its own shim dir always comes first on the include path.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -std=gnu11 -fno-strict-overflow \
             -Wno-error=incompatible-pointer-types -Wno-error=int-conversion \
             -Wno-error=implicit-function-declaration
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

-include core.mk
-include div.mk
-include drv.mk

test_core_%: SHIMFLAGS = -I$(CURDIR)/shim_core $(CORE_CPPFLAGS)
test_div_%:  SHIMFLAGS = -I$(CURDIR)/shim_div $(DIV_CPPFLAGS)
test_drv_%:  SHIMFLAGS = -I$(CURDIR)/shim_drv $(DRV_CPPFLAGS)

all: $(TESTS)
%: %.c
	$(CC) $(SHIMFLAGS) -I$(CURDIR) -I$(REPO_ROOT) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
