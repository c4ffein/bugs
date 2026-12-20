<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein
     Part of hegel-c — see hegel/LICENSE for terms. -->

Draft issue for hegeldev/hegel, component `libhegel`. Status: **draft, not posted.**
Written 2026-12-14 against libhegel 0.53.5 (tag `libhegel/0.53.5`, 68729ba2a).
Re-run 2026-12-20 on libhegel 0.53.8 (tag `libhegel/0.53.8`, d5c3c7388): the text below is brought up to that
version (version line, output, source line numbers, counts). The same day: what upstream's design document and
history say of the rate (under Cause), and the fix the text announces (under Expected).
The reproducer is the kit `witnesses/libhegel/libhegel-clone-draw-order` (`repro.c`); since 2026-12-20 it tries
every order of the six draws, not three. A fix was drafted the same day: `pr.md` and `fix.patch` next to this file.
Everything below the line is the text to post.

---

# Clones: what a date, time or offset draw returns depends on which clone drew first

**Version:** libhegel 0.53.8 (tag `libhegel/0.53.8`, d5c3c7388), linux/amd64, built from source.

## Summary

`hegel.h` says of `hegel_test_case_clone`:

> The clone shares the test case's outcome and budgets but generates from its own choice sequence, so a clone and its source can be driven concurrently from different threads while staying deterministic under replay.

For integer draws that holds: with one seed, two clones of a test case draw the same values whatever the order their draws are made in. For date, time and offset draws it does not: the values of both clones change with which clone makes the first such draw of the test case. With threads that order is the scheduler's, so a seed no longer fixes what a generation-phase test case draws.

The reproducer uses one thread and no concurrency. Per kind of draw: one seed, 50 test cases, two clones A and B of each test case, three draws each, in every order the six draws can be made in (20, from AAABBB to BBBAAA), and a hash of every (clone, draw number, value):

| Kind | the 10 orders in which A draws first | the 10 orders in which B draws first |
|---|---|---|
| `hegel_generate_integer` | `fdc177eb28967be8` | `fdc177eb28967be8` |
| `hegel_generate_date` | `1f7f1be2c16d3f76` | `2b70e7b59b29ac8f` |
| `hegel_generate_time` | `03d20c1bbab40873` | `a14f2ed1b2b13258` |
| `hegel_generate_offset` | `f62536cd28aafc95` | `6e58ab924a0d5767` |

Nothing else about the order matters: the orders in which A makes the first draw all agree, and so do those in which B does. Seeds 0 to 29 give the same picture (one hash for integers, two for each of the other kinds, split the same way), and so do three clones of two draws each (`-DCLONES=3 -DDRAWS=2`, 90 orders, ten seeds): one hash for integers, three for each of the other kinds, one per clone that drew first.

Through our C binding, with real threads, the same was seen for datetime, timestamp, duration and zoned datetime draws (ten different value sets in ten runs of one seed with two or more workers; one value set with a single worker), and not for integers or time zone names. Those were not reduced to raw libhegel.

What stayed stable in our runs: a failure's shrunk values and its reproduce blob. What varied: the values of generation-phase test cases, and with them which failures a seed finds and the path a shrink takes.

## Cause

`NativeTestCase::datetime_parameters` in `libhegel/src/native/core/state.rs` (line 2425):

```rust
    /// This test case's [`DatetimeGenerationParameters`]: drawn from this
    /// stream's RNG the first time any stream of the family asks, [...]
    pub(crate) fn datetime_parameters(
        &mut self,
    ) -> Result<DatetimeGenerationParameters, EngineError> {
        if let Some(params) = self.family.datetime_parameters.get() {
            return Ok(*params);
        }
        let Some(rng) = self.rng.as_mut() else {
            return Ok(DatetimeGenerationParameters::default());
        };
        let params = DatetimeGenerationParameters::draw(rng)?;
        Ok(*self
            .family
            .datetime_parameters
            .get_or_init(|| Box::new(params)))
    }
```

The parameters belong to the family, but they are drawn from the RNG of whichever stream asks first (`draw_targeted` in `draws/special.rs` asks on every draw that has a target in its bounds). So both the parameters themselves and the position of that stream's RNG afterwards depend on which stream got there first, and every later value of every stream follows.

Integer draws do not have this because their parameters, and the float ones, are drawn when the test case is created, before any clone exists (`GenerationParameters::draw`). The targeting rate is meant to be a parameter of the same kind: `libhegel/docs/datetime.md` (§10, Q4) asks whether it should be a fixed 5% or "a generation parameter drawn per test case like the integer category weights", and decides for the parameter. It is the only one of the three drawn on first use (§6.2, step 3: "the first time a zoned draw needs it"). Commit 2a801c750 made two streams that ask at the same moment keep one value; which stream draws it was left as it was.

## Expected

The values a clone draws are a function of the seed and of that clone's own draws, as for integers. For instance: draw the family's datetime parameters when the family is created (or from the root stream's RNG, or from an RNG derived from the seed for this purpose alone), so that no stream's sequence depends on which stream asked first.

A pull request follows that does the first of these the way the integer and float weights are done: the rate becomes a third field of `GenerationParameters`, drawn by `GenerationParameters::draw`. With it each kind has one hash in all 20 orders, on seeds 0 to 29 and with three clones. It takes two more Gamma samples before a test case's first draw, whether or not the test draws a date, and so changes what every seed generates, once.

## Reproducer

Only `libhegel/include/hegel.h` and the static library are needed.

<!-- /ignore upstream draft: libhegel code, not hegel-c; the file is next to this one -->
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

Commands, from the repository root:

```sh
cargo build --release -p hegeltest-c
cc -Wall -Wextra -o repro repro.c -Ilibhegel/include \
   target/release/libhegel_c.a -lpthread -ldl -lm -lrt
./repro; echo "exit status: $?"
```

Output on d5c3c7388:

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

For three clones of two draws each (90 orders), add `-DCLONES=3 -DDRAWS=2` to the `cc` line.
