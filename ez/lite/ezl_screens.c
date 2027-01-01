/*
 * EasySA Lite: the screens, see ezl_screens.h. Look after EasySA for the tinySA
 * Ultra (github.com/AlpineRadioWaves/EasySA, ez/ez_screens.c) and NanoVNA-DipStick (HamRadioDude).
 * GPL v3 or later, same as the tinySA firmware.
 */
#include <string.h>
#include <math.h>
#include "ezl_screens.h"
#include "ezl_wf.h"

extern char assert_wf_layout[(EZL_WF_Y == EZL_SCAN_LIST_Y && EZL_WF_BOT == EZL_KEYS_Y) ? 1 : -1];

//------------------------------------------------------------------------------
// Number formatting (no printf)
//------------------------------------------------------------------------------
char *ezl_cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

char *ezl_fmt_uint(char *p, uint32_t v)
{
  char tmp[11];
  int n = 0;
  do { tmp[n++] = '0' + v % 10; v /= 10; } while (v);
  while (n) *p++ = tmp[--n];
  *p = 0;
  return p;
}

char *ezl_fmt_fixed(char *p, float v, int decimals)
{
  if (v < 0) { *p++ = '-'; v = -v; }
  uint32_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10;
  uint32_t n = (uint32_t)(v * scale + 0.5f);
  p = ezl_fmt_uint(p, n / scale);
  if (decimals) {
    *p++ = '.';
    uint32_t f = n % scale;
    for (uint32_t s = scale / 10; s; s /= 10) *p++ = '0' + (f / s) % 10;
    *p = 0;
  }
  return p;
}

// A level as power with a fitting unit: "2.24 W", "15.8 mW", "501 pW"
char *ezl_fmt_power(char *p, float dbm)
{
  static const char *const unit[] = {"W", "mW", "uW", "nW", "pW", "fW"};
  float w = powf(10.0f, dbm / 10.0f) / 1000.0f;
  int u = 0;
  while (w < 0.9995f && u < 5) { w *= 1000.0f; u++; }
  p = ezl_fmt_fixed(p, w, w < 9.995f ? 2 : w < 99.95f ? 1 : 0);
  *p++ = ' ';
  return ezl_cat(p, unit[u]);
}

// Integer arithmetic: a float has only 7 digits
char *ezl_fmt_freq(char *p, uint32_t hz, int decimals)
{
  uint32_t unit = hz >= 1000000u ? 1000000u : hz >= 1000u ? 1000u : 1u;
  const char *name = unit == 1000000u ? " MHz" : unit == 1000u ? " kHz" : " Hz";
  uint32_t scale = 1, d = 0;
  while (d < (uint32_t)decimals && scale < unit) { scale *= 10; d++; }
  uint64_t q = ((uint64_t)hz * scale + unit / 2) / unit;
  p = ezl_fmt_uint(p, (uint32_t)(q / scale));
  if (d) {
    *p++ = '.';
    uint32_t f = (uint32_t)(q % scale);
    for (uint32_t s = scale / 10; s; s /= 10) *p++ = '0' + (f / s) % 10;
  }
  return ezl_cat(p, name);
}

//------------------------------------------------------------------------------
// Shared pieces
//------------------------------------------------------------------------------
static const ezl_model_t *M;

// Wrap s into lines of at most w pixels in font f, drawn from (x, y), line height lh.
// The lines are copied to a buffer that lives until the box is drawn.
static void text_wrap(int x, int y, int w, int f, ezl_color_t c, int lh, int max_lines, const char *s)
{
  int n = 0, lines = 0;
  char tmp[60];
  while (*s && lines < max_lines) {
    // as many words as fit in w; a word too long alone is taken whole
    const char *end = s, *p = s;
    while (*p) {
      const char *q = p;
      while (*q && *q != ' ') q++;
      int len = q - s;
      if (len >= (int)sizeof tmp) break;
      memcpy(tmp, s, len); tmp[len] = 0;
      if (end != s && ezl_text_w(f, tmp) > w) break;
      end = q;
      if (!*q) break;
      p = q + 1;
    }
    if (end == s) end = s + 1;
    int len = end - s;
    char *wrap_buf = (char *)ezl_mem + EZL_MEM_WRAP;
    if (n + len + 1 > EZL_WRAP_SIZE) break;
    memcpy(&wrap_buf[n], s, len);
    wrap_buf[n + len] = 0;
    ezl_text(x, y + lines * lh, f, c, EZL_LEFT, &wrap_buf[n]);
    n += len + 1;
    lines++;
    s = end;
    while (*s == ' ') s++;
  }
}

