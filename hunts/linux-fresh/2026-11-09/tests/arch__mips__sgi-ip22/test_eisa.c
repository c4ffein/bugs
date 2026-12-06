/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */
/* arch/mips/sgi-ip22/ip22-eisa.c: EISA slot ID decoding, bus init, and the
** EISA cascade interrupt handler.
**
** Properties:
**   decode_eisa_sig (round-trip against the EISA compressed-ID format):
**     - NULL iff bit 7 of the first ID byte is set, after reading only it;
**     - otherwise a 7-character string: three letters '@' + 5-bit code and
**       four upper-case hex digits; re-encoding the letters gives back the
**       15 low bits of bytes 0..1 and parsing the hex gives bytes 2..3.
**   ip22_eisa_init:
**     - without SGIMC_SYSID_EPRESENT: returns 1, touches no port, no IRQ;
**     - with it: returns 0, sets EISA_bus, probes slots 1..4 at
**       0x1000 * slot + 0xC80, logs each detected slot's decoded ID and the
**       number of detected cards, initialises the i8259s once and requests
**       SGI_EISA_IRQ with ip22_eisa_intr.
**   ip22_eisa_intr: an acknowledged vector < 16 is dispatched with do_IRQ and
**     IRQ_HANDLED, nothing written; anything else is not dispatched, returns
**     IRQ_NONE and sends a non-specific EOI (0x20) to both 8259s. */
#include <kshim.h>
#include "arch/mips/sgi-ip22/ip22-eisa.c"

struct sgimc_regs  sim_mc;
struct sgimc_regs *sgimc = &sim_mc;
struct sgioc_regs  sim_ioc;
struct sgioc_regs *sgioc = &sim_ioc;

static u8 slot_id[5][4];               /* slots 1..4 */
static int inb_calls, outb_calls, outl_calls, eoi1, eoi2, bad_port;
static u8 ack_vector;

static u8 sim_inb (unsigned long port)
{
  inb_calls++;
  if (port == EIU_INTRPT_ACK)
    return ack_vector;
  if (port == EISA_DMA1_STATUS || port == EISA_DMA2_STATUS)
    return 0;
  if (port >= 0x1000 && (port & 0xfff) >= EISA_VENDOR_ID_OFFSET
      && (port & 0xfff) < EISA_VENDOR_ID_OFFSET + 4 && port / 0x1000 <= 4)
    return slot_id[port / 0x1000][(port & 0xfff) - EISA_VENDOR_ID_OFFSET];
  bad_port++;
  return 0xff;
}
static void sim_outb (u8 v, unsigned long port)
{
  outb_calls++;
  if (port == EISA_INT1_CTRL && v == 0x20) eoi1++;
  if (port == EISA_INT2_CTRL && v == 0x20) eoi2++;
}
static void sim_outl (u32 v, unsigned long port) { outl_calls++; }

static void reset (void)
{
  inb_calls = outb_calls = outl_calls = eoi1 = eoi2 = bad_port = 0;
  kshim_inb_hook = sim_inb;
  kshim_outb_hook = sim_outb;
  kshim_outl_hook = sim_outl;
  kshim_loglen = 0;
  kshim_log[0] = 0;
  kshim_request_irq_calls = 0;
  kshim_irq_handler = NULL;
  kshim_do_irq_calls = 0;
  kshim_i8259_inits = 0;
  EISA_bus = 0;
}

/* Spec decode, written from the EISA compressed-ID layout. */
static int spec_letters_ok (const char *s, const u8 *b)
{
  unsigned code = 0;
  int i;
  for (i = 0; i < 3; i++) {
    if (s[i] < '@' || s[i] > '_')
      return 0;
    code = (code << 5) | (unsigned) (s[i] - '@');
  }
  return code == ((((unsigned) b[0] << 8) | b[1]) & 0x7fff);
}

static void test_decode (hegel_testcase *tc)
{
  u8 *b;
  char *s;
  int i, slot;
  char note[64];

  reset ();
  slot = hegel_draw_int (tc, 1, 4);
  b = slot_id[slot];
  for (i = 0; i < 4; i++)
    b[i] = (u8) hegel_draw_int (tc, 0, 255);
  snprintf (note, sizeof note, "slot %d id bytes %02x %02x %02x %02x", slot, b[0], b[1], b[2],
            b[3]);
  hegel_note (tc, note);

  s = decode_eisa_sig (0x1000UL * slot + EISA_VENDOR_ID_OFFSET);
  if (b[0] & 0x80) {
    HEGEL_ASSERT (s == NULL, "bit 7 set but decoded '%s'", s);
    HEGEL_ASSERT (inb_calls == 1, "%d ports read for an empty slot", inb_calls);
    return;
  }
  HEGEL_ASSERT (s != NULL, "valid id not decoded");
  HEGEL_ASSERT (strlen (s) == 7, "decoded '%s' has length %zu", s, strlen (s));
  HEGEL_ASSERT (spec_letters_ok (s, b), "letters '%.3s' do not encode %02x%02x", s, b[0], b[1]);
  {
    unsigned rev = 0;
    for (i = 3; i < 7; i++) {
      char c = s[i];
      HEGEL_ASSERT ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'), "bad hex digit '%c'", c);
      rev = (rev << 4) | (unsigned) (c <= '9' ? c - '0' : c - 'A' + 10);
    }
    HEGEL_ASSERT (rev == (((unsigned) b[2] << 8) | b[3]), "revision %04x from bytes %02x%02x",
                  rev, b[2], b[3]);
  }
  HEGEL_ASSERT (bad_port == 0, "read an unexpected port");
}

