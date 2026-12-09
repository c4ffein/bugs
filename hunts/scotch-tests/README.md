<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# scotch-tests — a test for each known Scotch bug

Not a hunt for new bugs: the writing of the test witnesses of
`witnesses/scotch/tests/` (one test per recorded bug, red while the bug is
there, green once it is not; format and rules in that directory's
`README.md`, runner `bun run witness`). It is here because of what it met on
the way: defects no record holds, which go through intake like any hunt's.

Not blind: every agent worked from a checkout of this repository, with the
record of each bug in hand.

The briefs and what the run wrote (`runs/2026-12-07/`) say `reports/scotch/…`:
that directory is `data/reports/scotch/…` since 2026-12-08.

| File | |
|---|---|
| `BRIEF.md` | what an agent got to write the test of a bug that was only read in the source (80 bugs, 8 groups `M1`…`M8`) |
| `BRIEF-CONVERT.md` | what an agent got to turn an existing reproducer into a test (315 bugs, 28 groups `C01`…`C28`) |
| `BRIEF-FIXED.md` | what an agent got to write the regression test of a bug upstream had fixed (31 bugs, 2 groups `F1`, `F2`) |
| `runs/2026-12-07/REPORT.md` | the account of the run |
| `runs/2026-12-07/results.toml` | one `[[result]]` per bug: outcome, how green was proven, what the three trees say, and the agent's remarks on the record |
| `runs/2026-12-07/findings.toml`, `intake.toml` | the new leads, for `bun run intake` |
| `runs/2026-12-07/fixes/<bug id>.patch` | the local fix a test was seen green with, when our series has none for the bug or does not finish it. As the agents left them: each made its test green, none was reviewed |
| `runs/2026-12-07/leads/` | reproducers of the findings |

The trees the run used are in `hunts/.cache/` (`infra18/`: v7.0.18 built as
`asan`, `asan64`, `plain`, `tsan`, and `patched`, 7.0.18 with
`data/reports/scotch/7.0.18/series`; `infra17/asan`: v7.0.17; `infra16/asan`
and `plain`: v7.0.16; v7.0.10 to v7.0.13, one flavour each, under
`tests/F2-fixed-other/trees/`). All are read-only on purpose
(`chmod -R u+w` undoes it): a test must never write in a tree. Each group's
working files (`result.json`, built fixes, scratch programs) are in
`hunts/.cache/tests/<group>/`.

`hunts/.cache/` is not committed, and need not be kept:
`bun run trees hunts/.cache` (`src/trees.ts`) builds every one of these trees
again (the four old ones under `old/`), from an upstream checkout and the
series of `data/reports/`, and the tests need nothing else from it. What the
groups' working files held is in `runs/2026-12-07/`; a local fix is there as
a patch, to be compiled again as `BRIEF-CONVERT.md` says before `--preload`
can take it. Both were tried once, on 2026-12-07, with the shell script that
`src/trees.ts` replaced the next day (same steps, the same `Makefile.inc`
byte for byte): on trees built by the script every test gave what
`results.toml` records, and each of the 108 local fixes, built again from its
patch, turned its test green.

```sh
bun run witness --trees hunts/.cache/infra18 --at 7.0.18             # every test against the records
bun run witness --tree hunts/.cache/infra18/patched --expect green   # what the series leaves red
bun run witness --tree hunts/.cache/infra17/asan --at 7.0.17
bun run intake scotch-tests/runs/2026-12-07 --pending
```
