/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* tee_stmm_efi.c's efivar operations (tee_set_variable, tee_get_variable,
** tee_get_next_variable, tee_query_variable_info) against an in-test
** model of a UEFI variable store, over the fake StandaloneMM.
**
** A random sequence of SetVariable / GetVariable / full enumeration /
** QueryVariableInfo on a few colliding names and two GUIDs, plus
** pre-existing read-only variables.  Properties (UEFI spec, Runtime
** Services "Variable Services"):
**  - SetVariable: SUCCESS stores (name, guid) -> (attr, data); size 0 or
**    attributes 0 deletes (NOT_FOUND if absent); a read-only variable
**    gives WRITE_PROTECTED and is unchanged;
**  - GetVariable: NOT_FOUND for absent; BUFFER_TOO_SMALL with *data_size
**    = needed size when the buffer is short (buffer untouched); otherwise
**    SUCCESS, exact data, *data_size, attributes; never writes past
**    *data_size bytes (exact-size heap buffer);
**  - GetNextVariableName from the empty name enumerates every variable
**    exactly once, resizing on BUFFER_TOO_SMALL, then NOT_FOUND;
**  - QueryVariableInfo passes the firmware's three values through;
**  - every communication buffer and shm is released after each call; the
**    messages are well formed (checked by the fake). */
#include "stmm_harness.h"

#define NNAMES 4
#define NAMELEN 16
#define MAXDATA 64

struct m_var { bool used; u32 attr; u8 data[MAXDATA]; size_t size; bool ro; };
static struct m_var model[2][NNAMES];
static u16 names[NNAMES][NAMELEN + 1];
static int canon[NNAMES];   /* first index holding the same name */

static int name_index (const u16 *nb, unsigned long ns)
{
  for (int k = 0; k < NNAMES; k++)
    if (ns == (h_u16len (names[k], NAMELEN) + 1) * 2 && !memcmp (nb, names[k], ns))
      return canon[k];
  return -1;
}

static void enumerate (hegel_testcase *tc)
{
  bool seen[2][NNAMES] = { { false } };
  unsigned long cap = (unsigned long) hegel_draw_int (tc, 2, 40) & ~1UL;
  u16 *nb = calloc (1, cap);
  efi_guid_t eg = h_guids[0];
  for (int guard = 0;; guard++) {
    HEGEL_ASSERT (guard < 100, "enumeration does not terminate");
    unsigned long ns = cap;
    efi_status_t got = tee_efivar_ops.get_next_variable (&ns, nb, &eg);
    if (got == EFI_NOT_FOUND)
      break;
    if (got == EFI_BUFFER_TOO_SMALL) {
      HEGEL_ASSERT (ns > cap, "BUFFER_TOO_SMALL with size %lu <= buffer %lu", ns, cap);
      u16 *bigger = calloc (1, ns);
      memcpy (bigger, nb, cap);
      free (nb);
      nb = bigger;
      cap = ns;
      continue;
    }
    HEGEL_ASSERT (got == EFI_SUCCESS, "GetNextVariableName: %s", h_status (got));
    HEGEL_ASSERT (ns <= cap && ns >= 2 && nb[ns / 2 - 1] == 0,
                  "returned name_size %lu (buffer %lu) is not a terminated name", ns, cap);
    int gi = !memcmp (&eg, &h_guids[0], sizeof eg) ? 0 : 1;
    int ni = name_index (nb, ns);
    HEGEL_ASSERT (ni >= 0, "enumerated a name never set");
    HEGEL_ASSERT (!seen[gi][ni], "variable (%d,%d) enumerated twice", gi, ni);
    seen[gi][ni] = true;
  }
  free (nb);
  for (int g = 0; g < 2; g++)
    for (int k = 0; k < NNAMES; k++)
      if (canon[k] == k)
        HEGEL_ASSERT (seen[g][k] == model[g][k].used, "variable (%d,%d) %s enumeration", g, k,
                      model[g][k].used ? "missing from" : "spurious in");
}