static void test_init (hegel_testcase *tc)
{
  int present, slot, i, rc, want_cards = 0;
  char want[64];

  reset ();
  sim_mc.systemid = (u32) hegel_draw_i64 (tc, 0, 0xffffffffLL);
  present = (sim_mc.systemid & SGIMC_SYSID_EPRESENT) != 0;
  for (slot = 1; slot <= 4; slot++) {
    for (i = 0; i < 4; i++)
      slot_id[slot][i] = (u8) hegel_draw_int (tc, 0, 255);
    if (!(slot_id[slot][0] & 0x80))
      want_cards++;
  }
  rc = ip22_eisa_init ();
  if (!present) {
    HEGEL_ASSERT (rc == 1, "absent bus: rc %d", rc);
    HEGEL_ASSERT (inb_calls == 0 && outb_calls == 0 && outl_calls == 0,
                  "absent bus: port I/O happened");
    HEGEL_ASSERT (kshim_request_irq_calls == 0 && EISA_bus == 0, "absent bus: IRQ/EISA_bus set");
    return;
  }
  HEGEL_ASSERT (rc == 0, "rc %d", rc);
  HEGEL_ASSERT (EISA_bus == 1, "EISA_bus not set");
  HEGEL_ASSERT (kshim_i8259_inits == 1, "i8259 init %d times", kshim_i8259_inits);
  HEGEL_ASSERT (kshim_request_irq_calls == 1 && kshim_irq_number == SGI_EISA_IRQ
                && kshim_irq_handler == ip22_eisa_intr, "EISA cascade IRQ not requested");
  HEGEL_ASSERT (bad_port == 0, "read an unexpected port");
  snprintf (want, sizeof want, "EISA: Detected %d card", want_cards);
  HEGEL_ASSERT (strstr (kshim_log, want) != NULL, "log lacks '%s':\n%s", want, kshim_log);
  for (slot = 1; slot <= 4; slot++) {
    char line[64];
    u8 *b = slot_id[slot];
    if (b[0] & 0x80)
      continue;
    snprintf (line, sizeof line, "EISA: slot %d : %c%c%c%04X detected.", slot,
              '@' + ((b[0] >> 2) & 0x1f), '@' + (((b[0] & 3) << 3) | (b[1] >> 5)),
              '@' + (b[1] & 0x1f), ((unsigned) b[2] << 8) | b[3]);
    HEGEL_ASSERT (strstr (kshim_log, line) != NULL, "log lacks '%s'", line);
  }
}

static void test_intr (hegel_testcase *tc)
{
  irqreturn_t r;

  reset ();
  ack_vector = (u8) hegel_draw_int (tc, 0, 255);
  r = ip22_eisa_intr (SGI_EISA_IRQ, NULL);
  if (ack_vector < EISA_MAX_IRQ) {
    HEGEL_ASSERT (r == IRQ_HANDLED, "vector %u: not handled", ack_vector);
    HEGEL_ASSERT (kshim_do_irq_calls == 1 && kshim_do_irq_last == ack_vector,
                  "vector %u: do_IRQ calls %d last %u", ack_vector, kshim_do_irq_calls,
                  kshim_do_irq_last);
    HEGEL_ASSERT (outb_calls == 0, "vector %u: wrote ports", ack_vector);
  } else {
    HEGEL_ASSERT (r == IRQ_NONE, "bad vector %u: returned %d", ack_vector, (int) r);
    HEGEL_ASSERT (kshim_do_irq_calls == 0, "bad vector %u dispatched", ack_vector);
    HEGEL_ASSERT (eoi1 == 1 && eoi2 == 1, "bad vector %u: EOIs %d/%d", ack_vector, eoi1, eoi2);
  }
  HEGEL_ASSERT (bad_port == 0, "read an unexpected port");
}

int main (void)
{
  int rc = 0;
  rc |= hegel_run_test_result_n (test_decode, 1000);
  rc |= hegel_run_test_result_n (test_init, 500);
  rc |= hegel_run_test_result_n (test_intr, 300);
  return rc;
}
