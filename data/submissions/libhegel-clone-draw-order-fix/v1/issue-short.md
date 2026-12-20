<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein -->

Draft issue for hegeldev/hegel, component `libhegel`. Status: **draft, not posted.**
The short version of `issue.md` next to this file: post one of the two, not both. Written 2026-12-20 on
libhegel 0.53.8 (tag `libhegel/0.53.8`, d5c3c7388). Same reproducer as the long one (`repro.c` of the kit
`witnesses/libhegel/libhegel-clone-draw-order`), less to read; the analysis is in `issue.md` and `pr.md`.
Everything below the line is the text to post.

---

# Clones: what a date, time or offset draw returns depends on which clone drew first

**Version:** libhegel 0.53.8 (tag `libhegel/0.53.8`, d5c3c7388), linux/amd64, built from source.

With a fixed seed, clones of a test case (`hegel_test_case_clone`) draw the same integers whatever order they are driven in. Dates, times and offsets are not deterministic in that way: their values depend on which clone makes the first such draw, so with clones on threads a seed no longer fixes the test cases a run generates. Maybe they could be deterministic too, as integers are?

Example, on one thread: two clones A and B in each test case, three draws each, in all 20 orders the six draws can be made in; a hash of what the clones drew:

| Kind | the 10 orders in which A draws first | the 10 orders in which B draws first |
|---|---|---|
| `hegel_generate_integer` | `fdc177eb28967be8` | `fdc177eb28967be8` |
| `hegel_generate_date` | `1f7f1be2c16d3f76` | `2b70e7b59b29ac8f` |
| `hegel_generate_time` | `03d20c1bbab40873` | `a14f2ed1b2b13258` |
| `hegel_generate_offset` | `f62536cd28aafc95` | `6e58ab924a0d5767` |

Same on seeds 0 to 29, and with three clones (one hash per clone that drew first).

Seems to be because the targeting rate of date and time draws is drawn on first use, from the RNG of whichever clone asks first (`NativeTestCase::datetime_parameters`), while the integer and float weights are drawn before any clone exists

I have a local patch I can turn into a PR: it draws the rate when the test case is created, like the integer and float weights => with it every kind has one hash whatever the order, and tests of libhegel and of the Rust frontend still pass (three tests that depended on their seeds are adjusted)  
It changes what every seed generates, once, so I understand if you'd rather have another solution or think the use-case this issue is for is too narrow

Happy to discuss it first, and thanks again for Hegel!

---

*100% Claude produced past this line*

<details>
<summary>Reproducer (C; needs only <code>hegel.h</code> and the static library), how to run it, and its output</summary>

