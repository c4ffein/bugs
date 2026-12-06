/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Model test of lib/ftrace.c's tracer loop, tracer_thread_func, run
** directly on the calling thread with trace_pipe an fmemopen'd buffer.
** Lines carry their verdict in the first char (P preserve, D discard,
** X exit) and the process_line callback returns it.  Model: read lines
** while fewer than saved_lines_size are saved; a discarded line's slot is
** reused, a preserved one is kept, X stops; EOF stops.  Properties:
**   - next_line_ind (tracer_get_savedlines_nr) and the saved lines, in
**     order, equal the model's preserved lines;
**   - process_line is called once per line read, expecting_more (when
**     set) once per line too;
**   - the trace_pipe is closed by the cleanup handler, no slot beyond
**     saved_lines_size is touched (ASan), and freeing every slot the way
**     __destroy_ftracer does frees each buffer once. */
#include "ao_harness.h"
#include "utils.c"
#include "ftrace.c"

AO_KCONFIG_ALL_PRESENT
int switch_save_ns (int fd) { return -1; }
void switch_close_ns (int fd) { }
int setup_aolib_ftracer (void) { return 0; }

static int ao_process_calls, ao_more_calls;
static enum ftracer_op ao_process (const char *line)
{
  ao_process_calls++;
  return line[0] == 'D' ? FTRACER_LINE_DISCARD
       : line[0] == 'X' ? FTRACER_EXIT : FTRACER_LINE_PRESERVE;
}
static bool ao_more (void) { ao_more_calls++; return true; }

static char text[8192];

static void test_tracer_thread (hegel_testcase *tc)
{
  size_t cap = (size_t) hegel_draw_int (tc, 1, 8);
  int nlines = hegel_draw_int (tc, 1, 20);
  bool with_more = hegel_draw_int (tc, 0, 1);
  bool last_newline = hegel_draw_int (tc, 0, 3) != 0;
  size_t len = 0;
  char *starts[20];
  for (int i = 0; i < nlines; i++) {
    int k = hegel_draw_int (tc, 0, 9);
    char tag = k < 6 ? 'P' : k < 9 ? 'D' : 'X';
    int body = hegel_draw_int (tc, 0, 200);
    starts[i] = text + len;
    text[len++] = tag;
    for (int j = 0; j < body; j++)
      text[len++] = (char) ('a' + (i + j) % 26);
    if (i < nlines - 1 || last_newline)
      text[len++] = '\n';
  }
  text[len] = '\0';

  /* model */
  int model_saved[20], nsaved = 0, nread = 0;
  for (int i = 0; i < nlines && (size_t) nsaved < cap; i++) {
    nread++;
    if (starts[i][0] == 'D')
      continue;
    if (starts[i][0] == 'X')
      break;
    model_saved[nsaved++] = i;
  }

  struct test_ftracer *t = calloc (1, sizeof *t);
  t->trace_pipe = fmemopen (text, len, "r");
  HEGEL_ASSERT (t->trace_pipe != NULL, "fmemopen failed");
  t->saved_lines = calloc (cap, sizeof t->saved_lines[0]);
  t->saved_lines_size = cap;
  t->process_line = ao_process;
  t->expecting_more = with_more ? ao_more : NULL;
  pthread_cond_init (&t->met_all_expected, NULL);
  pthread_mutex_init (&t->met_all_expected_lock, NULL);
  char msg[96];
  snprintf (msg, sizeof msg, "cap %zu, %d lines, model saves %d after reading %d", cap, nlines,
            nsaved, nread);
  hegel_note (tc, msg);

  void *res = tracer_thread_func (t);
  HEGEL_ASSERT (res == NULL, "tracer returned %p", res);
  HEGEL_ASSERT (tracer_get_savedlines_nr (t) == (size_t) nsaved, "saved %zu lines, model %d",
                tracer_get_savedlines_nr (t), nsaved);
  HEGEL_ASSERT (ao_process_calls == nread, "process_line called %d times, %d lines read",
                ao_process_calls, nread);
  if (with_more)
    HEGEL_ASSERT (ao_more_calls == nread, "expecting_more called %d times", ao_more_calls);
  const char **saved = tracer_get_savedlines (t);
  for (int i = 0; i < nsaved; i++) {
    const char *want = starts[model_saved[i]];
    size_t wl = strcspn (want, "\n");
    HEGEL_ASSERT (saved[i] && !strncmp (saved[i], want, wl), "saved line %d differs from line %d",
                  i, model_saved[i]);
  }
  for (size_t i = 0; i < t->saved_lines_size; i++)
    free (t->saved_lines[i]);
  free (t->saved_lines);
  pthread_cond_destroy (&t->met_all_expected);
  pthread_mutex_destroy (&t->met_all_expected_lock);
  free (t);
}

int main (void)
{
  hegel_run_test_n (test_tracer_thread, 1000);
  return 0;
}
