# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# H10.a: ni_routes.c + ni_routing tables.  Each test is one translation unit
# that #includes the kernel .c files from $(KERNEL) (shim_a/niroutes_tu.h);
# shim_a/linux/*.h stand in for the kernel headers (types/errno chain to the
# system uapi headers with #include_next, so glibc's own includes stay safe).
NIR_TESTS = test_niroutes_table_invariants test_niroutes_route_model \
            test_niroutes_get_routes test_niroutes_source_roundtrip \
            test_niroutes_regval_unique test_niroutes_regval_alias \
            test_niroutes_sort_model test_niroutes_assign test_niroutes_reachable \
            test_niroutes_rtsi_mux
$(foreach t,$(NIR_TESTS),$(eval CPPFLAGS_$(t) = -I$(CURDIR)/shim_a))
