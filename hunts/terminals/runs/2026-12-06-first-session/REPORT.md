<!-- SPDX-License-Identifier: MIT
Copyright (c) 2026 c4ffein -->

# mosh's terminal emulator, first session (2026-12-06)

Target: `hunts/terminals/` (written in hegel-c as `tests/irl/mosh/` and moved here the same
day, before any commit). hegel-c `7ce7b56`, libhegel 0.53.2,
mosh 1.4.0 (`bc73a263`), xterm 398 on Xvfb 21.1.16, tmux 3.5a, libvterm 0.3.3,
alacritty_terminal 0.26.0, libghostty-vt 1.0.2 (`573c4a21`). Not blind: the first bug was
known before the test existed.

## What was built

- **The code under test**: mosh's parser and emulator (`src/terminal/` of a pinned checkout),
  compiled without the rest of mosh. Bytes in, screen out (`mosh_adapter.cc`).
- **One screen model** (`term.h`): text of each row and the cursor cell. No colours.
- **Six backends**: mosh, and five references.
  - **xterm**, the unmodified binary on an X server without a screen (`ref_xterm.c`, one Xvfb
    and one xterm per test binary, about 0.8 ms a case). xterm's emulator is its Xt widget, so
    it cannot be compiled out of xterm the way mosh's was; the screen is read back through
    xterm's own reports (cursor position, DECCIR, one checksum per cell).
  - **tmux** (`ref_tmux.c`, one control-mode client, about 2 ms a case).
  - **libvterm, Alacritty, Ghostty**, in process.
- **Two oracles**: a test passes or fails against xterm (`test_*_vs_xterm`) or against tmux
  (`test_*_vs_tmux`). Every other reference is advisory.
- **Generators** (`term_gen.h`): a small screen (2..16 columns, 2..6 rows), base tokens every
  emulator agrees on, and tokens of one *kind* per case: 33 kinds of escape sequence or control
  character, in four families (invisible, erase, motion, edit).
- **The property** (`term_check.h`): mosh shows what the oracle shows. On a difference the
  report carries both screens, a `printf` line that reproduces it in a real terminal, and where
  each advisory emulator stands. One failure origin per kind.
- **One pin**, `wrap_unknown_sequence`: mosh 1.4.0 red, mosh 1.4.0 plus a one-line patch green,
  judged by xterm and by tmux.

## What ran

| Run | Result |
|---|---|
| `make test-pins` | buggy red, fixed green, for both oracles (52 s, builds included) |
| `test_invisible_vs_xterm` on the fixed state | 400 cases pass in 3 s; 2000 and 8000 pass too |
| `make explore` (xterm, fixed state, 8000 cases a family) | 5 kinds differ from xterm, none invisible; 2 min 42 s |
| `make explore STATE=buggy` (xterm, 8000 cases a family) | 13 kinds differ: the same 5 and 8 invisible; 3 min 42 s |
| `make explore ORACLE=tmux` (fixed state, 2000 cases a family) | 17 kinds differ from tmux, none invisible; 3 min 17 s |

Three things the runs taught about the harness itself:

- **Generator reach** (`HEGEL_STATISTICS=1`): a token of the case's kind arrives while mosh's
  cursor waits to wrap in 17 to 20% of cases. Before the "write up to the right margin" base
  token it was 3.5%, and a 400-case run then missed the bug.
- **Budget**: at 400 cases a family the set of kinds an exploration reaches changed between
  runs. At 2000, 2 seeds of 16 still passed the motion family, which holds a difference (save
  cursor, below) that needs one token of one kind in one cursor state; the same seed finds it
  at 8000. `make explore` uses 8000 and keeps generating after the first failure. A seed gives
  the same verdict every time: the references are deterministic.
- **Reading xterm's screen**: with the checksum extension at 7, xterm 398 reported a blank
  where its window shows a letter, after insert or delete characters
  (`printf '\033[1;2Ha\033[1;1H\033[0P'`). In that mode the checksum sums the characters "as
  received" (`charSeen` in `xtermCheckRect`). The hypothesis, not checked in xterm's source:
  insert and delete do not shift that array. With bit 4 set (extension 23) it sums the cell as
  displayed, and xterm then agrees with the four other emulators on both kinds. The first
  xterm exploration listed these two kinds as "xterm is alone", which is what the advisory
  line is for.

## Bugs

### 1. A sequence mosh does not implement cancels the pending wrap (known upstream, open)

- **Minimal case** (found and shrunk by `test_invisible_vs_xterm` and `_vs_tmux`): 2 columns,
  `printf 'aa\033(Ba'`. mosh shows `aa` and nothing below; xterm, tmux, libvterm, Alacritty and
  Ghostty show `aa` / `a`.
- **Cause** (read in the source, confirmed by the patch): `Dispatcher::dispatch` clears
  `next_print_will_wrap` in its "unknown function" branch (`terminaldispatcher.cc`).
- **Kinds affected**: 8 of the 9 invisible kinds, each shrunk to 2 columns with mosh alone
  against the five others: charset G0 `'aa\033(Ba'`, charset G1 `'aa\033)Ba'`, shift in
  `'aa\017a'`, cursor shape `'aa\033[0 qa'`, keypad mode `'aa\033=a'`, modifyOtherKeys
  `'aa\033[>4;0ma'`, kitty keyboard `'aa\033[>1ua'`, and the window title when it ends with
  ST, `'aa\033]2;t\033\\a'`. Private modes (`CSI ? Pm h/l`) are not affected.
- **Fix pinned**: drop that line (`pins/wrap_unknown_sequence.patch`). The whole invisible
  family is then green against xterm and against tmux.
