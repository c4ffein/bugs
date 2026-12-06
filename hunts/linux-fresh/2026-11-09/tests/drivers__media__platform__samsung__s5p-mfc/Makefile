# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/media/platform/samsung/s5p-mfc: the kernel .c files are #included
# from the checkout (mfc_v6_harness.h includes s5p_mfc_opr_v6.c,
# test_priv_buf_alloc.c includes s5p_mfc_opr.c); shim/ stands in for the
# kernel headers; the V4L2 uapi headers come from the checkout itself.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC       = $(KERNEL)/drivers/media/platform/samsung/s5p-mfc
KUAPI      = $(KERNEL)/include/uapi/linux
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable \
             -Wno-format -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KSRC) \
             -DKUAPI_VIDEODEV2='"$(KUAPI)/videodev2.h"' \
             -DKUAPI_V4L2_CONTROLS='"$(KUAPI)/v4l2-controls.h"' \
             -DKUAPI_V4L2_COMMON='"$(KUAPI)/v4l2-common.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c mfc_v6_harness.h shim/kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
