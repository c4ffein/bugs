# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# sound/soc/amd/vangogh (ACP 5.x): each test #includes acp5x-i2s.c or
# acp5x-pcm-dma.c from the checkout (-I$(VG)); shim/ replaces the kernel,
# ALSA and ASoC headers they include (shim/acp5x_shim.h), on top of the
# system's uapi <sound/asound.h>.  No __KERNEL__: asound.h must take its
# userspace branch.  -fwrapv as the kernel's -fno-strict-overflow.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
VG        := $(KERNEL)/sound/soc/amd/vangogh
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined -fwrapv \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(VG)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c vg_fake.h shim/acp5x_shim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; ASAN_OPTIONS=detect_leaks=0 timeout 600 $(CURDIR)/$$t; \
	  echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
