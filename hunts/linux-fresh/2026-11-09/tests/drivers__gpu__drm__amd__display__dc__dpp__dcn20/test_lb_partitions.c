/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/*
 * drivers/gpu/drm/amd/display/dc/dpp/dcn20/dcn20_dpp.c:
 * dscl2_calc_lb_num_partitions() and dscl2_spl_calc_lb_num_partitions()
 * (the DCN20/30/201 line-buffer partition count, used to check that the
 * vertical scaler taps fit the line buffer).
 *
 * 1. Differential: the SPL variant (used through dc_spl_translate.c) and the
 *    DC variant compute the same counts for the same viewport / recout widths,
 *    alpha flag and memory config.  They are two copies of one formula.
 * 2. Contract ("compute the maximum number of lines that we can fit in the
 *    line buffer"), for widths 0..16384:
 *    - both counts in [0, 64]; at least 1 whenever one line of the smallest
 *      memory (970 units of 6 pixels) holds the line (width <= 5820);
 *    - the lines fit: count * ceil(width / 6) <= memory size, unless capped
 *      at 64;
 *    - maximal: count + 1 lines would not fit (unless capped at 64);
 *    - enabling alpha never increases the luma count;
 *    - wider lines never give more partitions (monotone).
 */
#include "hegel_c.h"
#include "lb_partitions_pinned.h"

static int lb_size_y(enum lb_memory_config c, bool alpha)
{
	int y, a;

	switch (c) {
	case LB_MEMORY_CONFIG_1: y = a = 970; break;
	case LB_MEMORY_CONFIG_2: y = a = 1290; break;
	case LB_MEMORY_CONFIG_3: y = 970 + 1290 + 3 * 484; a = 970 + 1290 + 484; break;
	default: y = a = 970 + 1290 + 484; break;
	}
	return alpha && a < y ? a : y;
}

static int lb_size_c(enum lb_memory_config c)
{
	switch (c) {
	case LB_MEMORY_CONFIG_1: return 970;
	case LB_MEMORY_CONFIG_2: return 1290;
	case LB_MEMORY_CONFIG_3: return 970 + 1290;
	default: return 970 + 1290 + 484;
	}
}

static void run(int vw, int vcw, int rw, bool alpha, enum lb_memory_config cfg,
		int *y, int *c)
{
	struct scaler_data s = { { 0, 0, vw, 1 }, { 0, 0, vcw, 1 }, { 0, 0, rw, 1 }, { alpha } };

	dscl2_calc_lb_num_partitions(&s, cfg, y, c);
}

static void check_fit(int count, int width, int mem, const char *what)
{
	/* a 0-wide line is counted as 1 pixel; memory is in units of 6 pixels */
	int line = ((width == 0 ? 1 : width) + 5) / 6;
	HEGEL_ASSERT(count >= 0 && count <= 64, "%s count %d out of [0,64]", what, count);
	if (width <= 5820)
		HEGEL_ASSERT(count >= 1, "%s: no line fits for width %d", what, width);
	if (count < 64) {
		HEGEL_ASSERT(count * line <= mem, "%s: %d lines of %d units overflow %d",
			     what, count, line, mem);
		HEGEL_ASSERT((count + 1) * line > mem, "%s: %d not maximal (%d units, mem %d)",
			     what, count, line, mem);
	}
}

static void test_lb_partitions(hegel_testcase *tc)
{
	int vw = hegel_draw_int(tc, 0, 16384);
	int vcw = hegel_draw_bool(tc) ? (vw + 1) / 2 : hegel_draw_int(tc, 0, 16384);
	int rw = hegel_draw_bool(tc) ? vw : hegel_draw_int(tc, 0, 16384);
	bool alpha = hegel_draw_bool(tc);
	enum lb_memory_config cfg = (enum lb_memory_config)hegel_draw_int(tc, 0, 3);
	int y, c, sy, sc, ny, nc, wy, wc, wider;
	struct spl_scaler_data ss = { { 0, 0, vw, 1 }, { 0, 0, vcw, 1 }, { 0, 0, rw, 1 } };
	char note[96];

	snprintf(note, sizeof(note), "viewport=%d viewport_c=%d recout=%d alpha=%d cfg=%d",
		 vw, vcw, rw, alpha, cfg);
	hegel_note(tc, note);

	run(vw, vcw, rw, alpha, cfg, &y, &c);
	dscl2_spl_calc_lb_num_partitions(alpha, &ss, cfg, &sy, &sc);
	HEGEL_ASSERT(y == sy && c == sc, "DC (%d,%d) vs SPL (%d,%d)", y, c, sy, sc);

	wy = vw < rw ? vw : rw;
	wc = vcw < rw ? vcw : rw;
	check_fit(y, wy, lb_size_y(cfg, alpha), "luma");
	check_fit(c, wc, lb_size_c(cfg), "chroma");

	run(vw, vcw, rw, false, cfg, &ny, &nc);
	HEGEL_ASSERT(y <= ny, "alpha raised luma partitions %d -> %d", ny, y);

	wider = hegel_draw_int(tc, 0, 64);
	run(vw + wider, vcw + wider, rw + wider, alpha, cfg, &ny, &nc);
	HEGEL_ASSERT(ny <= y && nc <= c, "wider lines (+%d) gave more partitions: (%d,%d) -> (%d,%d)",
		     wider, y, c, ny, nc);
}

int main(void)
{
	hegel_run_test_n(test_lb_partitions, 3000);
	return 0;
}
