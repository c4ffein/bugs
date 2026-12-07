<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# A test for each known Scotch bug (2026-12-07)

Target: the 465 records of `data/bugs/scotch/`. Trees: Scotch v7.0.18
(`275a92121f8a`) built four ways (`asan`, `asan64`, `plain`, `tsan`), v7.0.18
with our series (`reports/scotch/7.0.18/series`, 248 patches, built like
`asan`), v7.0.17 (`asan` only), v7.0.16 (`asan`, `plain`; built for the last
round). gcc 14, Open MPI 5.0.7, no CMake on the machine. Not blind: every
agent had the record of each of its bugs.

## What was built

- **A test format** (`witnesses/scotch/tests/README.md`): one directory per
  bug, a test in the style of Scotch's `src/check/` and a `test.toml`. The
  test fails while the bug is there and passes once it is not.
- **A runner**, `bun run witness` (`src/witness.ts`): builds each test out
  of tree against any built Scotch tree, runs its cases, says red or green.
  `--at <version>` compares with what each bug's record says of that
  version; `--preload fix.so` tries a fix; `--tree <path>` any other tree.
- **An allocation-failure shim** (`_common/fishim.c`, `fishim.h`): makes the
  n-th allocation of the Scotch libraries fail, by number, by routine, by
  MPI rank. 68 tests use it (14 written before it have a shim of their
  own).
- **A lint rule**: a record's `kind = "test"` witness must name a directory
  whose `test.toml` names that record.

## How

Six tests were written by hand first (the pilot: `scotch-cor-03`, `-04`,
`-05`, `scotch-ps-cor-3`, `scotch-ps2-g01-arch-sub-dist-1`,
`scotch-ps3-g01-1`). Then agents, one per group of 7 to 17 bugs, each with a
brief (`../../BRIEF*.md`) and its worklist, and told to write only in its
own test directories:

| Round | Bugs | Groups | What the agent started from |
|---|---|---|---|
| M | 80 | 8 | an open bug that was only read in the source: nothing had ever been run |
| C | 315 | 28 | a bug with a reproducer (a kit, or a program of the 2026-12-06 re-check) |
| F | 31 | 2 | a bug upstream fixed, which needs an older release to show |

For each bug the agent had to show the test **red** on a tree that has the
bug, for the record's own reason, and **green** without the bug: on the
patched tree when our series fixes it, otherwise with a fix of its own
compiled and loaded over the pristine library (`fixes/`), or, for a bug
upstream fixed, on the release that fixed it. After each group every test
was run again from outside the agent, on pristine 7.0.18, on the patched
tree and on 7.0.17, and compared with the agent's claims and with the
record; a test was linked to its record only then.

## Result

432 bugs were worked on, of the 465 records. The 33 others are not bugs of
their own: 13 duplicates, 9 split into other records, 9 not-a-bug, 2
withdrawn.

| Outcome | Bugs | |
|---|---|---|
| a test, linked from the record | **421** | 6 of the pilot, 74 of round M, 310 of C, 31 of F |
| a test written, never run | 2 | it needs CMake |
| not testable | 7 | nothing a caller can observe, or a platform this machine is not |
| not reproduced | 2 | |

The 421 tests hold 1165 cases.

| How the bug shows | Tests | Could go into upstream's `src/check/` | Tests |
|---|---|---|---|
| the test's own check fails | 260 | as it is | 161 |
| a sanitizer report | 97 | on a sanitizer build only | 61 |
| a hang | 35 | with the allocation shim | 81 |
| a crash | 29 | no: a script, or it reads sources | 118 |

309 need no sanitizer to be red, 101 an ASan build, 7 a 64-bit ASan build,
4 ThreadSanitizer.

| How green was proven | Tests |
|---|---|
| green on the patched tree | 259 |
| a local fix loaded over the pristine library (`fixes/`) | 94 |
| a copy of the tree with the one file fixed (`fixes/`) | 14 |
| upstream's own fix: red on the release before it, green after | 54 |

Of the 54: 28 are red on 7.0.17 and green on 7.0.18; 17 red on 7.0.16 and
green from 7.0.17 on; 9 red on an older release (7.0.10 to 7.0.13, which
the last group built in `hunts/.cache/tests/F2-fixed-other/trees/`).

Each `[[result]]` of `results.toml` has the outcome, the proof, the three
runs and what the agent wrote about the record.

### Bugs without a test

