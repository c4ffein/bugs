# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# R-Car ISP (drivers/media/platform/renesas/rcar-isp): every test includes
# risp_harness.h, which #includes core.c, core-io.c and csisp.c straight
# from the checkout over the stand-in headers in shim/.  The one helper the
# driver needs from outside the module, v4l_bound_align_image(), is cut out
# of the checkout's v4l2-common.c at build time (v4l2_bound_align_pinned.c,
# never committed; `make clean` removes it).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC       = $(KERNEL)/drivers/media/platform/renesas/rcar-isp
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -std=gnu11 -Wno-unused-function -Wno-unused-variable -Wno-format-truncation
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KSRC)
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
PINNED     = v4l2_bound_align_pinned.c
DEPS       = risp_harness.h $(PINNED) $(wildcard shim/*.h shim/*/*.h shim/*/*/*/*.h) \
             $(KSRC)/core.c $(KSRC)/core-io.c $(KSRC)/csisp.c $(KSRC)/risp-core.h

all: $(TESTS)
$(PINNED): $(KERNEL)/drivers/media/v4l2-core/v4l2-common.c
	{ echo '/* SPDX-License-Identifier: GPL-2.0-or-later */'; \
	  echo '/* Generated at build time from $< (clamp_align .. v4l_bound_align_image); not committed. */'; \
	  sed -n '/^static unsigned int clamp_align(/,/^EXPORT_SYMBOL_GPL(v4l_bound_align_image);/p' $<; \
	} > $@
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS) $(PINNED)
.PHONY: all test clean