static void status_bar(void)
{
  ezl_begin(0, 0, EZL_W, EZL_STATUS_H, EZL_PANEL);
  ezl_rect(0, 0, 22, EZL_STATUS_H, EZL_ACCENT);
  ezl_text(11, 4, EZL_F_M, EZL_ON_ACC, EZL_CENTER, "EZ");
  ezl_text(28, 4, EZL_F_M, EZL_ACCENT, EZL_LEFT, M->title);
  int x = EZL_W - 4;
  if (M->battery >= 0) {
    char t[6];
    ezl_cat(ezl_fmt_uint(t, M->battery), "%");
    const char *bat = ezl_keep(t);
    ezl_text(x, 6, EZL_F_S, EZL_MUTED, EZL_RIGHT, bat);
    x -= ezl_text_w(EZL_F_S, bat) + 6;
  }
  for (int i = 0; i < 2; i++) {
    const char *s = M->chip[i];
    if (!s) continue;
    ezl_rect(x, 0, 1, EZL_STATUS_H, EZL_BORDER);
    x -= 5;
    ezl_text(x, 6, EZL_F_S, (M->chip_warn >> i) & 1 ? EZL_WARN : EZL_TEXT, EZL_RIGHT, s);
    x -= ezl_text_w(EZL_F_S, s) + 5;
  }
  ezl_rect(0, EZL_STATUS_H - 1, EZL_W, 1, EZL_BORDER);
  ezl_end();
}

static int n_keys(const ezl_model_t *m)
{
  int n = 0;
  while (n < 5 && m->keys[n]) n++;
  return n;
}

int ezl_key_at(const ezl_model_t *m, int x)
{
  int n = n_keys(m);
  if (!n) return -1;
  int k = x * n / EZL_W;
  return k < n ? k : n - 1;
}

static void soft_keys(void)
{
  ezl_begin(0, EZL_KEYS_Y, EZL_W, EZL_KEYS_H, EZL_BG);
  ezl_rect(0, EZL_KEYS_Y, EZL_W, 1, EZL_BORDER);
  int n = n_keys(M);
  for (int i = 0; i < n; i++) {
    int x0 = i * EZL_W / n + 2, x1 = (i + 1) * EZL_W / n - 2;
    bool main = i == M->main_key;
    ezl_rect(x0, EZL_KEYS_Y + 3, x1 - x0, EZL_KEYS_H - 5, main ? EZL_ACCENT : EZL_BORDER);
    if (!main) ezl_rect(x0 + 1, EZL_KEYS_Y + 4, x1 - x0 - 2, EZL_KEYS_H - 7, EZL_PANEL);
    ezl_text((x0 + x1) / 2, EZL_KEYS_Y + 3 + (EZL_KEYS_H - 5 - 11) / 2, EZL_F_M,
             main ? EZL_ON_ACC : EZL_ACCENT, EZL_CENTER, M->keys[i]);
  }
  ezl_end();
}

// A warning across the screen, just above the keys
#define BANNER_Y (EZL_KEYS_Y - 16)
static void banner(void)
{
  if (!M->banner) return;
  ezl_begin(0, BANNER_Y, EZL_W, 16, EZL_WARN);
  ezl_text(EZL_W / 2, BANNER_Y + 4, EZL_F_S, EZL_ON_ACC, EZL_CENTER, M->banner);
  ezl_end();
}

static void message(void)
{
  if (!M->msg) return;
  int w = ezl_text_w(EZL_F_M, M->msg) + 24, x = (EZL_W - w) / 2, y = 100;
  ezl_begin(x, y, w, 30, EZL_ACCENT);
  ezl_rect(x + 2, y + 2, w - 4, 26, EZL_PANEL);
  ezl_text(EZL_W / 2, y + 10, EZL_F_M, EZL_STRONG, EZL_CENTER, M->msg);
  ezl_end();
}

