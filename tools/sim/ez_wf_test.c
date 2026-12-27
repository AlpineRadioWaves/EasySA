/*
 * Band Scan incremental waterfall rendering.
 *   gcc -O1 -Wall -DDT_LANDSCAPE -I../../ez -o /tmp/ez_wf_test ez_wf_test.c \
 *       ../../ez/ez_screens.c ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm && /tmp/ez_wf_test
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "ez_screens.h"

static ez_model_t m;
static uint32_t memory[2048];  // allow for the larger primitives on a 64-bit host
static uint16_t strip[2048];   // four rows on the Ultra
static uint32_t previous[DT_DH];
static int changed, first_change;

static void flush(int y, int h, const uint16_t *buf) {
  assert(buf == strip);
  uint32_t hash = ez_wf_strip(&m, strip, y, h);
  if (previous[y] != hash) {
    previous[y] = hash;
    if (!changed) first_change = y;
    changed++;
  }
  for (int r = y; !m.wf_note && r < y + h; r++) {
    if (r < EZ_WF_BAR_Y || r >= EZ_WF_BAR_Y + EZ_WF_BAR_H) continue;
    const uint16_t *bar = buf + (r - y) * DT_DW + EZ_WF_BAR_X;
    assert(bar[0] == ez_wf_pixel(m.wf_lo, m.wf_lo));
    assert(bar[EZ_WF_BAR_W - 1] == ez_wf_pixel(m.wf_lo + EZ_WF_RANGE, m.wf_lo));
  }
}

static int render(void) {
  changed = 0;
  ez_build(&m);
  assert(!dt_gfx_overflow());
  dt_gfx_render(0, EZ_WF_Y, strip, 2048, flush);
  dt_gfx_render(EZ_WF_BOT, DT_H, strip, 2048, flush);
  return changed;
}

int main(void) {
  if (!dt_gfx_set_memory(memory, sizeof memory)) return 1;
  float trace[] = {-100, -90, -70, -100};
  m.trace = trace;
  m.n_trace = 4;
  m.screen = EZ_SCR_SCAN;
  m.title = "BAND SCAN";
  m.marker = m.span_lo = m.span_hi = -1;
  m.limit = NAN;
  m.ref = -20;
  m.range = 100;
  m.f_start = 87500000;
  m.f_stop = 108000000;
  m.wf_lo = -110;
  m.wf = 1;
  int first = render();
  assert(first > 0 && render() == 0);
  trace[1] = -55;
  int peak = render();
  assert(peak > 0 && peak < first && first_change < EZ_WF_Y);
  m.wf_note = "Saved";
  assert(render() > 0 && render() == 0);
  m.wf_note = NULL;
  assert(render() > 0 && render() == 0);
  printf("PASS: %d strips initially, 0 unchanged, %d for a peak\n", first, peak);
  return 0;
}