```c
/*
 * repro.c: do two clones of one test case draw the same values whatever
 * the order their draws are made in?
 *
 * hegel.h says of hegel_test_case_clone: the clone "generates from its own
 * choice sequence, so a clone and its source can be driven concurrently
 * from different threads while staying deterministic under replay".
 *
 * One thread, no concurrency: for each kind of draw, one seed, 50 test
 * cases, two clones A and B of each test case making 3 draws each, in
 * every order the six draws can be made in (20: AAABBB, AABABB, ...,
 * BBBAAA). Computes a hash of every (clone, draw number, value) per
 * order and prints each distinct hash of a kind, with the number of
 * orders that gave it and which clone drew first in them. A kind should
 * have one hash.
 *
 * -DCLONES=3 -DDRAWS=2 at build time gives three clones and 90 orders.
 *
 * Build (from the repository root, after
 * `cargo build --release -p hegeltest-c`):
 *
 *   cc -Wall -Wextra -o repro repro.c -Ilibhegel/include \
 *      target/release/libhegel_c.a -lpthread -ldl -lm -lrt
 *
 * Run:
 *   ./repro [seed]
 *
 * Exits 1 when a kind's values depend on the order, 0 otherwise.
 */

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hegel.h"

#define STR(value) ((hegel_string_t){(value), sizeof(value) - 1})

#define CHECK(call)                                                                \
  do {                                                                             \
    hegel_result_t check_rc_ = (call);                                             \
    if (check_rc_ != HEGEL_OK) {                                                   \
      hegel_string_t check_msg_ = hegel_context_last_error (ctx);                  \
      fprintf (stderr, "%s:%d: %s: rc=%d %.*s\n", __FILE__, __LINE__, #call,       \
               (int) check_rc_, (int) check_msg_.len, check_msg_.data);            \
      exit (2);                                                                    \
    }                                                                              \
  } while (0)

static uint64_t mix (uint64_t h, uint64_t v)
{
  h ^= v;
  h *= 0x100000001b3ULL;
  return h ^ (h >> 29);
}

#ifndef CLONES
#define CLONES 2
#endif
#ifndef DRAWS
#define DRAWS 3
#endif
#define MAX_ORDERS 2048

static const char * kind;
static char orders[MAX_ORDERS][CLONES * DRAWS + 1];
static size_t n_orders;

/* Every sequence of CLONES * DRAWS letters with DRAWS of each, in
   alphabetical order. */
static void all_orders (char * order, int position, int * left)
{
  if (position == CLONES * DRAWS) {
    if (n_orders == MAX_ORDERS) {
      fprintf (stderr, "more than %d orders\n", MAX_ORDERS);
      exit (2);
    }
    memcpy (orders[n_orders++], order, CLONES * DRAWS + 1);
    return;
  }
  for (int who = 0; who < CLONES; who++) {
    if (left[who] == 0) continue;
    left[who]--;
    order[position] = (char) ('A' + who);
    all_orders (order, position + 1, left);
    left[who]++;
  }
}

/* One draw on `tc`; returns a hash of the value, or sets *rc. */
static uint64_t draw (hegel_context_t * ctx, hegel_test_case_t * tc, hegel_result_t * rc)
{
  if (strcmp (kind, "int") == 0) {
    int64_t v = 0;
    *rc = hegel_generate_integer (ctx, tc, 0, 1000000, &v);
    return (uint64_t) v;
  }
  if (strcmp (kind, "date") == 0) {
    hegel_date_t lo = { 1, 1, 1 }, hi = { 9999, 12, 31 }, v = { 0, 0, 0 };
    *rc = hegel_generate_date (ctx, tc, lo, hi, NULL, &v);
    return mix (mix ((uint64_t) v.year, v.month), v.day);
  }
  if (strcmp (kind, "time") == 0) {
    hegel_time_t lo = { 0, 0, 0, 0 }, hi = { 23, 59, 59, 999999999 }, v = { 0, 0, 0, 0 };
    *rc = hegel_generate_time (ctx, tc, lo, hi, 0, &v);
    return mix (mix (mix (v.hour, v.minute), v.second), v.nanosecond);
  }
  if (strcmp (kind, "offset") == 0) {
    hegel_offset_t v;
    memset (&v, 0, sizeof v);
    *rc = hegel_generate_offset (ctx, tc, -3600, 3600, 0, false, &v);
    return (uint64_t) v.seconds;
  }
  fprintf (stderr, "unknown kind %s\n", kind);
  exit (2);
}

/* One run of 50 test cases with the clones driven in `order`; returns
   the hash of what they drew. */
static uint64_t run_order (hegel_context_t * ctx, uint64_t seed, const char * order, uint64_t * out_cases)
{
  hegel_settings_t * settings;
  CHECK (hegel_settings_new (ctx, &settings));
  CHECK (hegel_settings_set_test_cases (ctx, settings, 50));
  CHECK (hegel_settings_set_database (ctx, settings, &STR ("")));
  CHECK (hegel_settings_set_seed (ctx, settings, seed, true));
  hegel_run_t * run;
  CHECK (hegel_run_start (ctx, settings, hegel_output_stderr, NULL, &run));

  uint64_t h = 0, cases = 0;
  for (;;) {
    hegel_test_case_t * tc;
    CHECK (hegel_next_test_case (ctx, run, &tc));
    if (tc == NULL) break;
    cases++;
    hegel_test_case_t * clone[CLONES];
    for (int who = 0; who < CLONES; who++) CHECK (hegel_test_case_clone (ctx, tc, &clone[who]));
    uint64_t v[CLONES][DRAWS] = { { 0 } };
    int count[CLONES] = { 0 };
    hegel_result_t rc = HEGEL_OK;
    for (const char * p = order; *p && rc == HEGEL_OK; p++) {
      int who = *p - 'A';
      v[who][count[who]] = draw (ctx, clone[who], &rc);
      count[who]++;
    }
    if (rc == HEGEL_E_STOP_TEST) {
      CHECK (hegel_mark_complete (ctx, tc, HEGEL_STATUS_OVERRUN, NULL, NULL, NULL));
    } else if (rc == HEGEL_E_ASSUME) {
      CHECK (hegel_mark_complete (ctx, tc, HEGEL_STATUS_INVALID, NULL, NULL, NULL));
    } else if (rc != HEGEL_OK) {
      hegel_string_t err = hegel_context_last_error (ctx);
      fprintf (stderr, "draw failed: rc=%d %.*s\n", (int) rc, (int) err.len, err.data);
      exit (2);
    } else {
      for (int who = 0; who < CLONES; who++)
        for (int i = 0; i < DRAWS; i++) h = mix (mix (h, (uint64_t) (who * DRAWS + i)), v[who][i]);
      CHECK (hegel_mark_complete (ctx, tc, HEGEL_STATUS_VALID, NULL, NULL, NULL));
    }
    for (int who = 0; who < CLONES; who++) CHECK (hegel_test_case_free (ctx, clone[who]));
    CHECK (hegel_test_case_free (ctx, tc));
  }
  CHECK (hegel_run_free (ctx, run));
  CHECK (hegel_settings_free (ctx, settings));
  *out_cases = cases;
  return h;
}

int main (int argc, char ** argv)
{
  uint64_t seed = argc > 1 ? strtoull (argv[1], NULL, 10) : 4242;
  static const char * const kinds[] = { "int", "date", "time", "offset" };
  hegel_context_t * ctx = hegel_context_new ();
  hegel_string_t version;
  int different = 0;
  char order[CLONES * DRAWS + 1] = "";
  int left[CLONES];

  for (int who = 0; who < CLONES; who++) left[who] = DRAWS;
  all_orders (order, 0, left);
  if (hegel_version (ctx, &version) == HEGEL_OK)
    printf ("libhegel %.*s, seed %" PRIu64 "\n", (int) version.len, version.data, seed);
  printf ("%d clones of each test case, %d draws each, %zu orders (%s to %s)\n", CLONES, DRAWS, n_orders,
          orders[0], orders[n_orders - 1]);
  for (size_t k = 0; k < sizeof kinds / sizeof *kinds; k++) {
    static uint64_t hashes[MAX_ORDERS], cases[MAX_ORDERS];
    size_t distinct = 0;
    kind = kinds[k];
    for (size_t o = 0; o < n_orders; o++) hashes[o] = run_order (ctx, seed, orders[o], &cases[o]);
    for (size_t o = 0; o < n_orders; o++) {
      size_t earlier = 0, total = 0, first[CLONES] = { 0 };
      while (earlier < o && hashes[earlier] != hashes[o]) earlier++;
      if (earlier < o) continue;                /* this hash was printed already */
      distinct++;
      for (size_t p = o; p < n_orders; p++) {
        if (hashes[p] != hashes[o]) continue;
        total++;
        first[orders[p][0] - 'A']++;
      }
      printf ("%-8s hash %016" PRIx64 " (%" PRIu64 " cases): %2zu orders;", kind, hashes[o], cases[o], total);
      for (int who = 0; who < CLONES; who++) printf (" %c drew first in %zu%s", 'A' + who, first[who], who + 1 < CLONES ? "," : "\n");
    }
    printf ("%-8s %s\n", kind, distinct == 1 ? "same in every order" : "DIFFERENT: what a clone draws depends on "
            "the order the clones were driven in");
    different += distinct != 1;
  }
  CHECK (hegel_context_free (ctx));
  return different ? 1 : 0;
}
```

