/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* cvs_harness.h — hegel-c glue for the reproduced drivers/media/i2c/cvs
** helpers: the run helper and a fresh device/context builder. */
#ifndef CVS_HARNESS_H
#define CVS_HARNESS_H

#include "hegel_c.h"
#include "cvs_repro.h"

/* a context wired to a fresh fake I2C device */
typedef struct {
  struct icvs       ctx;
  struct i2c_client client;
  struct kcvs_i2c   model;
} cvs_env;

static void cvs_env_init (cvs_env *e)
{
  memset (e, 0, sizeof *e);
  e->client.model = &e->model;
  e->ctx.i2c_client = &e->client;
  e->model.recv_force = -1;
  e->model.send_force = -1;
  e->model.recv_err = 0;
  e->model.send_err = 0;
  kcvs_warns = 0;
}

static void cvs_run (void (*fn) (hegel_testcase *), uint64_t n)
{
  hegel_run_options o;
  memset (&o, 0, sizeof o);
  o.test_cases = n;
  o.report_multiple = 1;
  if (hegel_run_test_with (fn, &o))
    exit (1);
}

#endif /* CVS_HARNESS_H */