// Label / value rows from y down, w wide, row height h
static void rows(int x, int y, int w, int h)
{
  ezl_begin(x, y, w, h * M->n_rows, EZL_BG);
  for (int i = 0; i < M->n_rows; i++) {
    const ezl_item_t *r = &M->rows[i];
    int ry = y + i * h;
    ezl_rect(x, ry + h - 1, w, 1, EZL_RULE);
    ezl_text(x + 6, ry + (h - 7) / 2, EZL_F_S, EZL_MUTED, EZL_LEFT, r->label);
    ezl_text(x + w - 4, ry + (h - 11) / 2, EZL_F_M, r->good ? EZL_GOOD : r->warn ? EZL_WARN : EZL_TEXT,
             EZL_RIGHT, r->value ? r->value : "-");
  }
  ezl_end();
}

// The big readout: label, number with unit, verdict with squares, a small line
#define READOUT_H 86
static void readout(void)
{
  int y = EZL_STATUS_H;
  ezl_begin(0, y, EZL_LEFT_W, READOUT_H, EZL_PANEL);
  ezl_rect(0, y, 3, READOUT_H, EZL_ACCENT);
  ezl_text(10, y + 5, EZL_F_S, EZL_MUTED, EZL_LEFT, M->big_label);
  if (M->big) {
    int bw = ezl_text_w(EZL_F_XL, M->big);
    ezl_text(8, y + 17, EZL_F_XL, EZL_STRONG, EZL_LEFT, M->big);
    if (M->big_unit) ezl_text(8 + bw + 5, y + 17 + 28 - 11, EZL_F_M, EZL_STRONG, EZL_LEFT, M->big_unit);
  }
  if (M->verdict) {
    int f = ezl_text_w(EZL_F_L, M->verdict) <= EZL_LEFT_W - (M->rating ? 66 : 16) ? EZL_F_L : EZL_F_M;
    ezl_text(10, y + 52 + (f == EZL_F_M ? 2 : 0), f, M->verdict_good ? EZL_GOOD : M->verdict_warn ? EZL_WARN : EZL_ACCENT,
             EZL_LEFT, M->verdict);
    for (int i = 0; i < 5 && M->rating; i++)
      ezl_rect(EZL_LEFT_W - 54 + i * 10, y + 55, 8, 8, i < M->rating ? EZL_ACCENT : EZL_BORDER);
  }
  ezl_text(10, y + 72, EZL_F_S, EZL_MUTED, EZL_LEFT, M->sub);
  ezl_end();
}

// A chart with dB labels at the left inside and frequencies under it
static void chart(int x, int y, int w, int h)
{
  int cx = x + 4, cy = y + 4, cw = w - 8, ch = h - 18;
  ezl_begin(x, y, w, h, EZL_BG);
  int target = M->target >= 0 && M->n_trace > 1 ? (int)((int32_t)M->target * (cw - 1) / (M->n_trace - 1)) : -1;
  ezl_chart(cx, cy, cw, ch, M->trace, M->trace ? M->n_trace : 0, M->ref, M->range,
            EZL_ACCENT, EZL_GRID, M->marker, EZL_STRONG, target, -1, EZL_STRONG);
  for (int k = 1; k <= 3 && M->trace; k++) {
    char t[8];
    ezl_fmt_fixed(t, M->ref - k * 20.0f, 0);
    ezl_text(cx + 3, cy + (int)((k * 20.0f) * (ch - 1) / M->range) - 9, EZL_F_S, EZL_MUTED, EZL_LEFT, ezl_keep(t));
  }
  static const char *const pnum[EZL_PEAKS] = {"1", "2", "3", "4"};
  for (int i = 0; i < M->n_peaks && M->trace && M->n_trace > 1; i++) {   // Band Scan: the numbers of the list
    int px = cx + (int)((int32_t)M->peaks[i].idx * (cw - 1) / (M->n_trace - 1));
    int py = cy + (int)((M->ref - M->trace[M->peaks[i].idx]) * (ch - 1) / M->range) - 10;
    if (py < cy) py = cy;
    bool sel = i == M->sel;
    if (sel) ezl_rect(px - 4, py - 2, 9, 11, EZL_ACCENT);
    ezl_text(px, py, EZL_F_S, sel ? EZL_ON_ACC : EZL_STRONG, EZL_CENTER, pnum[i]);
  }
  ezl_text(cx, cy + ch + 4, EZL_F_S, EZL_MUTED, EZL_LEFT, M->f_left);
  ezl_text(cx + cw, cy + ch + 4, EZL_F_S, EZL_MUTED, EZL_RIGHT, M->f_right);
  if (!M->trace) ezl_text(cx + cw / 2, cy + ch / 2 - 5, EZL_F_M, EZL_MUTED, EZL_CENTER, "Measuring ...");
  ezl_end();
}

