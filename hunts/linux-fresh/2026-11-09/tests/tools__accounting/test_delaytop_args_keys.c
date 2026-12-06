/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* delaytop: parse_args() and handle_keypress() against a model.
**
** Run 1 (parse_args): any sequence of options from the documented set, in
** short / attached / --long=val / --long val forms, with numbers in and
** out of range and junk values.  The model applies the usage text's rules
** in order: -d >= 1, -n >= 0, -p >= 1, -P >= 1 capped at 1000, -s names a
** field (non-empty), -M switches to memverbose and sorts by mem, -C keeps
** the path, -h prints usage and exits 0; the first violation exits 1.
** Properties: same exit (and code), and on success the same config.
**
** Run 2 (keys): after a parse with or without -M, any key sequence; the
** model: 'o' arms sort selection, the next key picks a field by its
** command letter if the current mode shows it, 'M' toggles between the
** default and memverbose modes and sorts by the first field of the new
** mode, 'q' / 'Q' quit.  Properties after every key: mode, sort field and
** running match.  (toggle_display_mode keeps its own static index starting
** at the default mode, so its idea of "the current mode" can differ from
** cfg.display_mode after -M.) */
#include "acct_fake.h"
#include "delaytop.c"
#undef main
#undef printf

/* the field table, in delaytop's order, as the model sees it */
struct mfield { const char *name; char cmd; int modes; };
static const struct mfield mfields[] = {
  { "cpu", 'c', MODE_DEFAULT }, { "blkio", 'i', MODE_DEFAULT }, { "irq", 'q', MODE_DEFAULT },
  { "mem", 'm', MODE_DEFAULT | MODE_MEMVERBOSE }, { "swapin", 's', MODE_MEMVERBOSE },
  { "freepages", 'r', MODE_MEMVERBOSE }, { "thrashing", 't', MODE_MEMVERBOSE },
  { "compact", 'p', MODE_MEMVERBOSE }, { "wpcopy", 'w', MODE_MEMVERBOSE },
};
#define NMF ((int) (sizeof mfields / sizeof mfields[0]))

struct mcfg {
  int delay, iterations, max_processes, once, pid, sort, exited, code;
  size_t mode;
  const char *container;
};

static int mfield_by_name (const char *n)
{
  int i;
  for (i = 0; i < NMF; i++)
    if (strcmp (mfields[i].name, n) == 0)
      return i;
  return -1;
}

static const char *const longnames[] = { "delay", "iterations", "pid", "once", "processes",
                                         "sort", "container", "memverbose", "help" };
static const char shorts[] = "dnpoPsCMh";

struct argvb { char *v[64]; int n; };

static void push (hegel_testcase *tc, struct argvb *a, const char *s)
{
  size_t l = strlen (s) + 1;
  char *p = hegel_alloc (tc, l);
  memcpy (p, s, l);
  if (a->n < 63)
    a->v[a->n++] = p;
}

