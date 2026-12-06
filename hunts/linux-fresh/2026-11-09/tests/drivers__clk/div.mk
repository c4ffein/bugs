# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
# test_div_*: kernel files are #included as "drivers/clk/..." and "lib/math/...".
DIV_CPPFLAGS = -I$(KERNEL)
