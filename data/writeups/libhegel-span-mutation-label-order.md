<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein -->

# libhegel: a span label's value changes what a seed generates

Found 2026-11-30 by hegel-c's `experiments/libhegel-vs-hegel-c`, re-run on
libhegel 0.53.2. Reported as hegeldev/hegel#127 (2026-12-01), fix sent as
hegeldev/hegel#134 (2026-12-06).

**Status, 2026-12-08: fixed upstream in libhegel 0.53.4.** The pull request was
merged on 2026-12-07 and released the same day. With the reproducer below,
0.53.3 still gives the two checksums and 0.53.4 gives one for the five labels
(`e865bf8d2828b2f0`).

## What happens

The same test with the same seed generates different test cases when only
the value of a span label differs. `hegel.h` says "Labels have no meaning
beyond identity". Each run is still reproducible from its seed: the
difference shows between two versions of a test that differ in a label.

How it was seen: in the experiment's tree pair, the program written on
libhegel directly and the hegel-c one draw the same values in the same
order and differ in one span label. On seed 11 they reach the first failure
at case 16 (label 1) and at case 22 (hegel-c's hashed label), and run 919
and 1640 executions to the same counterexample. On the other 19 seeds the
two run the same number of executions.

The engine's own spans (`hegel.integer`, ...) are groups too, which is why
one user label is enough.

## Cause

`try_span_mutation` (`libhegel/src/native/test_runner.rs`) groups a test
case's spans by label in a hash map keyed by label, keeps the groups of two
or more spans in the map's iteration order, and picks one by random index.
The order follows the labels' hashes, so the same random index names a
different group under different label values. Hypothesis, which this is a
port of, fills a dict in span order.

## Reproducer

Four spans of two integer draws per test case, seed 1, the label taken from
the command line, printing a checksum of everything drawn over the run.
The same output on libhegel 0.50.0, 0.53.2 and 0.53.3 (run 2026-12-06):

```
$ for l in 1 2 7 12345 14695981039346656037; do ./labels $l; done
label 1: 100 cases, checksum b0aaf2e0e3298a20
label 2: 100 cases, checksum b0aaf2e0e3298a20
label 7: 100 cases, checksum e865bf8d2828b2f0
label 12345: 100 cases, checksum b0aaf2e0e3298a20
label 14695981039346656037: 100 cases, checksum e865bf8d2828b2f0
```

`labels.c` (the `hegel_mark_complete` and `hegel_run_start` calls are those
of libhegel 0.52 and later):

```c
#include <stdio.h>
#include <stdlib.h>
#include "hegel.h"

int main(int argc, char **argv) {
    uint64_t label = strtoull(argc > 1 ? argv[1] : "1", NULL, 0);
    hegel_context_t *ctx = hegel_context_new();
    hegel_settings_t *s;
    hegel_run_t *run;
    hegel_test_case_t *tc;
    uint64_t sum = 0;
    int cases = 0;

    hegel_settings_new(ctx, &s);
    hegel_settings_set_database(ctx, s, &(hegel_string_t){"", 0});
    hegel_settings_set_seed(ctx, s, 1, true);
    hegel_run_start(ctx, s, NULL, NULL, &run);
    while (hegel_next_test_case(ctx, run, &tc) == HEGEL_OK && tc) {
        uint32_t status = HEGEL_STATUS_VALID;
        for (int i = 0; i < 4 && status == HEGEL_STATUS_VALID; i++) {
            int64_t a = 0, b = 0;
            if (hegel_start_span(ctx, tc, label) != HEGEL_OK ||
                hegel_generate_integer(ctx, tc, 0, 1000, &a) != HEGEL_OK ||
                hegel_generate_integer(ctx, tc, 0, 1000, &b) != HEGEL_OK ||
                hegel_stop_span(ctx, tc, false) != HEGEL_OK)
                status = HEGEL_STATUS_OVERRUN;
            sum = (sum * 31 + (uint64_t)a) * 31 + (uint64_t)b;
        }
        cases++;
        hegel_mark_complete(ctx, tc, status, NULL, NULL, NULL);
        hegel_test_case_free(ctx, tc);
    }
    printf("label %llu: %d cases, checksum %016llx\n", (unsigned long long)label, cases,
           (unsigned long long)sum);
    return 0;
}
```

```
$ cc -o labels labels.c -Ilibhegel/include -Ltarget/release -lhegel_c -Wl,-rpath,$PWD/target/release
```

## Fix

Take the groups in the order their first span appears in the test case, so
which group a probe picks follows from the shape of the test case and not
from the values of its labels. With that change the labels above all print
the same checksum, and in the experiment (a 0.53.2 build with the change)
six label values give the same number of executions on all 20 seeds.
What a given seed generates changes once with the release that carries it.

## Upstream

The maintainer's first reading (2026-12-01) was that only the C ABI and
Java expose labels, so reproducibility is not at stake. Examples through
the frontends followed (2026-12-04): Python's `gs.builds` and
`@hegel.composite` and Rust's `#[derive(DefaultGenerator)]` derive labels
from names, so renaming a class or a composite changes what a seed
generates. Answer the same day: the patch is reasonable, but the engine
cannot promise that executions never depend on spans, because whether two
labels collide can vary between runs (true in Hypothesis as well).