static void draw_args (hegel_testcase *tc, struct argvb *a, struct mcfg *m)
{
  int nopt = hegel_draw_int (tc, 0, 6), i;
  memset (m, 0, sizeof *m);
  m->delay = 2; m->max_processes = 20; m->sort = 0; m->mode = MODE_DEFAULT;
  push (tc, a, "delaytop");
  for (i = 0; i < nopt; i++) {
    int o = hegel_draw_int (tc, 0, 8);
    char opt = shorts[o];
    int has_arg = strchr ("dnpPsC", opt) != NULL;
    char val[48] = "";
    char buf[96];
    int form = hegel_draw_int (tc, 0, 3);
    if (has_arg) {
      if (opt == 's') {
        int w = hegel_draw_int (tc, 0, NMF + 1);
        snprintf (val, sizeof val, "%s", w < NMF ? mfields[w].name : w == NMF ? "bogus" : "");
      } else if (opt == 'C') {
        snprintf (val, sizeof val, "/sys/fs/cgroup/g%d", hegel_draw_int (tc, 0, 99));
      } else {
        int shape = hegel_draw_int (tc, 0, 4);
        int v = hegel_draw_int (tc, -3, 3000);
        if (shape == 3) snprintf (val, sizeof val, "x%d", v);
        else if (shape == 4) snprintf (val, sizeof val, "%dz", v);
        else snprintf (val, sizeof val, "%d", v);
      }
    }
    if (!has_arg) {
      if (form & 1) { snprintf (buf, sizeof buf, "--%s", longnames[o]); push (tc, a, buf); }
      else { snprintf (buf, sizeof buf, "-%c", opt); push (tc, a, buf); }
    } else if (val[0] == '\0' && (form == 1 || form == 2)) {
      /* an empty value only exists as a separate argv entry */
      snprintf (buf, sizeof buf, "-%c", opt); push (tc, a, buf); push (tc, a, "");
    } else if (form == 0) {
      snprintf (buf, sizeof buf, "-%c", opt); push (tc, a, buf); push (tc, a, val);
    } else if (form == 1) {
      snprintf (buf, sizeof buf, "-%c%s", opt, val); push (tc, a, buf);
    } else if (form == 2) {
      snprintf (buf, sizeof buf, "--%s=%s", longnames[o], val); push (tc, a, buf);
    } else {
      snprintf (buf, sizeof buf, "--%s", longnames[o]); push (tc, a, buf); push (tc, a, val);
    }

    if (m->exited)
      continue;
    switch (opt) {
    case 'h': m->exited = 1; m->code = 0; break;
    case 'd': m->delay = atoi (val); if (m->delay < 1) { m->exited = 1; m->code = 1; } break;
    case 'n': m->iterations = atoi (val);
              if (m->iterations < 0) { m->exited = 1; m->code = 1; } break;
    case 'p': m->pid = atoi (val); if (m->pid < 1) { m->exited = 1; m->code = 1; } break;
    case 'o': m->once = 1; break;
    case 'P': m->max_processes = atoi (val);
              if (m->max_processes < 1) { m->exited = 1; m->code = 1; }
              else if (m->max_processes > MAX_TASKS) m->max_processes = MAX_TASKS;
              break;
    case 'C': m->container = a->v[a->n - 1] + (form == 2 ? strlen (longnames[o]) + 3
                                                        : form == 1 ? 2 : 0);
              break;
    case 's': if (val[0] == '\0' || mfield_by_name (val) < 0) { m->exited = 1; m->code = 1; }
              else m->sort = mfield_by_name (val);
              break;
    case 'M': m->mode = MODE_MEMVERBOSE; m->sort = mfield_by_name ("mem"); break;
    }
  }
  a->v[a->n] = NULL;
}

static int run_parse (struct argvb *a)
{
  acct_exit_armed = 1;
  optind = 0;                   /* full getopt reset */
  if (setjmp (acct_exit_jb) == 0) {
    parse_args (a->n, a->v);
    acct_exit_armed = 0;
    return 0;
  }
  acct_exit_armed = 0;
  return 1;
}

