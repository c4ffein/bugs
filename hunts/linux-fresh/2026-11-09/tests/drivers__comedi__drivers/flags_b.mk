# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# H10.b's tests (ni_tio.c, ni_tiocmd.c, mite.c): each is one translation
# unit that #includes the kernel .c from the checkout ($(KERNEL) is on the
# include path), with shim_b/ first for <linux/...> stand-ins.  shim_b's
# linux/errno.h forwards to the system header (glibc reaches it from
# <errno.h>); no shim_b header shadows another header glibc includes.
CPPFLAGS_test_nitio_arm = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_clock_period = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_clock_reject = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_clock_roundtrip = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_cmdtest = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_counter_mode = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_gate_reject = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_gate_roundtrip = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_insn_rw = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_routing_oob = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_routing_roundtrip = -I$(CURDIR)/shim_b
CPPFLAGS_test_nitio_sync_mode = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_channels = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_prep_dma = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_ring_descs = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_ring_small = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_sync_input = -I$(CURDIR)/shim_b
CPPFLAGS_test_mite_sync_output = -I$(CURDIR)/shim_b
