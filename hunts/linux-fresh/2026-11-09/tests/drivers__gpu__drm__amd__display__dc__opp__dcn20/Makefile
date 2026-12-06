# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/gpu/drm/amd/display/dc/opp/dcn20: dcn20_opp.c is #included from the
# kernel checkout by opp_harness.h.  Include order matters: shim/ first (it
# shadows core_types.h and dm_services.h), then the real dcn20/dcn10 OPP
# headers, the real reg_helper.h (dc/inc), dc/ (for dcn30/dcn30_opp.h) and
# the asic_reg mask/shift headers.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
DC         = $(KERNEL)/drivers/gpu/drm/amd/display/dc
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(DC)/opp/dcn20 -I$(DC)/opp \
             -I$(DC)/inc -I$(DC) -I$(KERNEL)/drivers/gpu/drm/amd/include/asic_reg \
             -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c opp_harness.h $(wildcard shim/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
