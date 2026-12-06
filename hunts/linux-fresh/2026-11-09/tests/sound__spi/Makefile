# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# sound/spi (at73c213.c, the AT73C213 DAC on an Atmel SSC).
# Include strategy: include-the-.c.  Every test includes at73_harness.h,
# which includes shim/at73_world.h (a fake kernel: clk, spi, irq, ALSA
# card/pcm/control, SSC MMIO, with resource counters and a fail-at-N
# injector) and then the driver .c straight from the checkout.  All the
# driver's #includes land on empty shims in shim/; the SSC register header
# and the board-info header are the real ones (AT73_SSC_H, AT73_BOARD_H).
# No tools/include and no -D__KERNEL__: nothing from the kernel's own
# headers is wanted besides those two.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) \
             -DAT73_SRC='"$(KERNEL)/sound/spi/at73c213.c"' \
             -DAT73_SSC_H='"$(KERNEL)/include/linux/atmel-ssc.h"' \
             -DAT73_BOARD_H='"$(KERNEL)/include/linux/spi/at73c213.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c at73_harness.h shim/at73_world.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test_bitrate_target8k test_bitrate_lowclk test_bitrate_lowclk_target8k: test_bitrate.c
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