//------------------------------------------------------------------------------
// Screens
//------------------------------------------------------------------------------
static void draw_menu(void)
{
  int y = EZL_STATUS_H;
  ezl_begin(0, y, EZL_MENU_W, EZL_KEYS_Y - y, EZL_BG);
  static const char *const num[] = {"01", "02", "03", "04", "05", "06"};
  for (int i = 0; i < M->n_items && i < 6; i++) {
    int ry = y + i * EZL_MENU_ROW_H;
    bool sel = i == M->sel;
    if (sel) { ezl_rect(0, ry, EZL_MENU_W, EZL_MENU_ROW_H - 1, EZL_PANEL); ezl_rect(0, ry, 3, EZL_MENU_ROW_H - 1, EZL_ACCENT); }
    ezl_rect(0, ry + EZL_MENU_ROW_H - 1, EZL_MENU_W, 1, EZL_RULE);
    ezl_text(8, ry + 8, EZL_F_S, EZL_TEXT, EZL_LEFT, num[i]);
    ezl_text(24, ry + 6, EZL_F_L, sel ? EZL_ACCENT : EZL_STRONG, EZL_LEFT, M->items[i].label);
    ezl_text(EZL_MENU_W - 6, ry + 25, EZL_F_S, EZL_TEXT, EZL_RIGHT, M->items[i].value);
  }
  ezl_end();
  ezl_begin(EZL_MENU_W, y, EZL_W - EZL_MENU_W, EZL_KEYS_Y - y, EZL_PANEL);
  ezl_rect(EZL_MENU_W, y, 1, EZL_KEYS_Y - y, EZL_BORDER);
  ezl_text(EZL_MENU_W + 8, y + 8, EZL_F_M, EZL_ACCENT, EZL_LEFT, M->items[M->sel].label);
  text_wrap(EZL_MENU_W + 8, y + 28, EZL_W - EZL_MENU_W - 14, EZL_F_S, EZL_TEXT, 11, 14, M->note);
  ezl_end();
}

static void draw_list(void)
{
  int y = EZL_STATUS_H, h = EZL_KEYS_Y - y, vis = h / EZL_LIST_ROW_H;
  int first = M->sel >= vis ? M->sel - vis + 1 : 0;
  ezl_begin(0, y, EZL_W, h, EZL_BG);
  for (int i = first; i < M->n_items && i < first + vis; i++) {
    int ry = y + (i - first) * EZL_LIST_ROW_H;
    bool sel = i == M->sel;
    if (sel) { ezl_rect(0, ry, EZL_W, EZL_LIST_ROW_H - 1, EZL_PANEL); ezl_rect(0, ry, 3, EZL_LIST_ROW_H - 1, EZL_ACCENT); }
    ezl_rect(0, ry + EZL_LIST_ROW_H - 1, EZL_W, 1, EZL_RULE);
    ezl_text(10, ry + 6, EZL_F_M, sel ? EZL_ACCENT : EZL_STRONG, EZL_LEFT, M->items[i].label);
    const ezl_item_t *it = &M->items[i];
    ezl_text(EZL_W - 8, ry + 8, EZL_F_S, it->good ? EZL_GOOD : it->warn ? EZL_WARN : EZL_TEXT, EZL_RIGHT, it->value);
  }
  if (first > 0) ezl_text(EZL_W / 2, y + 1, EZL_F_S, EZL_MUTED, EZL_CENTER, "^");
  ezl_end();
}

// Signal Check, TX Check: the rows under the readout, 23 px, lower if they must end
// above a warning banner (which stands just over the keys)
static int row_h(void)
{
  int bottom = M->banner ? EZL_KEYS_Y - 16 : EZL_KEYS_Y;
  int h = M->n_rows ? (bottom - EZL_STATUS_H - READOUT_H) / M->n_rows : 23;
  return h > 23 ? 23 : h;
}

static void draw_signal(void)
{
  readout();
  int rh = row_h();
  rows(0, EZL_STATUS_H + READOUT_H, EZL_LEFT_W, rh);
  int y = EZL_STATUS_H + READOUT_H + rh * M->n_rows;
  ezl_begin(0, y, EZL_LEFT_W, EZL_KEYS_Y - y, EZL_BG);
  ezl_end();
  ezl_begin(EZL_LEFT_W, EZL_STATUS_H, 2, EZL_KEYS_Y - EZL_STATUS_H, EZL_BORDER);
  ezl_end();
  chart(EZL_LEFT_W + 2, EZL_STATUS_H, EZL_W - EZL_LEFT_W - 2, EZL_KEYS_Y - EZL_STATUS_H);
}

