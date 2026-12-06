/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* io__get_hex / io__get_dec (tools/lib/api/io.h), against their comments:
**  - first character not a digit -> -2; EOF first -> -1;
**  - otherwise the value is stored and the character after the number is
**    returned (-1 when the number runs to EOF);
**  - "If the read value is larger than a u64 the high-order bits will be
**    dropped" (hex: the low 16 hex digits survive).
** The stream must also be positioned right after the terminator: the next
** io__get_char returns the byte that follows it.
** Terminators and padding are 7-bit so signed char does not interfere. */
#include "h24_util.h"
#include "io.h"
#include <inttypes.h>

static const char hexd[] = "0123456789abcdef";
static const char hexu[] = "0123456789ABCDEF";
/* Non-digit, non-hex 7-bit terminators. */
static const char term_dec[] = " \n\t,:;xX-+gGzZ/.";
static const char term_hex[] = " \n\t,:;xX-+gGzZ/.";

static void test_get_num (hegel_testcase *tc)
{
  int hex = hegel_draw_bool (tc);
  int mode = hegel_draw_int (tc, 0, 3); /* 0 value, 1 overflow digits, 2 non-digit first, 3 empty */
  int at_eof = hegel_draw_bool (tc);
  unsigned int buf_len = (unsigned) hegel_draw_int (tc, 1, 16);
  char *buf = hegel_alloc (tc, buf_len);
  char text[128];
  int tlen = 0, i, ret, term = -1, fd;
  uint64_t expect = 0, got = 0xdeadbeef;
  char path[128], note[200];
  struct io io;

  if (mode == 0) {
    uint64_t v = hegel_draw_u64 (tc, 0, UINT64_MAX);
    int zeros = hegel_draw_int (tc, 0, 20);
    for (i = 0; i < zeros; i++)
      text[tlen++] = '0';
    if (hex) {
      int upper = hegel_draw_bool (tc);
      tlen += sprintf (text + tlen, upper ? "%" PRIX64 : "%" PRIx64, v);
    } else {
      tlen += sprintf (text + tlen, "%" PRIu64, v);
    }
    expect = v;
  } else if (mode == 1) {
    /* More digits than fit: hex keeps the low 64 bits exactly. */
    int nd = hegel_draw_int (tc, hex ? 17 : 21, 40);
    for (i = 0; i < nd; i++) {
      int d = hegel_draw_int (tc, 0, hex ? 15 : 9);
      text[tlen++] = hex ? (hegel_draw_bool (tc) ? hexu[d] : hexd[d]) : hexd[d];
      if (hex)
        expect = (expect << 4) | (uint64_t) d;
      else
        expect = expect * 10u + (uint64_t) d; /* mod 2^64 = low 64 bits */
    }
  }
  /* mode 2: a terminator first; mode 3: nothing at all before EOF/terminator */
  if (mode == 2 || !at_eof) {
    const char *set = hex ? term_hex : term_dec;
    term = (unsigned char) set[hegel_draw_int (tc, 0, (int) strlen (set) - 1)];
    text[tlen++] = (char) term;
    text[tlen++] = 'Q'; /* sentinel after the terminator */
  }

  h24_path (path, sizeof path, "num");
  h24_write_file (path, text, (size_t) tlen);
  snprintf (note, sizeof note, "hex=%d mode=%d buf_len=%u text='%.*s'",
            hex, mode, buf_len, tlen, text);
  hegel_note (tc, note);

  fd = open (path, O_RDONLY);
  if (fd < 0) { hegel_health_fail ("open"); return; }
  io__init (&io, fd, buf, buf_len);
  ret = hex ? io__get_hex (&io, &got) : io__get_dec (&io, &got);

  if (mode == 2 || (mode == 3 && term != -1)) {
    HEGEL_ASSERT (ret == -2, "non-digit first: expected -2, got %d", ret);
  } else if (mode == 3) {
    HEGEL_ASSERT (ret == -1, "empty file: expected -1, got %d", ret);
  } else {
    HEGEL_ASSERT (got == expect, "value 0x%" PRIx64 ", expected 0x%" PRIx64, got, expect);
    HEGEL_ASSERT (ret == term, "returned %d, expected terminator %d", ret, term);
    if (term != -1) {
      int nx = io__get_char (&io);
      HEGEL_ASSERT (nx == 'Q', "after terminator next char is %d, expected 'Q'", nx);
    }
  }
  close (fd);
}

int main (void)
{
  h24_base_init ();
  return h24_run (test_get_num, 2000);
}
