/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 c4ffein
 *
 * collection_mean.c: the mean length of a collection drawn through
 * hegel_new_collection with min_size 0, for a max_size of 50, 1000 and
 * UINT64_MAX (2000 test cases each, seed 1).  Uses libhegel/include/hegel.h only.
 *
 * Build, from the root of hegeldev/hegel after `cargo build --release -p hegeltest-c`:
 *   cc -O1 -o collection_mean collection_mean.c -Ilibhegel/include -Ltarget/release -lhegel_c \
 *      -Wl,-rpath,$PWD/target/release
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "hegel.h"
#define CHECK(call) do { if ((call) != HEGEL_OK) { hegel_string_t e = hegel_context_last_error(ctx); fprintf(stderr, "%s: %.*s\n", #call, (int)e.len, e.data); exit(2); } } while (0)
int main(void) {
    hegel_context_t *ctx = hegel_context_new();
    { hegel_string_t v; CHECK(hegel_version(ctx, &v)); printf("libhegel %.*s\n", (int)v.len, v.data); }
    uint64_t maxes[] = {50, 1000, UINT64_MAX};
    for (int m = 0; m < 3; m++) {
        hegel_settings_t *settings;
        CHECK(hegel_settings_new(ctx, &settings));
        CHECK(hegel_settings_set_test_cases(ctx, settings, 2000));
        CHECK(hegel_settings_set_database(ctx, settings, &(hegel_string_t){"", 0}));
        CHECK(hegel_settings_set_verbosity(ctx, settings, HEGEL_VERBOSITY_QUIET));
        CHECK(hegel_settings_set_seed(ctx, settings, 1, true));
        hegel_run_t *run;
        CHECK(hegel_run_start(ctx, settings, hegel_output_stderr, NULL, &run));
        uint64_t cases = 0, total = 0, longest = 0;
        for (;;) {
            hegel_test_case_t *tc;
            CHECK(hegel_next_test_case(ctx, run, &tc));
            if (tc == NULL) break;
            hegel_collection_t *c = NULL;
            hegel_result_t rc = hegel_new_collection(ctx, tc, 0, maxes[m], &c);
            uint64_t n = 0; bool more = false, stopped = rc != HEGEL_OK;
            while (!stopped) {
                rc = hegel_collection_more(ctx, tc, c, &more);
                if (rc != HEGEL_OK) { stopped = true; break; }
                if (!more) break;
                int64_t v;
                rc = hegel_generate_integer(ctx, tc, 0, 255, &v);
                if (rc != HEGEL_OK) { stopped = true; break; }
                n++;
            }
            if (stopped) { CHECK(hegel_mark_complete(ctx, tc, HEGEL_STATUS_OVERRUN, NULL, NULL, NULL)); }
            else { cases++; total += n; if (n > longest) longest = n; CHECK(hegel_mark_complete(ctx, tc, HEGEL_STATUS_VALID, NULL, NULL, NULL)); }
            CHECK(hegel_collection_free(ctx, c));
            CHECK(hegel_test_case_free(ctx, tc));
        }
        CHECK(hegel_run_free(ctx, run));
        CHECK(hegel_settings_free(ctx, settings));
        if (maxes[m] == UINT64_MAX) printf("max_size UINT64_MAX: "); else printf("max_size %llu: ", (unsigned long long)maxes[m]);
        printf("%llu collections, mean length %.2f, longest %llu\n", (unsigned long long)cases, cases ? (double)total / cases : 0.0, (unsigned long long)longest);
    }
    hegel_context_free(ctx);
    return 0;
}
