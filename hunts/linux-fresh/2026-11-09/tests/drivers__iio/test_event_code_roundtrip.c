/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Round-trip: an IIO event code built with _IIO_EVENT_CODE() /
** IIO_MOD_EVENT_CODE() / IIO_UNMOD_EVENT_CODE() / IIO_DIFF_EVENT_CODE()
** (include/linux/iio/events.h, what drivers pass to iio_push_event()) is
** decoded by the uapi IIO_EVENT_CODE_EXTRACT_*() macros userspace uses
** (include/uapi/linux/iio/events.h) into the same fields.
**
** Layout: type 63..56, diff 55, direction 54..48, modifier 47..40,
** chan_type 39..32, chan2 31..16, chan / chan1 15..0 (channels as __s16).
**
**   run 1: channel numbers in [0, 0x7fff]            -> exact (green)
**   run 2: chan2 over the whole 16-bit field (a differential channel's
**          second number >= 0x8000, or a negative channel2)
**     Suspect: _IIO_EVENT_CODE() computes (((u16)chan2) << 16) in int: for
**     chan2 >= 0x8000 the value does not fit, the int goes negative and is
**     sign-extended when OR-ed into the u64, setting every bit 63..32 --
**     type, direction, modifier, chan_type and diff of the event are
**     destroyed (UBSan also flags the shift).  Expected red. */
#include <stdlib.h>
#include "hegel_c.h"
#include <kshim.h>
#include <linux/iio/events.h>

static void check (hegel_testcase * tc, int chan2_full)
{
  unsigned chan_type = hegel_draw_int (tc, 0, 255);
  unsigned dir = hegel_draw_int (tc, 0, 127);
  unsigned mod = hegel_draw_int (tc, 0, 255);
  unsigned type = hegel_draw_int (tc, 0, 255);
  int kind = hegel_draw_int (tc, 0, 2);
  u64 code;
  char note[160];

  if (kind == 0) {                      /* modified */
    int chan = hegel_draw_int (tc, -32768, 32767);
    snprintf (note, sizeof note, "MOD ct=%u ch=%d mod=%u type=%u dir=%u", chan_type, chan, mod,
              type, dir);
    hegel_note (tc, note);
    code = IIO_MOD_EVENT_CODE (chan_type, chan, mod, type, dir);
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_CHAN (code) == chan, "chan %d -> %d", chan,
                  (int)IIO_EVENT_CODE_EXTRACT_CHAN (code));
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_MODIFIER (code) == mod, "modifier %u -> %llu", mod,
                  (unsigned long long)IIO_EVENT_CODE_EXTRACT_MODIFIER (code));
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_DIFF (code) == 0, "diff bit set");
  } else if (kind == 1) {               /* unmodified */
    int chan = hegel_draw_int (tc, -32768, 32767);
    snprintf (note, sizeof note, "UNMOD ct=%u ch=%d type=%u dir=%u", chan_type, chan, type, dir);
    hegel_note (tc, note);
    code = IIO_UNMOD_EVENT_CODE (chan_type, chan, type, dir);
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_CHAN (code) == chan, "chan %d -> %d", chan,
                  (int)IIO_EVENT_CODE_EXTRACT_CHAN (code));
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_MODIFIER (code) == 0, "modifier set");
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_DIFF (code) == 0, "diff bit set");
  } else {                              /* differential */
    int chan1 = hegel_draw_int (tc, 0, 0x7fff);
    int chan2 = chan2_full ? hegel_draw_int (tc, -1, 0xffff) : hegel_draw_int (tc, 0, 0x7fff);
    snprintf (note, sizeof note, "DIFF ct=%u ch1=%d ch2=%d type=%u dir=%u", chan_type, chan1,
              chan2, type, dir);
    hegel_note (tc, note);
    code = IIO_DIFF_EVENT_CODE (chan_type, chan1, chan2, type, dir);
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_CHAN (code) == chan1, "chan1 %d -> %d", chan1,
                  (int)IIO_EVENT_CODE_EXTRACT_CHAN (code));
    HEGEL_ASSERT ((u16)IIO_EVENT_CODE_EXTRACT_CHAN2 (code) == (u16)chan2, "chan2 %d -> %d", chan2,
                  (int)IIO_EVENT_CODE_EXTRACT_CHAN2 (code));
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_DIFF (code) == 1, "diff bit clear (code %016llx)",
                  (unsigned long long)code);
    HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_MODIFIER (code) == 0, "modifier %llu (code %016llx)",
                  (unsigned long long)IIO_EVENT_CODE_EXTRACT_MODIFIER (code),
                  (unsigned long long)code);
  }
  HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_TYPE (code) == type, "type %u -> %llu (code %016llx)",
                type, (unsigned long long)IIO_EVENT_CODE_EXTRACT_TYPE (code),
                (unsigned long long)code);
  HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_DIR (code) == dir, "dir %u -> %llu (code %016llx)", dir,
                (unsigned long long)IIO_EVENT_CODE_EXTRACT_DIR (code), (unsigned long long)code);
  HEGEL_ASSERT (IIO_EVENT_CODE_EXTRACT_CHAN_TYPE (code) == chan_type,
                "chan_type %u -> %llu (code %016llx)", chan_type,
                (unsigned long long)IIO_EVENT_CODE_EXTRACT_CHAN_TYPE (code),
                (unsigned long long)code);
}

static void test_small (hegel_testcase * tc) { check (tc, 0); }
static void test_full (hegel_testcase * tc) { check (tc, 1); }

int main (void)
{
  int r = 0;
  r |= hegel_run_test_result_n (test_small, 1000);
  r |= hegel_run_test_result_n (test_full, 1000);
  return r;
}