/* Draw Band Scan waterfall header, color bar, and optional area clear */
static void draw_scan_wf(void)
{
	char lo_buf[8], hi_buf[12];

	ezl_fmt_fixed(lo_buf, M->wf_lo, 0);
	char *e = ezl_fmt_fixed(hi_buf, M->wf_lo + EZL_WF_RANGE_DB, 0);
	ezl_cat(e, " dBm");

	ezl_begin(0, EZL_WF_HEAD_Y, EZL_W, EZL_WF_HEAD_H, EZL_BG);
	ezl_rect(0, EZL_WF_HEAD_Y, EZL_W, 1, EZL_BORDER);
	ezl_text(6, EZL_WF_HEAD_Y + 4, EZL_F_S, EZL_MUTED, EZL_LEFT, "WATERFALL");
	ezl_text(EZL_WF_BAR_X - 4, EZL_WF_HEAD_Y + 4, EZL_F_S, EZL_MUTED, EZL_RIGHT, lo_buf);
	ezl_text(EZL_WF_BAR_X + EZL_WF_BAR_W + 4, EZL_WF_HEAD_Y + 4,
	         EZL_F_S, EZL_MUTED, EZL_LEFT, hi_buf);
	ezl_end();

	if (ezl_buf_pixels >= EZL_WF_BAR_W * EZL_WF_BAR_H &&
	    ezl_wf_bar(ezl_buf, EZL_WF_BAR_W, EZL_WF_BAR_H, M->wf_lo) > 0) {
		ezl_send(EZL_WF_BAR_X, EZL_WF_BAR_Y, EZL_WF_BAR_W, EZL_WF_BAR_H);
	}
	if (M->wf_clear) {
		ezl_begin(0, EZL_WF_Y, EZL_W, EZL_WF_H, EZL_RGB(0, 0, 0));
		ezl_end();
	}
}

static void draw_scan(void)
{
  chart(0, EZL_STATUS_H, EZL_W, EZL_SCAN_LIST_Y - 14 - EZL_STATUS_H);
	if (M->wf) {
		draw_scan_wf();
		return;
	}
  // the numbers of the peaks over the chart: drawn as part of the list header box
  int y = EZL_SCAN_LIST_Y - 14;
  ezl_begin(0, y, EZL_W, EZL_KEYS_Y - y, EZL_BG);
  ezl_rect(0, y, EZL_W, 1, EZL_BORDER);
  ezl_text(8, y + 4, EZL_F_S, EZL_MUTED, EZL_LEFT, "#");
  ezl_text(22, y + 4, EZL_F_S, EZL_MUTED, EZL_LEFT, "FREQUENCY");
  ezl_text(176, y + 4, EZL_F_S, EZL_MUTED, EZL_RIGHT, "LEVEL");
  ezl_text(EZL_W - 6, y + 4, EZL_F_S, EZL_MUTED, EZL_RIGHT, "USUALLY");
  static const char *const num[EZL_PEAKS] = {"1", "2", "3", "4"};
  for (int i = 0; i < M->n_peaks; i++) {
    int ry = EZL_SCAN_LIST_Y + i * EZL_SCAN_ROW_H;
    bool sel = i == M->sel;
    if (sel) { ezl_rect(0, ry, EZL_W, EZL_SCAN_ROW_H - 1, EZL_PANEL); ezl_rect(0, ry, 3, EZL_SCAN_ROW_H - 1, EZL_ACCENT); }
    ezl_text(8, ry + 4, EZL_F_M, sel ? EZL_ACCENT : EZL_MUTED, EZL_LEFT, num[i]);
    ezl_text(22, ry + 4, EZL_F_M, EZL_STRONG, EZL_LEFT, M->peaks[i].freq);
    ezl_text(176, ry + 4, EZL_F_M, EZL_TEXT, EZL_RIGHT, M->peaks[i].level);
    ezl_text(EZL_W - 6, ry + 6, EZL_F_S, EZL_MUTED, EZL_RIGHT, M->peaks[i].name);
  }
  if (!M->n_peaks && M->trace)
    ezl_text(EZL_W / 2, EZL_SCAN_LIST_Y + 20, EZL_F_M, EZL_MUTED, EZL_CENTER, "No signals above the noise");
  ezl_end();
}

