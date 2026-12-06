# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# hns3vf mailbox (drivers/net/ethernet/hisilicon/hns3/hns3vf/hclgevf_mbx.c),
# compiled from the checkout: shim/hns3vf_harness.h #includes hclgevf_mbx.c;
# the real hns3 headers (hnae3.h, hclge_mbx.h, hns3_common/*.h,
# hns3vf/hclgevf_{main,cmd,trace}.h) are used as-is, and every kernel header
# they include (<linux/*.h>, <net/*.h>, <trace/define_trace.h>) is a one-line
# shim pointing at shim/hns3_kshim.h.  No tools/include, no __KERNEL__.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
HNS3      := $(KERNEL)/drivers/net/ethernet/hisilicon/hns3
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CFLAGS    += -fno-sanitize-recover=undefined -fwrapv -Wno-unused-function -Wno-unused-variable
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(HNS3) -I$(HNS3)/hns3_common -I$(HNS3)/hns3vf
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c shim/hns3vf_harness.h shim/hns3_kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
