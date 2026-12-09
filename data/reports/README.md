<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# data/reports — the fixes and audits behind the Scotch findings, per version

What PyScotch produced for each Scotch release it reviewed (its
`upstream/reports/<version>/`), kept as imported. These are not reports to
read: they are the patches the bug records cite, and the material a report
was generated from.

`scotch/<version>/`, for 7.0.17 and 7.0.18:

| | |
|---|---|
| `patches/<group>/` | our fixes against that release, numbered within each of the 30 groups. A record cites them as `patch_files` |
| `series/` | the same fixes as one series, numbered in the order they apply on the release tag (`order.txt`: the order of the groups). For 7.0.18 its 248 patches are all in `patches/`, which has one more; for 7.0.17, 234 of 240 are. `bun run trees` builds the patched 7.0.18 tree from it |
| `alt/<group>/` | the other fix options of a finding, as diffs that are in no series. A record cites them as `fix_options[].diff_file` |
| `groups/<group>/` | the audit of each group as it was left: `SUMMARY.md`, `audit.json`, `extra.json` |
| `meta.json` | the review the round started from, the previous version, the highlights of the report |
| `qa.json` | how the series was checked: the builds and the test suites, pristine and patched |
| `blocking.json` | why PyScotch skips that release |
| `upstream_fixes.json` | 7.0.18 only: every upstream commit since 7.0.17, the findings it targets and our verdict on it |

The findings themselves are not here. Each bug record holds its entry
under `[imported."pyscotch-<version>-review"]` or `-new`, and the two
`findings.json` are kept once, as snapshots:
`data/sources/snapshots/c4ffein/pyscotch/upstream/reports/<version>/findings.json`.

A record cites a file by its path under the version directory
(`patches/G04-strategy-parser/0005-….patch`), and the `[imported]` blocks
that hold these paths are frozen (`bun run verify`): a file here is never
renamed. The directory itself was `reports/` at the top of the repository
until 2026-12-08.

`bun run site` shows the `patches/` a record cites. No view shows the fix
options, `alt/`, `groups/` or the per-version files yet; the report that
did (PyScotch's `gen_upstream_report.py`, templates in
`upstream/report-templates/`) is not ported (`PLAN.md`, phase 3).