// Transmitter Check: the harmonics as bars, 0 to -80 dBc, with the limit.
// Two boxes: the bars, then the row of names under them.
static void harm_bars(int x, int y, int w, int h)
{
  int cx = x + 22, cy = y + 8, cw = w - 26, ch = h - 26, bw = cw / 6;
  ezl_begin(x, y, w, ch + 10, EZL_BG);
  static const char *const lab[5] = {"0", "-20", "-40", "-60", "-80"};
  for (int k = 0; k <= 4; k++) {               // 0, -20 .. -80 dBc
    int gy = cy + k * (ch - 1) / 4;
    ezl_rect(cx, gy, cw, 1, EZL_GRID);
    ezl_text(cx - 3, gy - 3, EZL_F_S, EZL_MUTED, EZL_RIGHT, lab[k]);
  }
  for (int k = 0; k < 6 && M->big; k++) {
    int bx = cx + k * bw + 3;
    float dbc = k == 0 ? 0.0f : k - 1 < M->n_harm ? M->harm[k - 1] : NAN;
    if (isnan(dbc)) continue;
    if (dbc < -80) dbc = -80;
    if (dbc > 0) dbc = 0;
    int top = cy + (int)(-dbc * (ch - 1) / 80.0f);
    bool over = k > 0 && dbc > M->limit;
    ezl_rect(bx, top, bw - 6, cy + ch - top, k == 0 ? EZL_ACCENT : over ? EZL_WARN : EZL_GOOD);
    if (k > 0) {
      char t[6];
      ezl_fmt_fixed(t, M->harm[k - 1], 0);
      ezl_text(bx + (bw - 6) / 2, top - 9, EZL_F_S, EZL_TEXT, EZL_CENTER, ezl_keep(t));
    }
  }
  int ly = cy + (int)(-M->limit * (ch - 1) / 80.0f);
  ezl_dash(cx, ly, cw, 1, EZL_WARN);
  char t[16];
  char *e = ezl_cat(t, "limit ");
  e = ezl_fmt_fixed(e, M->limit, 0);
  ezl_cat(e, " dBc");
  ezl_text(cx + cw - 2, ly - 9, EZL_F_S, EZL_WARN, EZL_RIGHT, ezl_keep(t));
  ezl_end();
  int ny = y + ch + 10;
  ezl_begin(x, ny, w, y + h - ny, EZL_BG);
  static const char *const hname[6] = {"1H", "2H", "3H", "4H", "5H", "6H"};
  int n = M->kmax ? M->kmax : 1;
  for (int k = 0; k < 6; k++)
    ezl_text(cx + k * bw + 3 + (bw - 6) / 2, ny + 2, EZL_F_S, k < n ? EZL_TEXT : EZL_BORDER, EZL_CENTER, hname[k]);
  ezl_end();
}

static void draw_tx(void)
{
  readout();
  int rh = row_h();
  rows(0, EZL_STATUS_H + READOUT_H, EZL_LEFT_W, rh);
  int y = EZL_STATUS_H + READOUT_H + rh * M->n_rows;
  ezl_begin(0, y, EZL_LEFT_W, EZL_KEYS_Y - y, EZL_BG);
  ezl_end();
  ezl_begin(EZL_LEFT_W, EZL_STATUS_H, 2, EZL_KEYS_Y - EZL_STATUS_H, EZL_BORDER);
  ezl_end();
  harm_bars(EZL_LEFT_W + 2, EZL_STATUS_H, EZL_W - EZL_LEFT_W - 2, EZL_KEYS_Y - EZL_STATUS_H);
}

static void gen_field(int i, int y, int h, const char *label, const char *value, int font, const char *unit)
{
  bool sel = M->gen_field == i;
  ezl_begin(0, y, EZL_GEN_W, h, sel ? EZL_PANEL : EZL_BG);
  if (sel) ezl_rect(0, y, 3, h, EZL_ACCENT);
  ezl_rect(0, y + h - 1, EZL_GEN_W, 1, EZL_RULE);
  ezl_text(10, y + 5, EZL_F_S, sel ? EZL_ACCENT : EZL_MUTED, EZL_LEFT, label);
  int vy = y + 15 + (h - 15 - ezl_font_h(font)) / 2;
  ezl_text(10, vy, font, EZL_STRONG, EZL_LEFT, value);
  if (unit) ezl_text(10 + ezl_text_w(font, value) + 4, vy + ezl_font_h(font) - 11, EZL_F_M, EZL_STRONG, EZL_LEFT, unit);
  ezl_end();
}

