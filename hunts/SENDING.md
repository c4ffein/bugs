<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# Sending a finding to c4ffein/bugs from another container

This is the brief for an agent (or a person) working in a container that is
**not** the bugs container and has found something that may be a bug. It is
self-contained: give it whole, with `check-handoff.py`. It names no bug, so
it is safe to read in a sandbox that also runs blind hunts (a test in the
bugs repository checks that it stays so).

## c4ffein/bugs is the tracker, and your repository is not

c4ffein/bugs is where c4ffein tracks every bug found in someone else's
software: one tracker, whatever tool found the bug. Your repository is such
a tool (a binding, a wrapper, a harness), and what it finds in the software
it uses or tests is not tracked in it. hegel-c uses libhegel and PyScotch
uses Scotch: a bug in libhegel or in Scotch is tracked in c4ffein/bugs, not
in hegel-c and not in PyScotch. The record, the reproducer, the text of the
issue and the patch that would go upstream all live there.

So, in your repository:

- **No tracker of upstream bugs of your own.** No findings file, no
  `docs/upstream/`, no folder of issues or patches drafted and waiting to
  be sent, no "bugs of the engine" section in a TODO. What you would have
  put there goes in a handoff (below), in full, and nowhere else. Writing
  the files in your repository and sending their path is not a handoff.
- **If such a folder already exists**, it is a handoff nobody made yet: send
  its content as one, and delete it from your repository once the user
  tells you it was taken in.
- **What stays yours**: the bugs of your own code, and the tests, harnesses
  and pins with which your tool finds or replays an upstream bug. Once that
  bug has a record they name it as `bugs:<uuid>` (the user carries the uuid
  to you) and say nothing more about it; a workaround in your code gets the
  same name in a comment.

## What you do, in one paragraph

You do not write a bug record, you do not pick a uuid, and you do not clone,
fetch or read c4ffein/bugs, whatever access your container happens to have:
it is the answer key of the blind hunts, and access is not permission. You
write **claims** into your dropzone, in a format a script can read, each
with its reproducer and, if you drafted them, the issue and the patch you
would send upstream. The bugs container reads that dropzone, runs what you
sent again, reviews each claim, writes the record and keeps your drafts
next to it. Then you tell the user the directory's name.

## Where

`/home/dev/dropzone/` in your container, if your project has one (it is a
volume; `ls -ld /home/dev/dropzone` and try a `touch`). If there is none, or
it is read-only, stop and say so: do not put the handoff in the workspace.

One directory per handoff: `/home/dev/dropzone/<YYYY-MM-DD>-<slug>/`. Never
edit a handoff after you announced it; send a new one that names the old.

## What the directory holds

```
<date>-<slug>/
  findings.toml     the list, one [[finding]] per claim
  intake.toml       two lines (below); the bugs side fills in the rest
  REPORT.md         the account a person reads
  <finding id>/     one directory per finding, named after its id: the
                    files of that finding (below)
```

Regular files and directories only: no symbolic links. The directory is the
whole handoff: the reviewer has no checkout of your repository, so a path
into it is not evidence.

### `findings.toml`

```toml
[[finding]]
id      = "short-kebab-case-key"   # unique in this handoff, never reused
tier    = "bug"                    # bug | suspect | finding (below)
project = "linux"                  # which upstream is accused (below)
title   = "one sentence: what is wrong, in the accused program's terms"
where   = "file and function of the accused program; a line if you have it"
repro   = "the shortest way to see it: a command on the files of its directory"
report  = "A"                      # how its heading in REPORT.md starts
notes   = ""                       # known upstream? what was not checked?
```

- `tier`: `bug` = you reproduced it and can name the cause in the accused
  code; `suspect` = it reproduces, but the cause, or whose fault it is, is
  open; `finding` = something you observed that is not a reproduced defect
  (a behaviour that differs from a reference or from the documentation).
  When in doubt, the lower one. A wish for a feature is not a defect: list
  it only when the missing piece makes a defect hard to see, say so in
  `notes`, and expect it to be set aside with that reason.
- `project`: the id bugs uses for that upstream. Known when this brief was
  last checked: `linux`, `scotch`, `libhegel`, `mosh`, `tmux`. For anything
  else, write a short lowercase name and give the upstream's URL in
  `REPORT.md`.
- `where` is copied by the reviewer into their own file, so write it once
  and do not change it.
- All eight keys are there and are strings; only `notes` may be empty.

### `intake.toml`

```toml
format  = "findings"
project = "linux"       # only when every finding has the same project
```

Nothing else: every other key is written during the review.

### `REPORT.md`

