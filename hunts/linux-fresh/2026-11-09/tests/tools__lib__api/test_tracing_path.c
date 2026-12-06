/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* tools/lib/api/fs/tracing_path.c with tracefs found through TRACEFS_PATH
** (a scratch directory):
**  - get_tracing_file(name) is "<mnt>/<name>" and get_events_file(name) is
**    "<mnt>//events/<name>" (tracing_path keeps a trailing '/');
**  - tracing_events__scandir_alphasort lists <mnt>/events: the created
**    entries plus "." and "..", in strcmp order for these ASCII names;
**  - tracing_path__strerror_open_tp(err, buf, size, sys, name) returns 0
**    and leaves a NUL-terminated string inside buf[0..size) for every err,
**    size >= 1 and sys/name strings (buf is exactly size bytes: ASan).
** str_error_r is shimmed below: tools/lib/str_error_r.c must be its own
** translation unit (it #undefs _GNU_SOURCE to get the XSI strerror_r). */
#include <stdio.h>
#include "h24_util.h"
#include "fs/fs.c"
#include "fs/tracing_path.c"

/* Shim for tools/lib/str_error_r.c (same contract: fill buf, return it). */
char *str_error_r (int errnum, char *buf, size_t buflen)
{
  snprintf (buf, buflen, "%s", strerror (errnum));
  return buf;
}

static char mnt[96];

static void draw_name (hegel_testcase *tc, char *out, int maxlen)
{
  static const char ch[] = "abcdefghijklmnopqrstuvwxyz0123456789_:-";
  int n = hegel_draw_int (tc, 1, maxlen), i;
  for (i = 0; i < n; i++)
    out[i] = ch[hegel_draw_int (tc, 0, (int) sizeof ch - 2)];
  out[n] = '\0';
}

static int cmpstr (const void *a, const void *b)
{
  return strcmp (*(char *const *) a, *(char *const *) b);
}

static void test_tracing_path (hegel_testcase *tc)
{
  int what = hegel_draw_int (tc, 0, 2);
  char name[64], exp[256], note[200];

  if (what == 0) {
    char *f;
    draw_name (tc, name, 40);
    f = get_tracing_file (name);
    snprintf (exp, sizeof exp, "%s/%s", mnt, name);
    HEGEL_ASSERT (f && strcmp (f, exp) == 0, "get_tracing_file('%s') = '%s', expected '%s'",
                  name, f ? f : "(null)", exp);
    put_tracing_file (f);
    f = get_events_file (name);
    snprintf (exp, sizeof exp, "%s//events/%s", mnt, name);
    HEGEL_ASSERT (f && strcmp (f, exp) == 0, "get_events_file('%s') = '%s', expected '%s'",
                  name, f ? f : "(null)", exp);
    put_events_file (f);
  } else if (what == 1) {
    char ev[160], p[256];
    int n = hegel_draw_int (tc, 0, 12), i, got;
    char **model = hegel_alloc (tc, sizeof (char *) * (size_t) (n + 2));
    struct dirent **list = NULL;
    snprintf (ev, sizeof ev, "%s/events", mnt);
    h24_rmtree (ev);
    mkdir (ev, 0755);
    model[0] = ".";
    model[1] = "..";
    for (i = 0; i < n; i++) {
      model[2 + i] = hegel_alloc (tc, 48);
      draw_name (tc, model[2 + i], 20);
      snprintf (model[2 + i] + strlen (model[2 + i]), 8, "_%d", i); /* distinct */
      snprintf (p, sizeof p, "%s/%s", ev, model[2 + i]);
      mkdir (p, 0755);
    }
    qsort (model, (size_t) n + 2, sizeof (char *), cmpstr);
    got = tracing_events__scandir_alphasort (&list);
    HEGEL_ASSERT (got == n + 2, "scandir returned %d entries, expected %d", got, n + 2);
    for (i = 0; i < got; i++) {
      HEGEL_ASSERT (strcmp (list[i]->d_name, model[i]) == 0, "entry %d: '%s', expected '%s'", i,
                    list[i]->d_name, model[i]);
      free (list[i]);
    }
    free (list);
  } else {
    static const int errs[] = { ENOENT, EACCES, EPERM, EINVAL, ENOMEM, 0, 4095, -3 };
    int err = errs[hegel_draw_int (tc, 0, 7)];
    size_t size = (size_t) hegel_draw_int (tc, 1, 600);
    char *buf = hegel_alloc (tc, size);
    char sys[64];
    int with_name = hegel_draw_bool (tc);
    int r;
    if (hegel_draw_bool (tc)) {
      strcpy (sys, "sdt_");
      draw_name (tc, sys + 4, 30);
    } else {
      draw_name (tc, sys, 30);
    }
    if (with_name)
      draw_name (tc, name, 40);
    snprintf (note, sizeof note, "err=%d size=%zu sys=%s name=%s", err, size, sys,
              with_name ? name : "(NULL)");
    hegel_note (tc, note);
    memset (buf, 'Z', size);
    /* name == NULL with an sdt_ sys hits the "%s" of name in the hint: skip
    ** that pairing here (it is undefined behaviour, recorded as a suspect). */
    if (!with_name && strncmp (sys, "sdt_", 4) == 0 && err == ENOENT)
      with_name = 1, strcpy (name, "x");
    r = tracing_path__strerror_open_tp (err, buf, size, sys, with_name ? name : NULL);
    HEGEL_ASSERT (r == 0, "returned %d", r);
    HEGEL_ASSERT (memchr (buf, '\0', size) != NULL, "no NUL inside the %zu-byte buffer", size);
  }
}

int main (void)
{
  h24_base_init ();
  snprintf (mnt, sizeof mnt, "%s/tracefs", h24_base);
  mkdir (mnt, 0755);
  setenv ("TRACEFS_PATH", mnt, 1);
  return h24_run (test_tracing_path, 1000);
}