static void draw_gen(void)
{
  int y = EZL_STATUS_H;
  int ff = ezl_text_w(EZL_F_NUM2, M->gen_freq) + 30 <= EZL_GEN_W - 10 ? EZL_F_NUM2 : EZL_F_XL;
  gen_field(0, y, 76, "FREQUENCY", M->gen_freq, ff, "MHz");
  gen_field(1, y + 76, 60, "LEVEL", M->gen_level, EZL_F_XL, "dBm");
  gen_field(2, y + 136, EZL_KEYS_Y - y - 136, "MODULATION", M->gen_mod, EZL_F_L, NULL);
  int x = EZL_GEN_W, w = EZL_W - x;
  ezl_begin(x, y, w, EZL_KEYS_Y - y, EZL_BG);
  ezl_rect(x, y, 1, EZL_KEYS_Y - y, EZL_BORDER);
  ezl_rect(x + 8, y + 8, w - 16, 52, M->gen_on ? EZL_GOOD : EZL_BORDER);
  if (!M->gen_on) ezl_rect(x + 9, y + 9, w - 18, 50, EZL_PANEL);
  ezl_text(x + w / 2, y + 14, EZL_F_S, M->gen_on ? EZL_ON_ACC : EZL_MUTED, EZL_CENTER, "OUTPUT");
  ezl_text(x + w / 2, y + 28, EZL_F_XL, M->gen_on ? EZL_ON_ACC : EZL_TEXT, EZL_CENTER, M->gen_on ? "ON" : "OFF");
  ezl_text(x + 8, y + 70, EZL_F_S, EZL_MUTED, EZL_LEFT, "PORT");
  ezl_text(x + w - 8, y + 68, EZL_F_M, EZL_ACCENT, EZL_RIGHT, M->gen_port);
  ezl_text(x + 8, y + 88, EZL_F_S, EZL_MUTED, EZL_LEFT, "STEP");
  ezl_text(x + w - 8, y + 86, EZL_F_M, EZL_ACCENT, EZL_RIGHT, M->gen_step);
  text_wrap(x + 8, y + 106, w - 14, EZL_F_S, EZL_TEXT, 10, 8, M->note);
  ezl_end();
}

//------------------------------------------------------------------------------
// Keypad
//------------------------------------------------------------------------------
const uint8_t ezl_kp_order[16] = {
  7, 8, 9, EZL_KP_BACK,
  4, 5, 6, EZL_KP_MHZ,
  1, 2, 3, EZL_KP_KHZ,
  0, EZL_KP_DOT, EZL_KP_NONE, EZL_KP_CANCEL };
#define KP_Y   64
#define KP_H   ((EZL_H - KP_Y) / 4)

int ezl_keypad_at(int x, int y)
{
  if (y < KP_Y) return -1;
  int r = (y - KP_Y) / KP_H, c = x / (EZL_W / 4);
  if (r > 3 || c > 3) return -1;
  return ezl_kp_order[r * 4 + c] == EZL_KP_NONE ? -1 : r * 4 + c;
}

static void draw_keypad(void)
{
  int y = EZL_STATUS_H;
  ezl_begin(0, y, EZL_W, KP_Y - y, EZL_PANEL);
  ezl_text(10, y + 5, EZL_F_S, EZL_MUTED, EZL_LEFT, M->kp_hint ? M->kp_hint : "TYPE THE FREQUENCY, THEN MHz OR kHz");
  ezl_text(EZL_W - 10, y + 16, EZL_F_XL, EZL_STRONG, EZL_RIGHT, M->kp_value && *M->kp_value ? M->kp_value : "0");
  ezl_end();
  static const char *const name[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "DEL", "MHz", "kHz", "CANCEL", ""};
  for (int r = 0; r < 4; r++) {
    int ry = KP_Y + r * KP_H;
    ezl_begin(0, ry, EZL_W, KP_H, EZL_BG);
    for (int c = 0; c < 4; c++) {
      int i = r * 4 + c, k = ezl_kp_order[i];
      if (k == EZL_KP_NONE) continue;
      int x0 = c * EZL_W / 4 + 2, x1 = (c + 1) * EZL_W / 4 - 2;
      bool sel = i == M->kp_sel, unit = k == EZL_KP_MHZ || k == EZL_KP_KHZ;
      ezl_rect(x0, ry + 2, x1 - x0, KP_H - 4, sel ? EZL_ACCENT : EZL_BORDER);
      if (!sel) ezl_rect(x0 + 1, ry + 3, x1 - x0 - 2, KP_H - 6, EZL_PANEL);
      int f = k <= EZL_KP_DOT ? EZL_F_XL : EZL_F_M;
      ezl_text((x0 + x1) / 2, ry + (KP_H - ezl_font_h(f)) / 2, f,
               sel ? EZL_ON_ACC : unit ? EZL_ACCENT : EZL_STRONG, EZL_CENTER, name[k]);
    }
    ezl_end();
  }
}