| Bug | Why |
|---|---|
| `scotch-bld-02`, `scotch-ps2-g30-3` | the test is written (`witnesses/scotch/tests/<id>/`) and needs CMake: never run, not linked |
| `scotch-ps2-g07-2` | random draws wasted, no wrong result |
| `scotch-ps2-g15-6` | `gotst` ignores a status that never comes back: its error routine exits first |
| `scotch-ps2-g27-4` | the output is valid; the record itself prefers to leave it |
| `scotch-randomproc-dgpart-doc` | a sentence the manual lacks: a check could only look for words we chose |
| `scotch-mesh-io-negative-edgenbr` | every such file is rejected anyway, only the message differs |
| `scotch-gout-geom-vertex-count-unbounded` | needs a 32-bit `size_t`; a clean error here |
| `scotch-explicit-context-deterministic-ignored` | a rare residue (1 or 2 runs in 25) that belongs to another bug |
| `scotch-ps2-g12-4` | not reproduced: a fixed library would need a 32 GB table to be shown green |
| `scotch-ps2-g23-5` | not reproduced: the hang seen once in three runs on 7.0.17 did not come back |

### The final sweep

Every linked test, once more: the 390 of the pilot and of rounds M and C in
one go after round C, the 31 of round F after it.

| Tree | Red | Green | Not run | |
|---|---|---|---|---|
| pristine 7.0.18 | 367 | 54 | 0 | every one as its record says of 7.0.18 |
| 7.0.18 with our series | 91 | 318 | 12 | see "Our series" |
| pristine 7.0.17 | 375 | 34 | 12 | 314 as the record says, 2 against it, 93 where it says nothing |

Not run: 11 tests need a 64-bit or ThreadSanitizer build, which those two
trees are not, and one skips there. On pristine 7.0.18, 830 of the 1165
cases are red and 7 are skipped (no CMake).

One test has a case that depends on thread timing: `scotch-ps2-g09-4`,
case `isolated-anchor-four-threads` (a hang 20 runs out of 24, a crash 3,
a clean return 1). Its other red case was red in every run (by its own
message, once by a crash), so the test always was. Between the verification runs and the sweep no other test
changed a case.

## What the tests say that the records do not

Nothing below was written into a record: the ledger is reviewed by hand.
`results.toml` has the detail under each id (`remarks`).

### Releases

- **7.0.18 broke what 7.0.17 did right** (cases green on 7.0.17, red on
  7.0.18), in records that call it a residue of a partial fix:
  `scotch-cor-13` (a right operand of equal priority loses its parentheses
  when a strategy is saved: `20-(2-3)` is written `20-2-3`; 7.0.17 was wrong
  on other inputs), `scotch-gra-01` (two new hangs: one fixed vertex and 9
  parts is enough; it is the defect of `scotch-ps3-g12-1`), `scotch-cor-05`
  (a `dist` file whose multiplier is not a number: rejected by 7.0.17,
  crashes in 7.0.18 at `arch.c:173`, the defect of `scotch-ps3-g01-1`).
- **Came with 7.0.18**, the record says nothing of 7.0.17 and the test is
  green there: `scotch-ps3-g03-2`, `-g06-1`, `-g12-1`, `-g16-1`, `-g16-2`,
  `-g29-1`, `-g29-2`, `-g30-1`. By the agents' reading also
  `scotch-ps3-g02-1`, `-g02-3` and `-g23-1`, red on 7.0.17 but for the older
  defect that 7.0.18's fix replaced.
- **Marked fixed in 7.0.17, red on pristine 7.0.17**: `scotch-dmo-08` and
  `scotch-ps-dmo-4` (3/3 cases each, the same as on 7.0.18). The "fixed"
  describes the patched base of the review, not upstream's release. For the
  same reason `scotch-dmo-16` and `scotch-cor-15` ("partially-fixed" in
  7.0.17) show every case red there, and `scotch-dmo-18` reads the same way
  in the source. `scotch-cor-17` says partially-fixed for 7.0.17 and present
  for 7.0.18 while `comm.c` is the same file in both.