static void test_parse_args (hegel_testcase *tc)
{
  struct argvb a;
  struct mcfg m;
  int exited;
  char note[512];
  size_t used = 0;
  int i;

  memset (&a, 0, sizeof a);
  draw_args (tc, &a, &m);
  for (i = 0; i < a.n && used < sizeof note - 64; i++)
    used += (size_t) snprintf (note + used, sizeof note - used, "'%s' ", a.v[i]);
  hegel_note (tc, note);

  exited = run_parse (&a);
  HEGEL_ASSERT (exited == m.exited, "parse_args %s, the usage rules say it should %s",
                exited ? "exited" : "returned", m.exited ? "exit" : "return");
  if (exited) {
    HEGEL_ASSERT (acct_exit_code == m.code, "exit code %d, want %d", acct_exit_code, m.code);
    return;
  }
  HEGEL_ASSERT (cfg.delay == m.delay, "delay %d, want %d", cfg.delay, m.delay);
  HEGEL_ASSERT (cfg.iterations == m.iterations, "iterations %d, want %d", cfg.iterations,
                m.iterations);
  HEGEL_ASSERT (cfg.max_processes == m.max_processes, "max_processes %d, want %d",
                cfg.max_processes, m.max_processes);
  HEGEL_ASSERT (cfg.output_one_time == m.once, "once %d", cfg.output_one_time);
  HEGEL_ASSERT (cfg.monitor_pid == m.pid, "pid %d, want %d", cfg.monitor_pid, m.pid);
  HEGEL_ASSERT (cfg.display_mode == m.mode, "mode %zu, want %zu", cfg.display_mode, m.mode);
  HEGEL_ASSERT (cfg.sort_field == &sort_fields[m.sort], "sort field %s, want %s",
                get_name_by_field (cfg.sort_field), mfields[m.sort].name);
  if (m.container)
    HEGEL_ASSERT (cfg.container_path && strcmp (cfg.container_path, m.container) == 0,
                  "container '%s', want '%s'", cfg.container_path ? cfg.container_path : "(null)",
                  m.container);
  else
    HEGEL_ASSERT (cfg.container_path == NULL, "container set without -C");
  free (cfg.container_path);
  cfg.container_path = NULL;
}

static void test_keys (hegel_testcase *tc)
{
  static const char keys[] = "oMqQcimsrtpwx";
  char *argv_m[] = { (char *) "delaytop", (char *) "-M", NULL };
  char *argv_0[] = { (char *) "delaytop", NULL };
  int with_m = hegel_draw_int (tc, 0, 1);
  int nkeys = hegel_draw_int (tc, 1, 12), i;
  size_t mode;
  int sort, sel = 0, run = 1;

  optind = 0;
  acct_exit_armed = 0;
  parse_args (with_m ? 2 : 1, with_m ? argv_m : argv_0);
  mode = cfg.display_mode;
  sort = (int) (cfg.sort_field - sort_fields);
  sort_selected = 0;
  running = 1;
  hegel_note (tc, with_m ? "started with -M" : "started without -M");

  for (i = 0; i < nkeys; i++) {
    char ch = keys[hegel_draw_int (tc, 0, (int) sizeof keys - 2)];
    char note[48];
    snprintf (note, sizeof note, "key '%c'", ch);
    hegel_note (tc, note);
    handle_keypress (ch, &running);
    if (sel) {
      int f;
      for (f = 0; f < NMF; f++)
        if (mfields[f].cmd == ch)
          break;
      if (f < NMF && (mfields[f].modes & (int) mode))
        sort = f;
      sel = 0;
    } else if (ch == 'o') {
      sel = 1;
    } else if (ch == 'M') {
      int f;
      mode = mode == MODE_DEFAULT ? MODE_MEMVERBOSE : MODE_DEFAULT;
      for (f = 0; f < NMF; f++)
        if (mfields[f].modes & (int) mode) { sort = f; break; }
    } else if (ch == 'q' || ch == 'Q') {
      run = 0;
    }
    HEGEL_ASSERT (cfg.display_mode == mode, "after '%c': mode %zu, want %zu", ch,
                  cfg.display_mode, mode);
    HEGEL_ASSERT (cfg.sort_field == &sort_fields[sort], "after '%c': sorting by %s, want %s", ch,
                  get_name_by_field (cfg.sort_field), mfields[sort].name);
    HEGEL_ASSERT (running == run, "after '%c': running %d, want %d", ch, running, run);
    HEGEL_ASSERT (sort_selected == sel, "after '%c': sort selection %d, want %d", ch,
                  sort_selected, sel);
  }
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_parse_args, 1000);
  rc |= hegel_run_test_result_n (test_keys, 500);
  return rc;
}
