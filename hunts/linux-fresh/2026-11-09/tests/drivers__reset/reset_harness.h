/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Shared harness for drivers/reset: core.c (the reset controller framework)
** and reset-simple.c are #included into the test (shim/ first on the
** include path, real include/linux/reset*.h from the checkout).
**
** A fake reset controller (struct h_rc) keeps the hardware state of each
** line and counts the ops calls; its ops may be made to fail (drawn per
** call) or be absent.  A fake consumer (struct h_consumer) is a device
** whose fwnode lists "resets" = <provider, line> entries, and optionally
** "reset-names". */
#ifndef RESET_HARNESS_H
#define RESET_HARNESS_H

#include "reset_shim.h"

#include "drivers/reset/core.c"
#include "drivers/reset/reset-simple.c"

#define H_MAX_LINES 32

static hegel_testcase * h_tc;   /* the current case, for draws inside ops */

enum { H_ASSERTED = 1, H_DEASSERTED = 0 };

struct h_rc {
  struct reset_controller_dev rcdev;
  struct reset_control_ops ops;
  struct device dev;
  struct fwnode_handle fw;
  int line[H_MAX_LINES];         /* H_ASSERTED / H_DEASSERTED */
  int n_assert[H_MAX_LINES], n_deassert[H_MAX_LINES], n_reset[H_MAX_LINES];
  int calls;                     /* ops calls, all kinds */
  int last_call_id;
  /* failure injection: probability 1/den per call (0 = never) */
  int fail_assert, fail_deassert, fail_reset;
  int bad_id;                    /* ops called with id >= nr_resets */
};

static struct h_rc * h_rc_of (struct reset_controller_dev * rcdev)
{
  return container_of (rcdev, struct h_rc, rcdev);
}

static int h_should_fail (int den)
{
  return den > 0 && h_tc && hegel_draw_int (h_tc, 0, den - 1) == 0;
}

static int h_op_assert (struct reset_controller_dev * rcdev, unsigned long id)
{
  struct h_rc * r = h_rc_of (rcdev);
  r->calls++;
  r->last_call_id = (int) id;
  if (id >= rcdev->nr_resets || id >= H_MAX_LINES) { r->bad_id++; return -EINVAL; }
  if (h_should_fail (r->fail_assert))
    return -EIO;
  r->line[id] = H_ASSERTED;
  r->n_assert[id]++;
  return 0;
}

static int h_op_deassert (struct reset_controller_dev * rcdev, unsigned long id)
{
  struct h_rc * r = h_rc_of (rcdev);
  r->calls++;
  r->last_call_id = (int) id;
  if (id >= rcdev->nr_resets || id >= H_MAX_LINES) { r->bad_id++; return -EINVAL; }
  if (h_should_fail (r->fail_deassert))
    return -EIO;
  r->line[id] = H_DEASSERTED;
  r->n_deassert[id]++;
  return 0;
}

static int h_op_reset (struct reset_controller_dev * rcdev, unsigned long id)
{
  struct h_rc * r = h_rc_of (rcdev);
  r->calls++;
  r->last_call_id = (int) id;
  if (id >= rcdev->nr_resets || id >= H_MAX_LINES) { r->bad_id++; return -EINVAL; }
  if (h_should_fail (r->fail_reset))
    return -EIO;
  r->line[id] = H_DEASSERTED;     /* self-deasserting pulse */
  r->n_reset[id]++;
  return 0;
}

static int h_op_status (struct reset_controller_dev * rcdev, unsigned long id)
{
  struct h_rc * r = h_rc_of (rcdev);
  if (id >= rcdev->nr_resets || id >= H_MAX_LINES) { r->bad_id++; return -EINVAL; }
  return r->line[id] == H_ASSERTED;
}

/* Set up (not register) a fake controller with nr lines, all ops present,
** every line asserted. */
static void h_rc_init (struct h_rc * r, const char * name, unsigned int nr)
{
  memset (r, 0, sizeof *r);
  r->ops.assert = h_op_assert;
  r->ops.deassert = h_op_deassert;
  r->ops.reset = h_op_reset;
  r->ops.status = h_op_status;
  r->fw.name = name;
  r->dev.name = name;
  r->dev.fwnode = &r->fw;
  r->rcdev.ops = &r->ops;
  r->rcdev.dev = &r->dev;
  r->rcdev.nr_resets = nr;
  for (int i = 0; i < H_MAX_LINES; i++)
    r->line[i] = H_ASSERTED;
}

static void h_rc_register (struct h_rc * r)
{
  int ret = reset_controller_register (&r->rcdev);
  if (ret)
    hegel_health_fail ("reset_controller_register of the fake controller failed");
}

struct h_consumer {
  struct device dev;
  struct fwnode_handle fw;
};

static void h_consumer_init (struct h_consumer * c, const char * name)
{
  memset (c, 0, sizeof *c);
  c->fw.name = name;
  c->dev.name = name;
  c->dev.fwnode = &c->fw;
}

/* Append "resets" entry <prov line> (one cell), optionally named. */
static int h_consumer_add (struct h_consumer * c, struct h_rc * prov, unsigned int line,
                           const char * name)
{
  int i = c->fw.nres++;
  c->fw.res[i].prov = &prov->fw;
  c->fw.res[i].nargs = 1;
  c->fw.res[i].args[0] = line;
  if (name) {
    c->fw.names[i] = name;
    c->fw.nnames = i + 1;
  }
  return i;
}

static struct reset_control * h_get (struct h_consumer * c, int index, enum reset_control_flags fl)
{
  return __reset_control_get (&c->dev, NULL, index, fl);
}

/* the reset_control's private fields (core.c's struct is visible here) */
static int h_deassert_count (struct reset_control * r) { return atomic_read (&r->deassert_count); }
static int h_triggered_count (struct reset_control * r) { return atomic_read (&r->triggered_count); }

static const char * h_flags_name (enum reset_control_flags f)
{
  switch ((int) f) {
  case RESET_CONTROL_EXCLUSIVE:          return "EXCLUSIVE";
  case RESET_CONTROL_EXCLUSIVE_RELEASED: return "EXCLUSIVE_RELEASED";
  case RESET_CONTROL_SHARED:             return "SHARED";
  case RESET_CONTROL_OPTIONAL_EXCLUSIVE: return "OPTIONAL_EXCLUSIVE";
  case RESET_CONTROL_OPTIONAL_EXCLUSIVE_RELEASED: return "OPTIONAL_EXCLUSIVE_RELEASED";
  case RESET_CONTROL_OPTIONAL_SHARED:    return "OPTIONAL_SHARED";
  default:                               return "other";
  }
}

#endif /* RESET_HARNESS_H */
