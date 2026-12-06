/* SPDX-License-Identifier: GPL-2.0
 *
 * Modification notice (not upstream): the three functions below are copied
 * verbatim, or reduced to their self-contained logic, from the perf TUI
 * browser sources in the Linux kernel tree v7.4-rc2, so they can be compiled
 * and property-tested in userspace.  Their quoted relative #includes
 * ("../../util/util.h", ...) resolve against the full perf build tree and
 * cannot be satisfied in isolation, so #include-ing the .c is not possible
 * here; the logic is reproduced rather than linked.  No behaviour is changed.
 *
 * SPDX-FileCopyrightText: upstream perf contributors (see the files named)
 *
 *   attr_to_script         -- tools/perf/ui/browsers/scripts.c   (verbatim)
 *   perf_hdr__split_argv   -- the argv-splitting logic inside
 *                             tui__header_window, tools/perf/ui/browsers/header.c
 *                             (extracted into a function; logic unchanged)
 *   argv_write_select      -- the offset/pointer selection inside
 *                             ui_browser__argv_write, header.c (logic unchanged)
 *
 * Part of the hegel-c fresh-hunt harness.  The hegel-c harness files around it
 * are MIT (see hegel/LICENSE); these reproduced functions keep their GPL-2.0.
 */
#ifndef PERF_REPRO_H
#define PERF_REPRO_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---- from tools/include/uapi/linux/perf_event.h (values, v7.4-rc2) ---- */
#define PERF_FORMAT_GROUP         (1U << 3)
#define PERF_SAMPLE_BRANCH_STACK  (1U << 11)
#define PERF_SAMPLE_REGS_USER     (1U << 12)
#define PERF_SAMPLE_REGS_INTR     (1U << 18)
#define PERF_SAMPLE_PHYS_ADDR     (1U << 19)

/* The two attr fields attr_to_script reads. */
struct perf_event_attr_min {
  uint64_t read_format;
  uint64_t sample_type;
};

/* scripts.c: builds a perf-script "-F" fragment into extra_format[256]. */
static void attr_to_script(char *extra_format, struct perf_event_attr_min *attr)
{
  extra_format[0] = 0;
  if (attr->read_format & PERF_FORMAT_GROUP)
    strcat(extra_format, " -F +metric");
  if (attr->sample_type & PERF_SAMPLE_BRANCH_STACK)
    strcat(extra_format, " -F +brstackinsn --xed");
  if (attr->sample_type & PERF_SAMPLE_REGS_INTR)
    strcat(extra_format, " -F +iregs");
  if (attr->sample_type & PERF_SAMPLE_REGS_USER)
    strcat(extra_format, " -F +uregs");
  if (attr->sample_type & PERF_SAMPLE_PHYS_ADDR)
    strcat(extra_format, " -F +phys_addr");
}

/* header.c tui__header_window: ptr is the NUL-terminated memstream buffer;
** argc is the number of '\n' in it.  Returns argv (caller frees), sets *out_i
** to the loop counter the original BUG_ON(i != argc + 1) checks.  '\n's are
** turned into '\0' in place, as upstream does. */
static char **perf_hdr__split_argv(char *ptr, int *out_argc, int *out_i)
{
  int i, argc = 0;
  char *pos;
  char **argv;

  for (pos = ptr, argc = 0; (pos = strchr(pos, '\n')) != NULL; pos++)
    argc++;

  argv = calloc(argc + 1, sizeof(*argv));
  if (argv == NULL) {
    *out_argc = argc;
    *out_i = -1;
    return NULL;
  }

  argv[0] = pos = ptr;
  for (i = 1; (pos = strchr(pos, '\n')) != NULL; i++) {
    *pos++ = '\0';
    argv[i] = pos;
  }
  *out_argc = argc;
  *out_i = i;        /* upstream asserts i == argc + 1 here */
  return argv;
}

/* header.c ui_browser__argv_write: given the entry string and the horizontal
** offset (browser->priv), returns the pointer that is handed to
** ui_browser__write_nstring.  `empty` stands for the static " " upstream uses. */
static const char *argv_write_select(const char *str, unsigned long offset,
                                     const char *empty)
{
  if (offset >= strlen(str))
    return empty;
  return str + offset;
}

/* scripts.c SCRIPT_FULLPATH_LEN and the custom-perf branch of list_scripts:
**   char script_name[SCRIPT_FULLPATH_LEN];     // 256
**   char script_args[50];                       // filled by the input window
**   ... sprintf(script_name, "%s script %s", perf, script_args);
** where `perf` is perf_exe(pbuf, sizeof pbuf) with char pbuf[256], i.e. up to
** 255 bytes.  Reproduced as a function writing into a caller-sized buffer so
** the overflow is observable; logic (the unbounded sprintf) unchanged. */
#define SCRIPT_FULLPATH_LEN 256
static void list_scripts_custom_sprintf(char *script_name, const char *perf,
                                        const char *script_args)
{
  sprintf(script_name, "%s script %s", perf, script_args);
}

#endif /* PERF_REPRO_H */
