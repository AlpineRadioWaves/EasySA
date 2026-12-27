/*
 * Band Scan touch targets and independent pause/hold controls.
 *   gcc -O1 -Wall -DDT_LANDSCAPE -I../../ez -o /tmp/ez_scan_test ez_scan_test.c \
 *       ../../ez/ez_screens.c ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm && /tmp/ez_scan_test
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ez_screens.h"

static ez_model_t m;
static uint32_t memory[2048];  // allow for the larger primitives on a 64-bit host
int main(void) {
  if (!dt_gfx_set_memory(memory, sizeof memory)) return 1;
  m.screen = EZ_SCR_SCAN;
  m.title = "BAND SCAN";
  m.marker = m.span_lo = m.span_hi = -1;
  m.limit = NAN;
  m.range = 100;
  ez_scan_keys(&m, false, false);
  for (int x = 0; x < DT_W; x++) assert(ez_key_at(&m, x) == x / 80);
  assert(ez_key_at(&m, 120) == EZ_SCAN_PAUSE);
  assert(ez_key_at(&m, 200) == EZ_SCAN_HOLD);
  assert(!strcmp(m.keys[EZ_SCAN_HOLD], "HOLD"));
  assert(!strcmp(m.keys[EZ_SCAN_VIEW], "WF"));
  assert(!strcmp(m.keys[EZ_SCAN_PAUSE], EZ_KEY_PAUSE));

  m.wf = 1;
  ez_scan_keys(&m, true, false);
  assert(!strcmp(m.keys[EZ_SCAN_VIEW], "LIST"));
  assert(!strcmp(m.keys[EZ_SCAN_HOLD], "LIVE"));
  ez_build(&m);
  assert(!dt_gfx_overflow());
  ez_scan_keys(&m, true, true);
  assert(!strcmp(m.keys[EZ_SCAN_PAUSE], EZ_KEY_RIGHT));
  assert(!strcmp(m.keys[EZ_SCAN_HOLD], "LIVE"));
  ez_build(&m);
  assert(!dt_gfx_overflow());
  m.wf = 0;
  ez_scan_keys(&m, false, true);
  assert(!strcmp(m.keys[EZ_SCAN_PAUSE], EZ_KEY_RIGHT));
  assert(!strcmp(m.keys[EZ_SCAN_HOLD], "HOLD"));
  assert(!strcmp(m.keys[EZ_SCAN_VIEW], "WF"));
  puts("PASS: Band Scan touch targets and pause/hold controls");
  return 0;
}
