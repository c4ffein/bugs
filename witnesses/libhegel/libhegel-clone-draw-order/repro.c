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
