# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/pinctrl/ultrarisc (H30).  The tests #include the kernel's
# pinctrl-ultrarisc.c and pinctrl-dp1000.c through ur_harness.h.  shim/ comes
# first; the kernel's include/ and tree root come after the system headers
# (-idirafter), so only <linux/pinctrl/*.h> and the two driver .c files are
# taken from the checkout.  No tools/include: its linux/ headers would
# compete with the shims.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) \
             -idirafter $(KERNEL)/include -idirafter $(KERNEL) \
             -DCONFIG_GENERIC_PINCONF=1 -DCONFIG_GENERIC_PINCTRL_GROUPS=1 \
             -DCONFIG_GENERIC_PINMUX_FUNCTIONS=1
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c ur_harness.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