- **Upstream**: mobile-shell/mosh #1041 (2019) and #1295 (2023), both open; the rule dates from
  2011 and was defended in #687. Not reported again from here.

## Suspect behaviour

Found by `make explore` on the fixed state, judged by xterm 398. Each is one shrunk case per
kind; a kind may hide more behind it. All on a 2 x 2 screen.

The four have one shape: a sequence mosh implements cancels the pending wrap, and xterm keeps
it. Hypothesis: mosh registers these functions with its default, "clears the wrap state" (the
flag `clears_wrap_state` of `Function`); not confirmed by a patch.

### 2. Save cursor (`ESC 7`) — mosh alone against the five references

`printf 'aa\0337a'`: mosh keeps the cursor on row 0 (the third `a` overwrites the last
column), the others wrap it to row 1.

### 3. Erase in line (`CSI 1 K`) — mosh and Ghostty against xterm, tmux, libvterm, Alacritty

`printf '\r\naaaa\033[1Ka'`: after the erase mosh prints on the last column of the same row;
xterm wraps first.

### 4. Scroll up (`CSI Ps S`) — mosh against xterm, tmux, libvterm, Alacritty

`printf 'aa\033[0Sa'`: mosh prints on row 0 column 1 after the scroll, the four wrap first.
Ghostty differs from both for another reason (it takes the count 0 as zero and does not
scroll), but it wraps too.

### 5. A scroll region of one row (`CSI 1 ; 1 r`) — mosh and libvterm against xterm, tmux, Alacritty, Ghostty

`printf 'aa\033[1;1ra'`: mosh prints on row 0 column 1, the four wrap first.

## Other findings

- **mosh follows xterm closely.** Of the 17 kinds that differ from tmux on the fixed state,
  5 differ from xterm too (the four suspects, and scroll down for its zero count). In the 12
  others the xterm exploration found no difference at 8000 cases.
- **Two suspects of the tmux exploration are cleared by xterm.**
  - Reverse index (`ESC M`, `printf 'aa\033Ma'`) cancels the pending wrap in xterm as in mosh;
    tmux, libvterm, Alacritty and Ghostty keep it.
  - Insert / delete lines move the cursor to column 0 in xterm 398 as in mosh
    (`printf 'a\033[0M'`). mosh's source says "xterm and gnome-terminal don't"; this xterm
    does.
- **tmux is the odd one out at the right margin.** tmux stores a waiting cursor one column
  past the screen, so an erase or a move that starts "at the cursor" starts beyond the last
  cell: erase characters, erase in display, insert blanks, cursor row, cursor back, backspace
  and delete characters differ from mosh, xterm and most of the others for that reason. With
  tmux as the only judge these read as seven mosh bugs.
- **The emulators split on line feed and index** at the margin: mosh, xterm, libvterm and
  Ghostty one way, tmux and Alacritty the other.
- **xterm and Ghostty take a zero count as zero** for scroll down (`printf 'a\033[0T'` leaves
  the text; mosh, tmux, libvterm and Alacritty scroll one line). Ghostty does the same for
  scroll up and insert / delete lines; xterm does not. This is the fifth kind that differs from
  xterm, and it stops the shrinker before it can say whether scroll down has suspect 4's
  problem.
- **tmux mis-scrolls a one-row pane**: `abc` on 2 columns x 1 row leaves `cb`. The generator
  starts at two rows for that reason.
- **The first counterexample of the session was the harness**: the tmux reader swallowed blank
  leading rows. The advisory line said "tmux is alone, check before blaming mosh".

## Test inventory

Against xterm, at 8000 cases:

| Test | Family | Kinds | mosh 1.4.0 | with the patch |
|---|---|---|---|---|
| `test_invisible_vs_xterm` | invisible | 9 | red (bug 1, 8 kinds) | green |
| `test_erase_vs_xterm` | erase | 3 | red | red: suspect 3 |
| `test_motion_vs_xterm` | motion | 14 | red | red: suspect 2 |
| `test_edit_vs_xterm` | edit | 7 | red | red: suspects 4 and 5, and the zero count |

Against tmux, at 2000 cases:

| Test | Family | Kinds | mosh 1.4.0 | with the patch |
|---|---|---|---|---|
| `test_invisible_vs_tmux` | invisible | 9 | red (bug 1, 8 kinds) | green |
| `test_erase_vs_tmux` | erase | 3 | red | red: 3 kinds |
| `test_motion_vs_tmux` | motion | 14 | red | red: 7 kinds, xterm with mosh on 6 |
| `test_edit_vs_tmux` | edit | 7 | red | red: 7 kinds |

The two invisible tests belong to the pin. The six others are exploration.

## Next session

- **Pin the second bug**: register save cursor, erase in line, scroll up and the scroll region
  as keeping the wrap state, and check that the erase and motion families go green against
  xterm. Look for an upstream report first.
- **Hide known differences per kind** (the zero count of scroll down, first) so the shrinker
  can reach a second one behind the first.
- **Weight the generator** toward a kind token right after a full row: 8000 cases a family is
  the price of drawing that by chance.
- **More kinds**: tab stops, scroll regions with content, origin mode, wide characters and
  combining marks (where mosh #1041's other reports live), the alternate screen. xterm reads
  those back too; the screen model needs a wide-cell notion first.
- **Real recordings**: replay captured program output (neovim, less, tmux itself) through the
  same six backends, recorded with mosh's own answers to terminal queries.
- **The client half of mosh**: the framebuffer diff the server sends (`Display::new_frame`)
  replayed into a second emulator must reproduce the first; no oracle needed.
