/* SPDX-License-Identifier: MIT
** Copyright (c) 2026 c4ffein
** Part of hegel-c — see hegel/LICENSE for terms. */

/* Whole-program model of main() against a driver + firmware fake.
**
** Driver: the node returns req_buf_size (drawn, >= the struct), every ioctl
** must carry length == req_buf_size and copies that many bytes in and out
** (dell-smbios-wmi.c).  Firmware: CAPSULE_EN_TOKEN / CAPSULE_DIS_TOKEN each
** present or not, at distinct locations, each with a current setting;
** TOKEN_READ returns the setting in output[1], TOKEN_WRITE stores input[1].
**
** Property (main()'s comment: "activate UEFI capsule token if disabled"):
**   a TOKEN_WRITE is issued  iff  CAPSULE_DIS_TOKEN exists and is active
**   (its current setting == its sysfs value); any write targets
**   CAPSULE_EN_TOKEN's location; main returns 0 when nothing failed;
**   no memory error anywhere (ASan).
**
** query_token() returns 1 both for "active" and for "token not found", so
** on a machine without CAPSULE_DIS_TOKEN main() tries to enable capsules. */
#define WMI_SAFE_SPRINTF 1
#include "wmi_fake.h"
#include "dell-smbios-example.c"
#undef main
#undef printf

struct fw_tok {
  int exists;
  uint16_t location, value;
  uint32_t current;
};
static struct fw_tok fw_en, fw_dis;
static int fw_writes;
static uint32_t fw_write_loc;

static struct fw_tok *fw_find (uint32_t loc)
{
  if (fw_en.exists && fw_en.location == loc) return &fw_en;
  if (fw_dis.exists && fw_dis.location == loc) return &fw_dis;
  return NULL;
}

static int fw_answer (struct dell_wmi_smbios_buffer *b)
{
  b->std.output[0] = 0;
  if (b->std.cmd_class == CLASS_FLASH_INTERFACE)
    return 0;
  struct fw_tok *t = fw_find (b->std.input[0]);
  if ((b->std.cmd_class != CLASS_TOKEN_READ && b->std.cmd_class != CLASS_TOKEN_WRITE) || !t) {
    errno = EINVAL;  /* the driver rejects calls on unknown token locations */
    return -1;
  }
  if (b->std.cmd_class == CLASS_TOKEN_WRITE) {
    fw_writes++;
    fw_write_loc = b->std.input[0];
    t->current = b->std.input[1];
  } else {
    b->std.output[1] = t->current;
  }
  return 0;
}

static void draw_tok (hegel_testcase *tc, struct fw_tok *t, uint16_t token, uint16_t avoid_loc,
                      char *vfile, char *lfile)
{
  t->exists = hegel_draw_int (tc, 0, 3) != 0;
  t->location = (uint16_t) hegel_draw_int (tc, 1, 0xffff);
  hegel_assume (tc, t->location != avoid_loc);
  t->value = (uint16_t) hegel_draw_int (tc, 0, 3);
  t->current = hegel_draw_bool (tc) ? t->value : (uint32_t) hegel_draw_int (tc, 0, 3);
  if (t->exists) {
    snprintf (vfile, 16, "%04x\n", t->value);
    snprintf (lfile, 16, "%04x\n", t->location);
    struct fake_token *ft = fake_add_token (token);
    fake_set_file (&ft->value, vfile, strlen (vfile));
    fake_set_file (&ft->location, lfile, strlen (lfile));
  }
}

static void test_flow (hegel_testcase *tc)
{
  static uint64_t size_word;
  static char en_v[16], en_l[16], dis_v[16], dis_l[16];

  fake_reset ();
  fw_writes = 0;
  size_word = (uint64_t) hegel_draw_int (tc, (int) sizeof (struct dell_wmi_smbios_buffer), 4096);
  fake_set_file (&fake.dev, (const char *) &size_word, 8);
  fake.req_size = size_word;
  fake.firmware = fw_answer;
  draw_tok (tc, &fw_en, CAPSULE_EN_TOKEN, 0, en_v, en_l);
  draw_tok (tc, &fw_dis, CAPSULE_DIS_TOKEN, fw_en.location, dis_v, dis_l);
  int dis_active = fw_dis.exists && fw_dis.current == fw_dis.value;

  char note[200];
  snprintf (note, sizeof note,
            "size=%llu EN{exists=%d loc=%x val=%x cur=%x} DIS{exists=%d loc=%x val=%x cur=%x}",
            (unsigned long long) size_word, fw_en.exists, fw_en.location, fw_en.value,
            fw_en.current, fw_dis.exists, fw_dis.location, fw_dis.value, fw_dis.current);
  hegel_note (tc, note);

  int ret = dell_example_main ();

  HEGEL_ASSERT ((fw_writes > 0) == dis_active, "%d token writes, CAPSULE_DIS active=%d",
                fw_writes, dis_active);
  if (fw_writes)
    HEGEL_ASSERT (fw_en.exists && fw_write_loc == fw_en.location,
                  "write to location %x, CAPSULE_EN is at %x", fw_write_loc, fw_en.location);
  if (fw_en.exists && fw_dis.exists)
    HEGEL_ASSERT (ret == 0, "main returned %d with both tokens present", ret);
}

int main (void)
{
  hegel_run_test_n (test_flow, 1000);
  return 0;
}