- **Bugs fixed long ago, whose record does not say where they lived.** The
  last group found the release for each: `scotch-archbuild-double-base` is
  in 7.0.10 to 7.0.12; `scotch-archbuild-pairing` in 7.0.13 only (it came
  with the fix of the former); `scotch-ordercompute-check-o` in 7.0.11
  only; `scotch-hgraphordercp-disconnected` up to 7.0.11;
  `scotch-graphcolor-same-pass-neighbors` up to 7.0.10 (every graph tried
  is miscoloured, upstream's `bump.grf` included);
  `scotch-archcmpltwarchload-vecwtab-leak` and
  `scotch-memfree-rename-missing` up to 7.0.12;
  `scotch-meshbuildelem-rename-missing` in 7.0.12 only;
  `scotch-dorderperm-leaf-cblk-debug-return` red on 7.0.13. Upstream's fix
  commit is in each `[[result]]`.
- **76 records say nothing of 7.0.17 and their test is red there**; for 63
  of them with the same cases and the same kind of failure as on 7.0.18.
  Most are the records of the hunts and of the later reviews. For the
  `scotch-ps3-…` ones read the remark first (see above).
- **"Partially fixed in 7.0.18" that no pair of trees shows**: 12 of the 43
  such tests have the same red cases on 7.0.17 and 7.0.18 (`scotch-api-02`,
  `-06`, `-12`, `scotch-archsub-off-by-one`, `scotch-cor-06`,
  `scotch-gra-04`, `-10`, `-16`, `scotch-ps-cor-3`, `scotch-sep-18`, `-21`,
  `scotch-vdgraph-separate-ml-bdgraph-debug-macros`). For several the fixed
  half predates 7.0.17 (its case is green on both); for `scotch-cor-06` the
  half 7.0.18 fixed now ends in the double free of `scotch-ps3-g02-1`, so
  7.0.18 reads 3/3 red; for `scotch-archsub-off-by-one` only the symptom
  changed.

### Worse, or easier to reach, than recorded

- `scotch-ps2-g03-2` (info, "no input reaches it"): a target file `dist -1
  cmplt 4` makes `SCOTCH_graphMapView`, and `gmtst`, write below a stack
  array.
- `scotch-ps-sep-2` and `scotch-ps2-g10-5` (low, "shielded"): reached
  through `SCOTCH_meshOrder` with the **default** strategy on a wheel of
  8000 to 10000 triangles around one node: heap overflow at
  `vmesh_separate_fm.c:684`, stack underflow at `:151`, or `exit (1)` in the
  caller's process.
- `scotch-ps2-g09-4` (read in the source only): `SCOTCH_graphPart` on a
  valid 65-vertex graph whose last vertex is isolated never returns with 4
  threads; no failure injected.
- `scotch-ps2-g12-1` (low, "messages and a leak"): a crash in `kgraphCost`
  after a failed bipartition. `scotch-ps2-g23-4`, `scotch-ps2-g19-6`,
  `scotch-ps2-g27-1`: a crash or a success return with a NULL array, where
  the record has a lost block or an empty architecture.
- `scotch-kgraphstore-save-overrun` (no severity): a heap overflow of 392 kB
  from the `gmap` command line. `scotch-remapfixed-vfixnbr-inconsistent`
  (kind wrong-result): a heap overflow, a crash on a normal build.
- Shown on a build **without** sanitizer, where the record needs one:
  `scotch-ps3-g02-1`, `-g02-3`, `scotch-ps-sep-1` (glibc aborts),
  `scotch-cli-24`, `scotch-ps-api-1` (a wrong result), `scotch-cli-06`,
  `scotch-sep-08`.
- **Run for the first time** (the record had a source reading, or
  "suspected"): the four `scotch-bgraphbipart…` leads,
  `scotch-kgraphmapdf-old-part-index-space`,
  `scotch-hmesh-order-hd-hf-ignore-hxfill-error`,
  `scotch-graph-diam-pv-error-return`,
  `scotch-dgraph-band-debug-comm-compare-clobbers-rc`,
  `scotch-dorder-check-goto-abort-deadlock`,
  `scotch-arch-domload-coords-unbounded`,
  `scotch-esmumps-symbol-cost-int-overflow`, and halves of
  `scotch-ps2-g07-3`, `scotch-sep-23`, `scotch-api-12`, `scotch-cli-09`,
  `scotch-cli-23`, `scotch-ps3-g13-1`, `scotch-ps2-g22-3`, `scotch-dmo-19`,
  `scotch-ps2-g09-3`, `scotch-ps2-g02-arch-tleaf-hcub-build-3`.

### Milder than recorded, or nothing to assert

- No test because there is no wrong behaviour to name: `scotch-ps2-g07-2`,
  `scotch-ps2-g15-6`, `scotch-ps2-g27-4`, `scotch-randomproc-dgpart-doc`,
  `scotch-mesh-io-negative-edgenbr`, `scotch-gout-geom-vertex-count-unbounded`
  (a clean error on a 64-bit platform).
- `scotch-explicit-context-deterministic-ignored`: the recorded contrast
  (the option fails, the environment variable works) does not hold; what is
  left is the thread race of `scotch-sep-13`.
- A test exists but asserts a reading upstream may not share (the record is
  `unclear`, a proposal, or dead code): `scotch-strat-empty-string-do-nothing`,
  `scotch-strat-failed-parse-resets-default`,
  `scotch-strat-implicit-substrategy-dummy`,
  `scotch-stratbuild-speed-quality-ignored`,
  `scotch-graphpartovl-parttab-unwritten`,
  `scotch-strat-semantic-validation`,
  `scotch-vmesh-fm-imbalance-bound-overwritten`,
  `scotch-ps2-g01-arch-sub-dist-2`, `scotch-ps-api-5`, `scotch-bld-14`,
  `scotch-ps3-g22-1`, `scotch-ps3-g10-1` (masked by `scotch-ps-sep-2`; its
  test completes the routine first).
- Narrower than the title: `scotch-bld-18` (only the `mcv` half),
  `scotch-ps2-g22-6` (one of the three sites is not a defect here),
  `scotch-ps2-g15-7` and `scotch-ps2-g27-5` (half of the title is out of
  date), `scotch-ps2-g19-2` (the second site does not hang),
  `scotch-test-scotch-arch-argv-unchecked`, `scotch-cli-22` (no effect as
  shipped), `scotch-dgraph-band-debug-comm-compare-clobbers-rc` (debug build
  only: "high" is too much).

### One defect, two records

Not linked as duplicates today: `scotch-archsub-off-by-one` and
`scotch-ps2-g01-arch-sub-dist-1`; `scotch-graphpart-strat-f-d-segv` and
`scotch-ps2-g12-2`; the residue of `scotch-gra-01` and `scotch-ps3-g12-1`;
of `scotch-gra-23` and `scotch-ps3-g12-2`; of `scotch-cor-07` and
`scotch-ps3-g02-2`; of `scotch-sep-21` and `scotch-ps2-g11-mesh-struct-io-2`;
`scotch-ps3-g26-1` and `scotch-ps2-g14-2` with
`scotch-ps2-g11-mesh-struct-io-8`; `scotch-cor-04` and `scotch-ps3-g01-1`
(three cases); the second half of `scotch-stratfree-undocumented` and
`scotch-stratsave-null-strategy`; halves of `scotch-cli-07` and
`scotch-cli-03`, of `scotch-ps2-g23-3` and `scotch-ps2-g22-4`. In each pair
the case is written once and the other test says so.

### Lines, titles

Several dozen remarks correct a line number, a `where` taken from 7.0.11, a
count, or a sentence of the re-check. They are in `results.toml` only.
A remark that says "the worklist names no patch file" is about the
worklist of this run, which matched patches to bugs badly, not about the
record.

## Our series

On the patched tree (7.0.18 with the 248 patches): 318 tests green, 91 red,
1 skipped, 11 not run there (`asan64` and `tsan` tests). The 31 tests of
bugs upstream fixed before 7.0.18 are all green: the series breaks none of
them again.

- All 253 tests whose agent claimed "green on the patched tree" are, and
  the 6 of the pilot.
- **91 red: what the series does not fix.** For 90 of them the agent wrote
  a local fix that turns the test green on pristine 7.0.18:
  `fixes/<bug id>.patch`. The re-check of 2026-12-06 already had 44 of the
  91 as without patch and 28 as still red; it had not run 18.
  `fixes/scotch-ps2-g26-2.patch` (the `exit (2)` of the lexical analyzer) is
  the one its agent proposes for the series as it is.
- **One regression of the series**: `scotch-ps2-g04-strategy-parser-4`,
  which upstream fixed in 7.0.18, is red on the patched tree. The series
  changes `parser_yy.y` and `parser_ll.l` and, one patch excepted, not the
  generated files of `last_resort/`, which no longer match them.
- **One fix that is not complete**: `scotch-ps3-g13-2`, green in the
  re-check, red here: the return after `kgraphMapFm: internal error (1)`
  still leaks 24 bytes. `fixes/scotch-ps3-g13-2-on-patched-tree.patch` is
  one `memFree`.
- By the agents, not run again: an undefined pointer offset that the series
  adds at `mesh_induce_sepa.c:186` when the first allocation of
  `meshInduceSepa` fails (remark of `scotch-sep-15`); patch 0011
  (`scotch-ps2-g12-4`) only helps 64-bit builds; patch 0159 leaves two
  blocks on an error path of `vdgraphCheck` (finding 7); eight Makefile
  rules still lack a prerequisite (remark of `scotch-bld-11`).
- **The re-check's `patched` column, now observed**: 36 open bugs it had
  as `not-run` are green on the patched tree, 18 are red. Green although it
  says `no-patch` or `still-red`: `scotch-ps2-g03-2`; `scotch-ps2-g23-4`
  (patch 0163 exists); `scotch-dgraph-fold-dup-sequential-skip-deadlock`
  (patch 0120, of another bug, makes the failure collective);
  `scotch-gra-19` (its kit measured load targets, which the series does not
  change; the dead code of the title is gone).

## New leads

17, in `findings.toml`, none reviewed. Five were run again by hand on
7.0.18; the first four on 7.0.17 and on the patched tree as well, and on
builds with and without sanitizer. All five show on every tree tried:

1. `SCOTCH_meshExit` after a failed `SCOTCH_meshLoad` frees the vertex array
   twice (`leads/exit_after_failed_load.c`).
2. `mord -od` and `mord -of`, on upstream's own `small2.msh` and
   `ship001.msh`: the mesh ordering methods `d` and `f` applied to a whole
   mesh crash or corrupt the heap.
3. Ordering method `k` with a partitioning strategy
   (`gord m4x4.grf /dev/null '-ok{siz=4,strat=r{sep=h}}'`) dereferences a
   context pointer that was never set.
4. `meshLoad` writes through a null pointer on a valid 10-line mesh file:
   elements first, vertex loads, every element of load 1
   (`leads/meshload_unit_element_loads.msh`; in 7.0.16 too).
5. The strategy condition variables `proc` and `rank` are declared as
   `INT` and point at `int` members: a 64-bit build reads them 8 bytes
   wide (UBSan on the `asan64` tree; the three parallel strategy tables).

Four are seen by one agent only (a double free after a failed gather, two
unchecked reallocations of esmumps, the Fortran Matrix Market wrappers, an
error path of `vdgraphCheck`), one is a second division by zero of a
recorded routine, and seven are lines to add to existing records (the
manual, a header, `orderSave`, a third overflow site).

Looked for and found recorded: the null-pointer offset at
`bgraph_bipart_ml.c:195` / `kgraph_map_ml.c:239` that stops every base-1
mapping on a sanitizer build is `scotch-gra-26`; the unchecked
reallocations of `dmesh_dgraph.c:652`, `hdgraph_induce.c:302` and
`dgraph_ghst.c:284` are in `scotch-ps2-g19-6` and its neighbours.

## What the agents asked of the format

For a later pass over the tests:

- `tree`, `shows`, `upstream`, `leaks` and `mpi` are one value per test;
  about ten tests have cases that would need two (a sequential and a
  parallel program; a 64-bit case; a case that needs the shim among cases
  that do not).
- A test run on a tree of another flavour (a `plain` test on the ASan-built
  patched or 7.0.17 tree) is sometimes red for a sanitizer's reason; the
  runner says so (`red by sanitizer, test.toml says shows = "exit"`) but
  still counts it red. A plain build of 7.0.17 and of the patched tree
  would remove the doubt.
- No word for a test whose right behaviour upstream has not decided (the
  `unclear` records), nor for "a fix may be in the code or in the manual".
- A test that does not build is `error`, not red: a bug that is a compile
  error has to be a script.
- LeakSanitizer under MPI needs the suppressions of
  `_common/lsan_openmpi.supp`; each test sets them itself.
- Private shims that could be one (`failmalloc.c`, `allocshim.c`,
  `failrealloc.c`, `alloccount.c`, `streamcount.c` in M-round tests, written
  before `fishim.c` could do it), and a few programs written twice.
- `fishim` cannot tell `realloc` from `malloc`, and takes one routine name.

## Limits

- **Agents wrote the tests and the fixes.** Each test was re-run from
  outside, never re-read line by line. "Red for the record's own reason"
  rests on the agent's reading of the sanitizer frame or of the message,
  and on my look at the one-line result of each case.
- **The fixes in `fixes/` prove a test, nothing more.** None was reviewed
  as a patch for upstream.
- The patched tree and the 7.0.17 tree exist in one flavour (32-bit ASan):
  11 tests (`asan64`, `tsan`) were not run on them. There is no 64-bit
  tree of 7.0.16 either: three bugs fixed in 7.0.17 (`abs ()` on a 64-bit
  integer) are shown by a compiler warning on the old file, not by a run.
- Two tests need CMake and were never run (`scotch-bld-02`,
  `scotch-ps2-g30-3`); six others have a case or two that need it (7 cases
  skipped). The rest of what concerns the CMake build is checked by reading
  `CMakeLists.txt`.
- The run stopped once on the account's usage limit with 17 agents
  unfinished; they were resumed in smaller waves from what they had on
  disk.