From the repository root:

```sh
cargo build --release -p hegeltest-c
cc -Wall -Wextra -o repro repro.c -Ilibhegel/include \
   target/release/libhegel_c.a -lpthread -ldl -lm -lrt
./repro; echo "exit status: $?"
```

For three clones of two draws each (90 orders), add `-DCLONES=3 -DDRAWS=2` to the `cc` line.

```
libhegel 0.53.8, seed 4242
2 clones of each test case, 3 draws each, 20 orders (AAABBB to BBBAAA)
int      hash fdc177eb28967be8 (50 cases): 20 orders; A drew first in 10, B drew first in 10
int      same in every order
date     hash 1f7f1be2c16d3f76 (50 cases): 10 orders; A drew first in 10, B drew first in 0
date     hash 2b70e7b59b29ac8f (50 cases): 10 orders; A drew first in 0, B drew first in 10
date     DIFFERENT: what a clone draws depends on the order the clones were driven in
time     hash 03d20c1bbab40873 (50 cases): 10 orders; A drew first in 10, B drew first in 0
time     hash a14f2ed1b2b13258 (50 cases): 10 orders; A drew first in 0, B drew first in 10
time     DIFFERENT: what a clone draws depends on the order the clones were driven in
offset   hash f62536cd28aafc95 (50 cases): 10 orders; A drew first in 10, B drew first in 0
offset   hash 6e58ab924a0d5767 (50 cases): 10 orders; A drew first in 0, B drew first in 10
offset   DIFFERENT: what a clone draws depends on the order the clones were driven in
exit status: 1
```

</details>
