# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/gpu/drm/amd/display/dc/dml/dcn10 (dcn10_fpu.c: the DCN 1.0 DML
# tables and dcn10_resource_construct_fp).
# Include strategy: include-the-.c.  The tests include dcn10_harness.h,
# which includes shim/dcn10_world.h and then dcn10_fpu.c from the checkout
# (DCN10_FPU_C).  The .c's "dcn10/dcn10_resource.h" and "resource.h" land
# on shims (shim/ is on the include path, the .c's own directory has
# neither); its "dcn10_fpu.h" is the real one next to it.  The world takes
# the real DML table structs (dml/display_mode_structs.h, which pulls in
# its neighbours dc_features.h and display_mode_enums.h) and the real
# ASIC-revision macros (include/dal_asic_id.h) by path.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
KDISP      = $(KERNEL)/drivers/gpu/drm/amd/display
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) \
  -DDCN10_FPU_C='"$(KDISP)/dc/dml/dcn10/dcn10_fpu.c"' \
  -DDCN_MODE_STRUCTS_H='"$(KDISP)/dc/dml/display_mode_structs.h"' \
  -DDCN_ASIC_ID_H='"$(KDISP)/include/dal_asic_id.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c dcn10_harness.h shim/dcn10_world.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
