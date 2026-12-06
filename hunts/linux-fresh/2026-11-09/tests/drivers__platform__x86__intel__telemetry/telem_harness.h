/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* Shared harness for the Intel SoC telemetry tests.
**
** Compiles drivers/platform/x86/intel/telemetry/{core,pltdrv,debugfs}.c
** from the kernel checkout into one translation unit (the three files'
** same-named static module init/exit functions are renamed with #define
** around each #include), and mocks the hardware they talk to:
**   - P-Unit IPC (PSS unit): TELE_INFO, EVENT_CTRL, TRACE_CTRL registers
**     and 28 event slots written by WRITE_TELE_EVENT;
**   - SCU IPC (IOSS unit, command 0xeb): the same registers, event slots
**     written with a 3-byte payload (evt_id|enable) << 8 | slot;
**   - two SSRAM windows (timestamp, start time, 28 counters), read with
**     readq through an optional hook that can play a firmware update;
**   - PMC GCR S0ix residency registers.
** Any IPC can be made to fail (per call, by plan). */
#ifndef TELEM_HARNESS_H
#define TELEM_HARNESS_H

#include "kshim.h"

#define telemetry_module_init telemetry_core_module_init
#define telemetry_module_exit telemetry_core_module_exit
#include KTELEM_CORE_C
#undef telemetry_module_init
#undef telemetry_module_exit
#undef DRIVER_NAME

#define telemetry_module_init telemetry_plt_module_init
#define telemetry_module_exit telemetry_plt_module_exit
#include KTELEM_PLTDRV_C
#undef telemetry_module_init
#undef telemetry_module_exit
#undef DRIVER_NAME
#undef DRIVER_VERSION

#include KTELEM_DEBUGFS_C

/* ---------------- mock hardware ---------------- */
#define NSLOT TELEM_MAX_EVENTS_SRAM
#define SRAM_WORDS (2 + NSLOT)

struct mock_unit {
  u32  info;               /* TELE_INFO register */
  u32  event_ctrl;
  u32  trace_ctrl;
  u32  slot[NSLOT];        /* evt_id | enable, as written per slot */
  bool slot_written[NSLOT];
  int  bad_slot_writes;    /* writes to a slot index >= NSLOT */
  u32  ctrl_log[32];       /* every EVENT_CTRL write, in order */
  int  n_ctrl_log;
  u64  sram[SRAM_WORDS];   /* timestamp, start_time, events[] */
  /* failure plans: bit n set -> the n-th call of that kind fails */
  u64  fail_evt_write;  int n_evt_write;
  u64  fail_ctrl_write; int n_ctrl_write;
  bool fail_ctrl_read, fail_info_read, fail_trace_read, fail_trace_write;
};
static struct mock_unit mock_pss, mock_ioss;
static int mock_unknown_cmds;

static int mock_evt_write (struct mock_unit * u, u32 slot, u32 val)
{
  int n = u->n_evt_write++;
  if (n < 64 && (u->fail_evt_write >> n) & 1)
    return -EIO;
  if (slot >= NSLOT) { u->bad_slot_writes++; return 0; }
  u->slot[slot] = val;
  u->slot_written[slot] = true;
  return 0;
}

static int mock_ctrl_write (struct mock_unit * u, u32 val)
{
  int n = u->n_ctrl_write++;
  if (n < 64 && (u->fail_ctrl_write >> n) & 1)
    return -EIO;
  u->event_ctrl = val;
  if (u->n_ctrl_log < 32) u->ctrl_log[u->n_ctrl_log++] = val;
  return 0;
}

int intel_punit_ipc_command (u32 cmd, u32 para1, u32 para2, u32 * in, u32 * out)
{
  struct mock_unit * u = &mock_pss;
  (void) para2;
  switch (cmd) {
  case IPC_PUNIT_BIOS_READ_TELE_INFO:
    if (u->fail_info_read) return -EIO;
    *out = u->info; return 0;
  case IPC_PUNIT_BIOS_READ_TELE_EVENT_CTRL:
    if (u->fail_ctrl_read) return -EIO;
    *out = u->event_ctrl; return 0;
  case IPC_PUNIT_BIOS_WRITE_TELE_EVENT_CTRL:
    return mock_ctrl_write (u, *in);
  case IPC_PUNIT_BIOS_READ_TELE_TRACE_CTRL:
    if (u->fail_trace_read) return -EIO;
    *out = u->trace_ctrl; return 0;
  case IPC_PUNIT_BIOS_WRITE_TELE_TRACE_CTRL:
    if (u->fail_trace_write) return -EIO;
    u->trace_ctrl = *in; return 0;
  case IPC_PUNIT_BIOS_WRITE_TELE_EVENT:
    return mock_evt_write (u, para1, *in);
  default:
    mock_unknown_cmds++;
    return -EINVAL;
  }
}

static u32 mock_get32 (const void * p, size_t len)
{
  u8 b[4] = { 0, 0, 0, 0 };
  memcpy (b, p, len < 4 ? len : 4);
  return (u32) b[0] | ((u32) b[1] << 8) | ((u32) b[2] << 16) | ((u32) b[3] << 24);
}
static void mock_put32 (void * p, size_t len, u32 v)
{
  u8 b[4] = { (u8) v, (u8) (v >> 8), (u8) (v >> 16), (u8) (v >> 24) };
  memcpy (p, b, len < 4 ? len : 4);
}

int intel_scu_ipc_dev_command_with_size (struct intel_scu_ipc_dev * scu, int cmd, int sub,
                                         const void * in, size_t inlen, size_t size,
                                         void * out, size_t outlen)
{
  struct mock_unit * u = &mock_ioss;
  (void) scu; (void) size;
  if (cmd != IOSS_TELEM) { mock_unknown_cmds++; return -EINVAL; }
  switch (sub) {
  case IOSS_TELEM_INFO_READ:
    if (u->fail_info_read) return -EIO;
    mock_put32 (out, outlen, u->info); return 0;
  case IOSS_TELEM_EVENT_CTL_READ:
    if (u->fail_ctrl_read) return -EIO;
    mock_put32 (out, outlen, u->event_ctrl); return 0;
  case IOSS_TELEM_EVENT_CTL_WRITE:
    return mock_ctrl_write (u, mock_get32 (in, inlen));
  case IOSS_TELEM_TRACE_CTL_READ:
    if (u->fail_trace_read) return -EIO;
    mock_put32 (out, outlen, u->trace_ctrl); return 0;
  case IOSS_TELEM_TRACE_CTL_WRITE:
    if (u->fail_trace_write) return -EIO;
    u->trace_ctrl = mock_get32 (in, inlen); return 0;
  case IOSS_TELEM_EVENT_WRITE: {
    if (inlen != IOSS_TELEM_EVT_WRITE_SIZE) { mock_unknown_cmds++; return -EINVAL; }
    u32 payload = mock_get32 (in, inlen);
    return mock_evt_write (u, payload & 0xff, payload >> 8);
  }
  default:
    mock_unknown_cmds++;
    return -EINVAL;
  }
}

/* SSRAM: readq hook.  mock_readq_hook, when set, sees (unit, word, nth
** read) before the value is returned and may change the SSRAM. */
static void (*mock_readq_hook) (struct mock_unit * u, int word, int nth);
static int mock_readq_count;
static int mock_readq_oob;

u64 shim_readq (const volatile void * addr)
{
  const volatile u8 * a = addr;
  struct mock_unit * u = NULL;
  if (a >= (const volatile u8 *) mock_pss.sram &&
      a < (const volatile u8 *) (mock_pss.sram + SRAM_WORDS)) u = &mock_pss;
  else if (a >= (const volatile u8 *) mock_ioss.sram &&
           a < (const volatile u8 *) (mock_ioss.sram + SRAM_WORDS)) u = &mock_ioss;
  if (!u) { mock_readq_oob++; return 0; }
  ptrdiff_t off = a - (const volatile u8 *) u->sram;
  if (off % 8) { mock_readq_oob++; return 0; }
  int word = (int) (off / 8);
  if (mock_readq_hook) mock_readq_hook (u, word, mock_readq_count);
  mock_readq_count++;
  return u->sram[word];
}

static bool mock_ioremap_fail[2];
void * devm_platform_ioremap_resource (struct platform_device * pdev, unsigned int index)
{
  (void) pdev;
  if (index > 1) return ERR_PTR (-EINVAL);
  if (mock_ioremap_fail[index]) return ERR_PTR (-ENOMEM);
  return index == 0 ? (void *) mock_pss.sram : (void *) mock_ioss.sram;
}

static int mock_scu_token;
static bool mock_scu_missing;
struct intel_scu_ipc_dev * devm_intel_scu_ipc_dev_get (struct device * dev)
{
  (void) dev;
  return mock_scu_missing ? NULL : (struct intel_scu_ipc_dev *) &mock_scu_token;
}

/* PMC GCR */
static u64 mock_gcr_shlw, mock_gcr_deep, mock_s0ix_counter;
static bool mock_gcr_fail;
int intel_pmc_gcr_read64 (struct intel_pmc_dev * pmc, u32 offset, u64 * data)
{
  (void) pmc;
  if (mock_gcr_fail) return -EIO;
  if (offset == PMC_GCR_TELEM_SHLW_S0IX_REG) { *data = mock_gcr_shlw; return 0; }
  if (offset == PMC_GCR_TELEM_DEEP_S0IX_REG) { *data = mock_gcr_deep; return 0; }
  return -EINVAL;
}
int intel_pmc_gcr_update (struct intel_pmc_dev * pmc, u32 offset, u32 mask, u32 val)
{ (void) pmc; (void) offset; (void) mask; (void) val; return 0; }
int intel_pmc_s0ix_counter_read (struct intel_pmc_dev * pmc, u64 * data)
{ (void) pmc; *data = mock_s0ix_counter; return 0; }

static struct intel_pmc_dev mock_pmc;
static struct device mock_pmc_device = { .driver_data = &mock_pmc, .name = "pmc" };
static struct platform_device mock_pdev = { .dev = { .parent = &mock_pmc_device,
                                                     .name = "telemetry" } };

/* ---------------- helpers ---------------- */

/* TELE_INFO: SRAM events in bits 15:8, event regs in 7:0, plus period
** fields (TELEM_MIN_PERIOD 22:16, TELEM_MAX_PERIOD 30:24). */
static u32 mock_info (u32 sram_evts, u32 regs, u32 minp, u32 maxp)
{
  return (regs & 0xff) | ((sram_evts & 0xff) << 8) | ((minp & 0x7f) << 16) |
         ((maxp & 0x7f) << 24);
}

static void mock_default_hw (void)
{
  mock_pss.info = mock_info (NSLOT, NSLOT, 1, 0x7f);
  mock_ioss.info = mock_info (NSLOT, NSLOT, 1, 0x7f);
}

/* Draw the optional failure plans for event-slot writes (sparse). */
static u64 draw_fail_plan (hegel_testcase * tc, int nbits)
{
  u64 plan = 0;
  if (hegel_draw_int (tc, 0, 2) != 0)
    return 0;
  int n = hegel_draw_int (tc, 1, 3);
  for (int i = 0; i < n; i++)
    plan |= 1ULL << hegel_draw_int (tc, 0, nbits - 1);
  return plan;
}

static int popcount_below (u64 plan, int n)
{
  int c = 0;
  for (int i = 0; i < n && i < 64; i++) c += (plan >> i) & 1;
  return c;
}

/* Bring the drivers up: core init, platform probe; returns probe result. */
static int bring_up (void)
{
  telemetry_core_module_init ();
  return telemetry_pltdrv_probe (&mock_pdev);
}

/* Draw a platform (APL / GLK), register contents and, optionally, sparse
** failures of the event-slot writes during setup; then bring up.  The
** caller asserts on the result. */
static int draw_and_bring_up (hegel_testcase * tc, bool evt_failures)
{
  char note[160];
  mock_default_hw ();
  shim_cpu_vfm = hegel_draw_bool (tc) ? INTEL_ATOM_GOLDMONT_PLUS : INTEL_ATOM_GOLDMONT;
  mock_pss.event_ctrl = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  mock_ioss.event_ctrl = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  mock_pss.trace_ctrl = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  mock_ioss.trace_ctrl = (u32) hegel_draw_u64 (tc, 0, 0xffffffffu);
  if (evt_failures) {
    mock_pss.fail_evt_write = draw_fail_plan (tc, TELEM_MAX_OS_ALLOCATED_EVENTS);
    mock_ioss.fail_evt_write = draw_fail_plan (tc, TELEM_MAX_OS_ALLOCATED_EVENTS);
  }
  snprintf (note, sizeof note, "%s, pss evt-write failures %#llx, ioss %#llx",
            shim_cpu_vfm == INTEL_ATOM_GOLDMONT ? "APL" : "GLK",
            (unsigned long long) mock_pss.fail_evt_write,
            (unsigned long long) mock_ioss.fail_evt_write);
  hegel_note (tc, note);
  return bring_up ();
}

/* Fill both SSRAM windows: nonzero timestamp, counters that name their
** slot in the top bits (slot+1) << 48, random low bits. */
static void draw_sram (hegel_testcase * tc)
{
  struct mock_unit * us[2] = { &mock_pss, &mock_ioss };
  for (int k = 0; k < 2; k++) {
    us[k]->sram[0] = hegel_draw_u64 (tc, 1, UINT64_MAX >> 1);
    us[k]->sram[1] = hegel_draw_u64 (tc, 0, UINT64_MAX >> 1);
    for (int s = 0; s < NSLOT; s++)
      us[k]->sram[2 + s] = ((u64) (s + 1) << 48) |
                           hegel_draw_u64 (tc, 0, (1ULL << 40) - 1);
  }
}

/* The hardware slot configured with event id `id`, or -1. */
static int mock_slot_of (struct mock_unit * u, u32 id)
{
  for (int s = 0; s < NSLOT; s++)
    if (u->slot_written[s] && (u->slot[s] & ~(u32) TELEM_EVENT_ENABLE) == id)
      return s;
  return -1;
}

static void check_no_misuse (void)
{
  HEGEL_ASSERT (shim_mutex_imbalance == 0, "mutex imbalance (%d)", shim_mutex_imbalance);
  HEGEL_ASSERT (mock_unknown_cmds == 0, "%d unknown/ill-formed IPC commands", mock_unknown_cmds);
  HEGEL_ASSERT (mock_readq_oob == 0, "%d readq outside the SSRAM windows", mock_readq_oob);
  HEGEL_ASSERT (mock_pss.bad_slot_writes == 0 && mock_ioss.bad_slot_writes == 0,
                "event written to a slot >= %d (pss %d, ioss %d)", NSLOT,
                mock_pss.bad_slot_writes, mock_ioss.bad_slot_writes);
}

static struct mock_unit * mock_of (enum telemetry_unit unit)
{
  return unit == TELEM_PSS ? &mock_pss : &mock_ioss;
}
static struct telemetry_unit_config * cfg_of (enum telemetry_unit unit)
{
  return unit == TELEM_PSS ? &telm_conf->pss_config : &telm_conf->ioss_config;
}

/* Stack painting, so that uninitialized locals of the code under test
** show up as 0xA5A5... instead of whatever happened to be there. */
__attribute__ ((noinline)) static void paint_stack (void)
{
  volatile u8 area[32768];
  for (size_t i = 0; i < sizeof area; i++) area[i] = 0xA5;
  __asm__ volatile ("" : : "r" (area) : "memory");
}

#endif /* TELEM_HARNESS_H */
