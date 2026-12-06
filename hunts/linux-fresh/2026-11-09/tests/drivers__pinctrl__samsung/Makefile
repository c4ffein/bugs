# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# pinctrl/samsung: each test #includes drivers/pinctrl/samsung/pinctrl-samsung.c
# whole, straight from the checkout (it pulls ../core.h and pinctrl-samsung.h
# from there too).  Every <linux/...> it includes resolves to a stand-in in
# shim/ (kernel API as macros / static inlines that report "nothing there");
# tools/include is not on the path.  CONFIG_DEBUG_FS is on, as on most
# kernels, so samsung_pin_dbg_show is compiled.  UBSan errors abort
# (-fno-sanitize-recover), so an out-of-range shift is a failing case.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable -Wno-unused-but-set-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) \
             -I$(KERNEL)/drivers/pinctrl/samsung -D__KERNEL__=0 -DCONFIG_DEBUG_FS=1
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c samsung_fixture.h $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
