<!-- SPDX-License-Identifier: MIT
     Copyright (c) 2026 c4ffein -->

Draft pull request for hegeldev/hegel, component `libhegel`. Status: **draft, not posted.**
Written 2026-12-20 against `main` at d780e9fd9 (libhegel 0.53.8; its `libhegel/` tree is that of tag `libhegel/0.53.8`).
The change is `fix.patch` next to this file (`git apply` it on that commit).
Everything below the line is the text to post.

---

# Draw the targeting rate of date and time draws with the other generation parameters

Fixes the issue "Clones: what a date, time or offset draw returns depends on which clone drew first".

Base: `main` at d780e9fd9 (libhegel 0.53.8). libhegel only; the frontends are untouched.

## The problem

A test case has three swarm parameters: the category weights of integer draws, those of float draws, and the rate at which date and time draws target their interesting values (`DatetimeGenerationParameters`). The first two are drawn when the test case is created, before any clone exists. The third was drawn on first use, from the RNG of whichever stream of the family made the first draw that needed it (`NativeTestCase::datetime_parameters`).

So the rate, and the position of that one stream's RNG afterwards, depended on which clone drew first, and every later value of every clone followed. Driven from one thread, two clones give two different sets of values according to which of them makes the first date, time or offset draw; driven from threads, the scheduler decides, and a seed no longer fixes the test cases a run generates. Integer draws are not affected.

## What changes

`libhegel/src/native/core/state.rs`:

- `GenerationParameters` gains a third field, `datetime`, drawn by `GenerationParameters::draw` after the integer and float weights. Everything that draws the parameters (the exploration loop, `with_random`, `redraw_generation_parameters`) gets it without a change of its own.
- `NativeTestCase::datetime_parameters` reads the family's value through `generation_parameters()`, as every other read of the swarm parameters does. It no longer draws, so it no longer returns a `Result`; its three callers in `draws/special.rs` and `draws/zoned.rs` lose a `?`.
- `FamilyCore::datetime_parameters`, the `OnceBox` that kept the first stream's draw, is removed.

`libhegel/docs/datetime.md` (§6.2, step 3) and the module documentation say when the rate is drawn. `libhegel/RELEASE/clone-datetime-parameters.md` is the release note (`RELEASE_TYPE: patch`, as 0.53.4 was for a change of what seeds generate).

## What it changes for a user

- **Every seed generates other test cases, once.** `GenerationParameters::draw` takes two more Gamma samples (next to the 21 of the integer and float weights) before a test case's first draw, so every stream starts two samples later, in tests without a date or time draw too. That is the cost of doing it the way the other two parameters are done. Database entries and reproduce blobs replay as before: the parameters are not part of the choice sequence, and the `targeted` node is still recorded under the fixed `TARGETED_PROBABILITY`.
- **The rate follows the other weights in a state machine.** `rerandomize` (`core/state_machine.rs`) redraws the generation parameters at the start of a round; the targeting rate is now redrawn with them, where it used to stay as first drawn for the whole test case. Say so if it should be kept apart.
- **Cost.** Timed in a release build over a million draws: `GenerationParameters::draw` takes about 4.7 µs for the integer and float weights, and the rate adds about 0.26 µs to it. A test case that already drew a date paid that on first use; one that did not now pays it too. In a state machine it is paid again at each re-randomization, which a round does with probability 1/50 (`P_RERANDOMIZE`).
- **The distribution of the rate is the same** (`DatetimeGenerationParameters::draw` is unchanged), and so are the distributions of what is drawn: see the numbers under "Tests that depended on the seeds".

## Result on the issue's reproducer

Two clones of each of 50 test cases, three draws each, in the 20 orders the six draws can be made in; number of distinct hashes of what the clones drew:

| kind | `main` | with this patch |
|---|---|---|
| `hegel_generate_integer` | 1 | 1 |
| `hegel_generate_date` | 2 (by which clone drew first) | 1 |
| `hegel_generate_time` | 2 | 1 |
| `hegel_generate_offset` | 2 | 1 |

The same on seeds 0 to 29, and with three clones of two draws each (90 orders, seeds 4242 and 0 to 8: three hashes on `main`, one with the patch).

## Tests

New, in `libhegel/tests/embedded/native/draws/scalar_tests.rs`: `clones_draw_the_same_offsets_whichever_draws_first`. Two clones of one test case draw 50 offsets each, one clone after the other, in both orders; the values must be the same. It fails on `main`.

In `libhegel/tests/embedded/native/state_tests.rs`: `datetime_parameters_are_drawn_once_per_family_on_first_use` becomes `datetime_parameters_are_drawn_once_per_family_with_the_other_parameters` (the rate is not the default, is what `generation_parameters()` holds, is what a clone reads, differs with the seed, and is the default on a replay), and the literal `GenerationParameters` of the defaults test has its third field.

### Tests that depended on the seeds

Three tests failed with the change because of what their fixed seeds happen to generate. For each I measured the same thing on `main` and with the patch before touching it:

- `native::draws::zoned::tests::instant_bounds_hold_through_the_wall_clock_window` wants a unique, a gap and a fold wall time among seeds 0 to 1999. Over 2,000,000 seeds, gaps are 4,661 and folds 3,420 on `main`, 4,678 and 3,452 with the patch: about 3.4 folds expected in 2,000 seeds, so about one set of 2,000 seeds in thirty has none. Seeds 0 to 1999 gave 5 gaps and 5 folds on `main`, 3 and 0 with the patch. The test now runs 4,000 seeds (6 gaps and 5 folds with the patch).
- `native::lark::generate::tests::a_repetition_of_elements_that_cannot_grow_fills_its_budget` asserts a median length above 3,000 over seeds 0 to 199. Over 100,000 seeds cut in 500 windows of 200, the window medians go from 1,617 to 3,947 on `main` (middle 2,743) and from 1,508 to 3,796 with the patch (middle 2,727): on `main` too, about three windows in four have a median of 3,000 or less, and seeds 0 to 199 were one of the others (3,300; 2,700 with the patch). The bound is now 1,000. The same test's bound on the 90th percentile (above 7,000) holds on these seeds with the patch (7,163) and I left it, but it sits on the distribution's own 90th percentile (about 7,110), so about a third of the windows are under it, on `main` as well.
- `native::test_runner::tests::one_reported_failure_shrinks_a_smaller_failure_found_while_shrinking` needs the first failure of a derandomized run to be the large one. Of 22 keys tried, 13 give the large one first on `main` and 7 with the patch; the key `"k"` is one of the 13 and not one of the 7. The test's key is now `"smaller-failure"`, which gives the large one first on both (3,805 on `main`, 3,602 with the patch).

### What was run

On the patched tree, Linux x86-64, rustc 1.99.0:

| command | result |
|---|---|
| `cargo fmt --all --check` | clean |
| `cargo clippy -p hegeltest-c --all-features --all-targets -- -D warnings` | clean |
| `scripts/check-nocov-style.py`, `check-test-modules.py`, `check-internal-asserts.py` | exit 0 |
| `cargo test -p hegeltest-c` | 3,125 passed, 0 failed, 5 ignored (`main`: 3,124 passed) |
| the new test alone on `main` | fails |
| `cargo test -p hegeltest -p hegeltest-macros` | 2,474 passed, 0 failed, 94 ignored |

Not run: the tests of the frontends other than Rust, `just check-coverage`, and `just check` as a whole. The patch adds no branch (it removes one), so I expect no line to lose coverage, but I did not measure it.
