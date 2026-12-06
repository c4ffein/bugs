# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
# test_drv_* (H14.b): the tests #include "clk-<chip>.c" straight from the
# kernel checkout; shim_drv/ (first on the path) stands in for its headers.
DRV_CPPFLAGS = -I$(KERNEL)/drivers/clk
