/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Target:    lib/string.c  strcpy(), stpcpy(), strcat(), strncat(), strlcat()
**            (the generic strcpy and strcat are the ones x86-64 uses)
** Property:  with d the string already in dest (length dl) and s the source
**            (length sl):
**              strcpy   dest = s;              returns dest
**              stpcpy   dest = s;              returns dest + sl (its NUL)
**              strcat   dest = d s;            returns dest
**              strncat  dest = d + the first min (sl, count) characters of s
**                       + a NUL; returns dest; reads at most count
**                       characters of s, so s needs no terminator within them
**              strlcat  (dl < count required) dest = the first count-1
**                       characters of d s, NUL-terminated; returns dl + sl;
**                       bytes of dest after that NUL are not written
**            Each writes exactly the bytes named: the destination buffers
**            have exactly the size the result needs (ASan), strlcat's has
**            exactly count bytes
** Contract:  the C standard (strcpy, strcat, strncat), POSIX (stpcpy;
**            lib/string.c:176 kernel-doc: "the return value is a pointer to
**            the new %NUL-terminating character"), BSD strlcat with the
**            kernel's BUG_ON (dsize >= count) precondition (lib/string.c:241);
**            lib/tests/string_kunit.c:552-627.  Callers size the buffer by
**            exactly these rules: fs/nfs/sysfs.c:340 strncat (name, ...,
**            sizeof (name) - strlen (name) - 1), init/main.c:1429 strlcat
**            (msgbuf, ..., sizeof (msgbuf))
** Inputs:    dl, sl 0..40 (edges around 8 and 16), characters 1..255, every
**            alignment; strncat count 0..sl+4, and an unterminated source of
**            exactly count bytes; strlcat count dl+1..dl+sl+5
** Would catch: strncat writing its NUL one byte late when count == sl, or
**            reading s[count]; strlcat copying count instead of count - dl -
**            1 bytes, or returning the truncated length; stpcpy returning
**            one past the NUL
** Artifact risk: none known.  strlcat's memcpy is __builtin_memcpy in the
**            kernel source: here that is libc's, checked by ASan */
#include "common.h"

/* dest must be the concatenation d[0..dl) s[0..take) and a NUL. */
static void check_concat (const char *what, const char *dest, const char *d, size_t dl,
                          const char *s, size_t take)
{
  long at;

  at = hunt_first_diff (dest, d, dl);
  HEGEL_ASSERT (at < 0, "%s: byte %ld of the original dest string changed", what, at);
  at = hunt_first_diff (dest + dl, s, take);
  HEGEL_ASSERT (at < 0, "%s: appended character %ld is wrong (dl=%zu take=%zu)",
                what, at, dl, take);
  HEGEL_ASSERT (dest[dl + take] == '\0', "%s: no NUL at index %zu (dl=%zu take=%zu)",
                what, dl + take, dl, take);
}

static void prop_strcat_family (hegel_testcase *tc)
{
  size_t   dl = hunt_draw_len (tc, 40);
  size_t   sl = hunt_draw_len (tc, 40);
  hunt_buf d = hunt_cstr_new (tc, dl, false);
  hunt_buf s = hunt_cstr_new (tc, sl, false);
  size_t   ncount = (size_t) hegel_draw_int (tc, 0, (int) sl + 4);
  size_t   ntake = sl < ncount ? sl : ncount;
  size_t   ucount = (size_t) hegel_draw_int (tc, 1, 24);
  hunt_buf u = hunt_buf_new (ucount, hunt_draw_off (tc));
  size_t   lcount = dl + 1 + (size_t) hegel_draw_int (tc, 0, (int) sl + 4);
  size_t   ltake = sl < lcount - dl - 1 ? sl : lcount - dl - 1;
  size_t   off1 = hunt_draw_off (tc), off2 = hunt_draw_off (tc), off3 = hunt_draw_off (tc);
  size_t   off4 = hunt_draw_off (tc), off5 = hunt_draw_off (tc), off6 = hunt_draw_off (tc);
  char *   r;
  size_t   ret;
  char     note[120];

  hunt_draw_chars (tc, u.p, ucount, false);

  snprintf (note, sizeof (note), "dl=%zu sl=%zu strncat count=%zu / %zu unterminated, "
            "strlcat count=%zu", dl, sl, ncount, ucount, lcount);
  hegel_note (tc, note);

  /* strcpy */
  hunt_buf b = hunt_buf_new (sl + 1, off1);
  memset (b.p, HUNT_DEST_FILL, sl + 1);
  r = k_strcpy (b.p, s.p);
  HEGEL_ASSERT (r == b.p, "strcpy did not return dest");
  check_concat ("strcpy", b.p, "", 0, s.p, sl);
  hunt_buf_free (&b);

  /* stpcpy */
  b = hunt_buf_new (sl + 1, off2);
  memset (b.p, HUNT_DEST_FILL, sl + 1);
  r = k_stpcpy (b.p, s.p);
  HEGEL_ASSERT (r == b.p + sl, "stpcpy returned dest + %ld, want dest + %zu",
                (long) (r - b.p), sl);
  check_concat ("stpcpy", b.p, "", 0, s.p, sl);
  hunt_buf_free (&b);

  /* strcat */
  b = hunt_buf_new (dl + sl + 1, off3);
  memset (b.p, HUNT_DEST_FILL, dl + sl + 1);
  for (size_t i = 0; i <= dl; i++)
    b.p[i] = d.p[i];
  r = k_strcat (b.p, s.p);
  HEGEL_ASSERT (r == b.p, "strcat did not return dest");
  check_concat ("strcat", b.p, d.p, dl, s.p, sl);
  hunt_buf_free (&b);

  /* strncat from a C string */
  b = hunt_buf_new (dl + ntake + 1, off4);
  memset (b.p, HUNT_DEST_FILL, dl + ntake + 1);
  for (size_t i = 0; i <= dl; i++)
    b.p[i] = d.p[i];
  r = k_strncat (b.p, s.p, ncount);
  HEGEL_ASSERT (r == b.p, "strncat did not return dest");
  check_concat ("strncat", b.p, d.p, dl, s.p, ntake);
  hunt_buf_free (&b);

  /* strncat from exactly ucount bytes with no terminator */
  b = hunt_buf_new (dl + ucount + 1, off5);
  memset (b.p, HUNT_DEST_FILL, dl + ucount + 1);
  for (size_t i = 0; i <= dl; i++)
    b.p[i] = d.p[i];
  r = k_strncat (b.p, u.p, ucount);
  HEGEL_ASSERT (r == b.p, "strncat did not return dest");
  check_concat ("strncat (unterminated source)", b.p, d.p, dl, u.p, ucount);
  hunt_buf_free (&b);

  /* strlcat into exactly lcount bytes */
  b = hunt_buf_new (lcount, off6);
  memset (b.p, HUNT_DEST_FILL, lcount);
  for (size_t i = 0; i <= dl; i++)
    b.p[i] = d.p[i];
  ret = k_strlcat (b.p, s.p, lcount);
  HEGEL_ASSERT_EQ (ret, dl + sl, "strlcat (dest, src, %zu): dl=%zu sl=%zu", lcount, dl, sl);
  check_concat ("strlcat", b.p, d.p, dl, s.p, ltake);
  for (size_t i = dl + ltake + 1; i < lcount; i++)
    HEGEL_ASSERT ((unsigned char) b.p[i] == HUNT_DEST_FILL,
                  "strlcat wrote dest[%zu] = 0x%02x, past the terminator at %zu (count=%zu)",
                  i, (unsigned char) b.p[i], dl + ltake, lcount);
  hunt_buf_free (&b);

  hunt_buf_free (&d);
  hunt_buf_free (&s);
  hunt_buf_free (&u);
}

int main (void)
{
  hegel_run_test_n (prop_strcat_family, 2000);
  return 0;
}