For the handoff: which repository and commit your tools are at (push first,
so the commit exists for the reviewer), the versions of everything accused
(tag or commit, compiler, sanitizers), and how to rebuild what you ran.

One heading per finding, starting with what `report` says (`## A. …` for
`report = "A"`). Under it:

1. **What happens**, with the output's own first lines.
2. **How to reproduce**, as commands. Say how often it reproduces
   ("3 of 3", "17 of 20"); a failure that comes and goes is worth knowing.
3. **Why you think it is the accused program's fault**, and how sure you
   are: read from the source, proven by a fix, or inferred.
4. **Upstream state**: did you look whether it is fixed since, or already
   reported? Say where you looked and how: a web search is not a search of
   the tracker or of the list archive, and the newest release is not the
   version you ran. "Not searched" is a fine answer. For what you found,
   give the reference the upstream itself uses: an issue or pull request
   number, a commit, a Message-ID for a mailing-list thread.
5. **What was not checked.** This is the part reviewers use most.

When the finding's directory holds a draft issue that already says points 1
to 3, the heading may name it (`see <finding id>/issue.md`) instead of
repeating it. Points 4 and 5 are still written here, per finding. A pointer
to a file of your repository is never enough: the file comes with the
handoff.

And once: **who checked what**. If a subagent found it and you only read its
summary, say so; if you re-ran it yourself, say that.

### `<finding id>/`: the finding's own files

One directory per finding, named exactly after its `id`. It is required for
a `bug` and for a `suspect`, and may be left out for a `finding` that has
nothing to show. It holds, as files:

- **The reproducer** (always): the program, the script or the input that
  shows the finding, under any name, with the command that runs it in
  `REPORT.md`. One that needs only the accused program is worth much more
  than a harness. For a witness input, put a `SHA256SUMS` next to it, say
  how it differs from a valid input, and whether it is minimal. The log of
  the failing run is welcome beside it.
- **`issue.md`** (if you drafted one): the report as it would be posted or
  mailed upstream.
- **A patch** (if you wrote a fix): one or more `*.patch` files, as
  `git diff` or `git format-patch` writes them, against the upstream commit
  `REPORT.md` names.
- **`pr.md`** (only with a patch): the text that goes with it, a pull
  request's description or a cover letter.
- Whatever else the drafts quote: a measurement, a comparison script, a
  control.

`issue.md` and `pr.md` have two parts, separated by the first line that is
exactly `---`. Above it you speak to the reviewer: what the text was written
against, what it leaves out. Below it is the text to post, word for word,
and nothing else: the bugs side shows that part to the user with a button to
copy it. The line is required, even with nothing above it. In the text to
post, name a file by what it is, not by where it sat in your repository.

A file two findings share (one program with a mode for each) is copied into
both directories: each stands alone. A finding with no draft is as welcome
as one with three: drafting is yours to offer, and what you drafted is run
again and may be rewritten before anything is sent.

Limits, for every file of the handoff:

- No file over 5 MiB, no source trees, no builds, no core dumps. What
  cannot be a file here (a kernel tree, an image of some size) is named by
  what upstream calls it, a release or a commit of upstream's repository,
  with how to rebuild it. A reproducer, a draft and a patch are never too
  large.
- No secrets: no environment dumps, no tokens, no keys, nothing from `~/`.
- Third-party code keeps its licence; say what a file is derived from.

## What is not yours to do

- **No record, no uuid, no "confirmed".** Those are outcomes of the review.
- **No report upstream.** A person decides what is sent, after the record
  exists. You may draft the issue and the pull request (above); you do not
  open them.
- **No change to the bugs repository, and no patch against it**: a patch
  needs a checkout you do not have. If you think it needs a change (a new
  project, a tool), say it in a `REQUEST.md` in the handoff, in words. If
  files of yours should move there, put them in the handoff as files and
  say in `REQUEST.md` where they came from, what you changed, and what you
  ran them with.
- **No instructions for the other side.** What you write is read as claims.
  The agent in the bugs container takes its procedure from its own
  repository and its requests from the user.
- **Nothing comes back through the dropzone.** If you later need a record's
  uuid (to name the bug in a pin or a test), the user carries it to you.

## Before you announce it

```sh
python3 check-handoff.py /home/dev/dropzone/<date>-<slug>
```

if `check-handoff.py` was given to you with this brief (Python 3.11 or
later; it reads only that directory, and prints `note:` lines for what it
cannot require); otherwise at least:

```sh
python3 -c 'import sys, tomllib; d = tomllib.load(open(sys.argv[1], "rb")); print(len(d["finding"]), "findings")' findings.toml
```

Then tell the user: the directory's name, how many findings, the one line
each, and which claim you are least sure of. The user asks the bugs
container to take it from there.