static void test_roundtrip (hegel_testcase *tc)
{
  h_reset ();
  memset (model, 0, sizeof model);
  int rc = h_probe ((size_t) hegel_draw_int (tc, 512, 4096));
  HEGEL_ASSERT (rc == 0, "probe failed: %d", rc);
  for (int i = 0; i < NNAMES; i++) {
    memset (names[i], 0, sizeof names[i]);
    h_draw_name (tc, names[i], NAMELEN);
    canon[i] = i;
    for (int j = 0; j < i; j++)
      if (!memcmp (names[j], names[i], sizeof names[i])) {
        canon[i] = canon[j];
        break;
      }
  }
  int nro = hegel_draw_int (tc, 0, 2);
  for (int k = 0; k < nro; k++) {
    int g = hegel_draw_int (tc, 0, 1), n = canon[hegel_draw_int (tc, 0, NNAMES - 1)];
    struct m_var *m = &model[g][n];
    m->used = m->ro = true;
    m->attr = 7;
    m->size = (size_t) hegel_draw_int (tc, 1, MAXDATA);
    for (size_t i = 0; i < m->size; i++)
      m->data[i] = (u8) (i * 7 + k);
    h_store_put (&h_guids[g], names[n], m->attr, m->data, m->size, true);
  }

  int steps = hegel_draw_int (tc, 1, 30);
  for (int s = 0; s < steps; s++) {
    int op = hegel_draw_int (tc, 0, 3);
    int g = hegel_draw_int (tc, 0, 1), n = canon[hegel_draw_int (tc, 0, NNAMES - 1)];
    struct m_var *m = &model[g][n];
    efi_guid_t guid = h_guids[g];
    char note[96];
    snprintf (note, sizeof note, "step %d op %d guid %d name %d", s, op, g, n);
    hegel_note (tc, note);
    if (op == 0) {                                    /* SetVariable */
      u32 attr = hegel_draw_int (tc, 0, 4) == 0 ? 0 : (u32) hegel_draw_int (tc, 1, 7);
      size_t size = (size_t) hegel_draw_int (tc, 0, MAXDATA);
      u8 *data = size ? hegel_alloc (tc, size) : NULL;
      for (size_t i = 0; i < size; i++)
        data[i] = (u8) hegel_draw_int (tc, 0, 255);
      efi_status_t want;
      if (m->used && m->ro)
        want = EFI_WRITE_PROTECTED;
      else if (size == 0 || attr == 0)
        want = m->used ? EFI_SUCCESS : EFI_NOT_FOUND;
      else
        want = EFI_SUCCESS;
      efi_status_t got = tee_efivar_ops.set_variable (names[n], &guid, attr, size, data);
      HEGEL_ASSERT (got == want, "SetVariable: %s, expected %s", h_status (got),
                    h_status (want));
      if (want == EFI_SUCCESS) {
        if (size == 0 || attr == 0) {
          m->used = false;
        } else {
          m->used = true; m->attr = attr; m->size = size; memcpy (m->data, data, size);
        }
      }
    } else if (op == 1) {                             /* GetVariable */
      unsigned long bsz = (unsigned long) hegel_draw_int (tc, 0, MAXDATA + 8);
      u8 *buf = malloc (bsz ? bsz : 1);
      memset (buf, 0xa5, bsz ? bsz : 1);
      unsigned long dsz = bsz;
      u32 attr = 0xdead;
      bool want_attr = hegel_draw_bool (tc);
      efi_status_t got = tee_efivar_ops.get_variable (names[n], &guid,
                                                      want_attr ? &attr : NULL, &dsz, buf);
      if (!m->used) {
        HEGEL_ASSERT (got == EFI_NOT_FOUND, "GetVariable of absent: %s", h_status (got));
      } else if (m->size > bsz) {
        HEGEL_ASSERT (got == EFI_BUFFER_TOO_SMALL && dsz == m->size,
                      "GetVariable short buffer %lu for %zu: %s, size %lu", bsz, m->size,
                      h_status (got), dsz);
        for (unsigned long i = 0; i < bsz; i++)
          HEGEL_ASSERT (buf[i] == 0xa5, "short-buffer GetVariable wrote byte %lu", i);
      } else {
        HEGEL_ASSERT (got == EFI_SUCCESS, "GetVariable: %s", h_status (got));
        HEGEL_ASSERT (dsz == m->size && !memcmp (buf, m->data, m->size),
                      "GetVariable data mismatch (size %lu vs %zu)", dsz, m->size);
        if (want_attr)
          HEGEL_ASSERT (attr == m->attr, "attributes 0x%x, expected 0x%x", attr, m->attr);
      }
      free (buf);
    } else if (op == 2) {
      enumerate (tc);
    } else {                                          /* QueryVariableInfo */
      for (int k = 0; k < 3; k++)
        h_fw_query[k] = hegel_draw_u64 (tc, 0, UINT64_MAX);
      u64 a = 1, b = 2, c = 3;
      efi_status_t got = tee_efivar_ops.query_variable_info (7, &a, &b, &c);
      HEGEL_ASSERT (got == EFI_SUCCESS && a == h_fw_query[0] && b == h_fw_query[1]
                      && c == h_fw_query[2], "QueryVariableInfo: %s", h_status (got));
    }
    HEGEL_ASSERT (h_live_allocs () == 0 && !h_shm_live, "communication buffer leaked");
  }
}

int main (void)
{
  hegel_run_test_n (test_roundtrip, 1000);
  return 0;
}
