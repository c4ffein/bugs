# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/pinctrl, the subsystem core (top-level files only; the vendor
# subdirectories are separate candidates).
# Include strategy: include-the-.c.  Each test includes one of two harness
# headers, which set the CONFIG_* options, include shim/pc_world.h (a fake
# kernel with allocation / WARN / lock / refcount checkers and a fail-at-N
# allocator) and then the kernel .c files by path:
#   pc_core_harness.h  core.c + pinmux.c + pinconf.c   (no OF, no debugfs)
#   pc_dt_harness.h    pinctrl-utils.c + pinconf-generic.c   (CONFIG_OF)
# The kernel's pinctrl headers are used as they are: drivers/pinctrl/*.h
# through the .c files' quoted includes, include/linux/pinctrl/*.h through
# shim/linux/pinctrl/*.h, which include the real file by path (PC_KH_*).
# Every other <linux/...> header lands on shim/linux/*.h -> pc_world.h.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function \
             -Wno-unused-variable -Wno-unused-but-set-variable
KPC        = $(KERNEL)/drivers/pinctrl
KHP        = $(KERNEL)/include/linux/pinctrl
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) \
  -DPC_CORE_C='"$(KPC)/core.c"' \
  -DPC_PINMUX_C='"$(KPC)/pinmux.c"' \
  -DPC_PINCONF_C='"$(KPC)/pinconf.c"' \
  -DPC_UTILS_C='"$(KPC)/pinctrl-utils.c"' \
  -DPC_PINCONF_GENERIC_C='"$(KPC)/pinconf-generic.c"' \
  -DPC_KH_MACHINE='"$(KHP)/machine.h"' \
  -DPC_KH_PINCTRL_STATE='"$(KHP)/pinctrl-state.h"' \
  -DPC_KH_PINCTRL='"$(KHP)/pinctrl.h"' \
  -DPC_KH_PINCONF='"$(KHP)/pinconf.h"' \
  -DPC_KH_PINCONF_GENERIC='"$(KHP)/pinconf-generic.h"' \
  -DPC_KH_PINMUX='"$(KHP)/pinmux.h"' \
  -DPC_KH_CONSUMER='"$(KHP)/consumer.h"' \
  -DPC_KH_DEVINFO='"$(KHP)/devinfo.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard *.h) shim/pc_world.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