// The themes, color by color in the order of EZL_C_...
static const ezl_color_t ezl_themes[EZL_THEMES][EZL_C_COUNT] = {
  {EZL_RGB(0, 0, 0), EZL_RGB(28, 24, 20), EZL_RGB(232, 232, 232), EZL_RGB(255, 255, 255),      // orange
   EZL_RGB(200, 190, 180), EZL_RGB(92, 80, 68), EZL_RGB(40, 34, 28), EZL_RGB(255, 140, 0),
   EZL_RGB(0, 0, 0), EZL_RGB(46, 224, 127), EZL_RGB(255, 72, 56), EZL_RGB(46, 40, 34)},
  {EZL_RGB(0, 0, 0), EZL_RGB(24, 24, 24), EZL_RGB(232, 232, 232), EZL_RGB(255, 255, 255),      // black / white
   EZL_RGB(190, 190, 190), EZL_RGB(96, 96, 96), EZL_RGB(44, 44, 44), EZL_RGB(255, 255, 255),
   EZL_RGB(0, 0, 0), EZL_RGB(46, 224, 127), EZL_RGB(255, 72, 56), EZL_RGB(48, 48, 48)},
  {EZL_RGB(255, 255, 255), EZL_RGB(236, 236, 236), EZL_RGB(24, 24, 24), EZL_RGB(0, 0, 0),    // white / black
   EZL_RGB(70, 70, 70), EZL_RGB(150, 150, 150), EZL_RGB(208, 208, 208), EZL_RGB(0, 0, 0),
   EZL_RGB(255, 255, 255), EZL_RGB(0, 150, 60), EZL_RGB(208, 0, 0), EZL_RGB(216, 216, 216)},
};
const ezl_color_t *ezl_pal = ezl_themes[0];

void ezl_set_theme(int t)
{
  ezl_pal = ezl_themes[t >= 0 && t < EZL_THEMES ? t : 0];
}

// REMOTE: a program on the computer uses the tinySA ("ui off")
static void draw_remote(void)
{
  int y = EZL_STATUS_H;
  ezl_begin(0, y, EZL_W, EZL_H - y, EZL_BG);
  ezl_text(EZL_W / 2, 64, EZL_F_L, EZL_ACCENT, EZL_CENTER, "Controlled by");
  ezl_text(EZL_W / 2, 88, EZL_F_L, EZL_ACCENT, EZL_CENTER, "remote computer");
  ezl_rect(40, 124, EZL_W - 80, 1, EZL_RULE);
  ezl_text(EZL_W / 2, 140, EZL_F_S, EZL_TEXT, EZL_CENTER, "A program on the computer uses the tinySA.");
  ezl_text(EZL_W / 2, 158, EZL_F_S, EZL_MUTED, EZL_CENTER, "Touch the screen or press the jog");
  ezl_text(EZL_W / 2, 172, EZL_F_S, EZL_MUTED, EZL_CENTER, "to use it here again.");
  ezl_end();
}

void ezl_draw(const ezl_model_t *m)
{
  M = m;
  status_bar();
  switch (m->screen) {
  case EZL_SCR_MENU:   draw_menu(); break;
  case EZL_SCR_LIST:   draw_list(); break;
  case EZL_SCR_SIGNAL: draw_signal(); break;
  case EZL_SCR_SCAN:   draw_scan(); break;
  case EZL_SCR_TX:     draw_tx(); break;
  case EZL_SCR_GEN:    draw_gen(); break;
  case EZL_SCR_KEYPAD: draw_keypad(); message(); return;
  case EZL_SCR_REMOTE: draw_remote(); return;
  }
  soft_keys();
  banner();
  message();
}
