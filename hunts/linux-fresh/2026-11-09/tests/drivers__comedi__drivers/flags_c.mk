# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# H10.c: the board drivers' pure helpers (cmdtest, ns->divisor, chanlist
# checks, munge, firmware parsing).  Every test_drv_*.c here is H10.c's.
# Each test is one translation unit that #includes the driver .c straight
# from $(KERNEL) (and comedi_8254.c where the real cascade divisor search
# is needed).  shim_c/linux/*.h all route to shim_c/kshim.h (userspace
# stand-ins); shim_c/linux/comedi.h and shim_c/linux/comedi/*.h wrap the
# REAL kernel headers (reached as "include/..." through -I$(KERNEL)).
# No glibc-used header name (linux/types.h, linux/errno.h, asm/*) is
# shadowed.  comedi core functions are stubbed in shim_c/comedi_stubs.h;
# generators and the convergence check live in shim_c/h10c_cmd.h.
DRV_C_TESTS = $(basename $(wildcard test_drv_*.c))
$(foreach t,$(DRV_C_TESTS),$(eval CPPFLAGS_$(t) = -I$(CURDIR)/shim_c))
