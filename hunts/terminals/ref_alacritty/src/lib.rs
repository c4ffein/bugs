// SPDX-License-Identifier: MIT
// Copyright (c) 2026 c4ffein

//! The alacritty backend of `hunts/terminals/term.h`: Alacritty's terminal
//! emulator (`alacritty_terminal`, headless) behind one C function.
//!
//! No PTY, no event loop, no window: a `Term` and the vte ansi `Processor`,
//! fed with the bytes.  What the terminal would write back (device status
//! reports, titles, clipboard) is dropped.

use std::ffi::{c_char, c_int};
use std::panic::{self, AssertUnwindSafe};
use std::slice;

use alacritty_terminal::event::{Event, EventListener};
use alacritty_terminal::grid::Dimensions;
use alacritty_terminal::index::{Column, Line};
use alacritty_terminal::term::{Config, MIN_COLUMNS, MIN_SCREEN_LINES, Term};
use alacritty_terminal::vte::ansi::{Processor, StdSyncHandler, Timeout};

const TERM_MAX_ROWS: usize = 24;
const TERM_MAX_COLS: usize = 132;

/// `term_screen` of term.h, field for field.
#[repr(C)]
pub struct TermScreen {
    rows: c_int,
    cols: c_int,
    cur_row: c_int,
    cur_col: c_int,
    pending_wrap: c_int,
    cell: [[c_char; TERM_MAX_COLS + 1]; TERM_MAX_ROWS],
}

// 5 ints, then 24 rows of 133 bytes: a C compiler lays term_screen out the
// same way, with no padding (3212 is a multiple of the int alignment).
const _: () = assert!(size_of::<c_int>() == 4);
const _: () = assert!(size_of::<TermScreen>() == 5 * 4 + 24 * 133);
const _: () = assert!(std::mem::offset_of!(TermScreen, cell) == 5 * 4);

/// Replies and notifications of the terminal go nowhere.
struct Dropped;

impl EventListener for Dropped {
    fn send_event(&self, _event: Event) {}
}

/// A screen of `lines` x `columns` and nothing above it.
struct Size {
    lines: usize,
    columns: usize,
}

impl Dimensions for Size {
    fn total_lines(&self) -> usize {
        self.lines
    }

    fn screen_lines(&self) -> usize {
        self.lines
    }

    fn columns(&self) -> usize {
        self.columns
    }
}

fn run(bytes: &[u8], rows: usize, cols: usize, out: &mut TermScreen) {
    let config = Config { scrolling_history: 0, ..Config::default() };
    let size = Size { lines: rows, columns: cols };
    let mut term = Term::new(config, &size, Dropped);
    let mut processor: Processor<StdSyncHandler> = Processor::new();

    processor.advance(&mut term, bytes);
    // After CSI ? 2026 h the processor holds the bytes back until the update
    // ends or 150 ms pass.  The screen a user ends up seeing is the one after
    // that timeout: apply what is held.
    if processor.sync_timeout().pending_timeout() {
        processor.stop_sync(&mut term);
    }

    // The active grid: the primary screen, unless the bytes switched to the
    // alternate one.  With no history the display offset is always 0, so
    // Line(0) is the top row of the screen.
    let grid = term.grid();
    for r in 0..rows {
        let row = &grid[Line(r as i32)];
        for c in 0..cols {
            let ch = row[Column(c)].c;
            out.cell[r][c] = if (' '..='~').contains(&ch) { ch as u8 } else { b'?' } as c_char;
        }
        out.cell[r][cols] = 0;
    }

    // Alacritty keeps the cursor on the last column while a wrap is pending
    // (`input_needs_wrap`), which is how term.h wants it reported.
    let cursor = &grid.cursor;
    out.rows = rows as c_int;
    out.cols = cols as c_int;
    out.cur_row = cursor.point.line.0.clamp(0, rows as i32 - 1) as c_int;
    out.cur_col = cursor.point.column.0.min(cols - 1) as c_int;
    out.pending_wrap = cursor.input_needs_wrap as c_int;
}

/// `term_alacritty_run` of term.h: feed `bytes[0..n)` to a fresh `rows` x
/// `cols` terminal and fill `*out`.
///
/// Returns -1 for a size Alacritty never has (less than `MIN_SCREEN_LINES`
/// rows or `MIN_COLUMNS` = 2 columns), a size above term.h's limits, a NULL
/// `out`, or a panic inside the emulator (caught here, never unwound into C;
/// the default panic hook still prints its message on stderr).
///
/// # Safety
///
/// `bytes` must point to `n` readable bytes (it may be NULL when `n` is 0)
/// and `out` to a writable `term_screen`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn term_alacritty_run(
    bytes: *const u8,
    n: usize,
    rows: c_int,
    cols: c_int,
    out: *mut TermScreen,
) -> c_int {
    if out.is_null() || (bytes.is_null() && n != 0) {
        return -1;
    }
    let (Ok(rows), Ok(cols)) = (usize::try_from(rows), usize::try_from(cols)) else {
        return -1;
    };
    if !(MIN_SCREEN_LINES..=TERM_MAX_ROWS).contains(&rows)
        || !(MIN_COLUMNS..=TERM_MAX_COLS).contains(&cols)
    {
        return -1;
    }

    // SAFETY: the caller's contract, checked for NULL above.
    let bytes = if n == 0 { &[][..] } else { unsafe { slice::from_raw_parts(bytes, n) } };
    let out = unsafe { &mut *out };

    match panic::catch_unwind(AssertUnwindSafe(|| run(bytes, rows, cols, out))) {
        Ok(()) => 0,
        Err(_) => -1,
    }
}
