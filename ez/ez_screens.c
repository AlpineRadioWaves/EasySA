/*
 * EasySA screens, see ez_screens.h
 * Landscape 480 x 320. Look and helpers after NanoVNA-DipStick's dt_screens.c
 * (HamRadioDude), GPL v3 or later, same as the tinySA firmware.
 */
#include <string.h>
#include <math.h>
#include "ez_screens.h"

//------------------------------------------------------------------------------
// Themes: one accent, green and orange only for good / act
//------------------------------------------------------------------------------
const ez_theme_t ez_themes[EZ_THEME_COUNT] = {
  { "ORANGE",
    DT_RGB(0,0,0),       DT_RGB(28,24,20),   DT_RGB(232,232,232), DT_RGB(255,255,255), DT_RGB(200,190,180),
    DT_RGB(210,205,200), DT_RGB(92,80,68),   DT_RGB(40,34,28),    DT_RGB(255,140,0),   DT_RGB(255,150,20),
    DT_RGB(0,0,0),       DT_RGB(46,224,127), DT_RGB(255,72,56),   DT_RGB(255,140,0),   DT_RGB(38,22,4),
    DT_RGB(46,40,34) },
  { "BLUE",
    DT_RGB(0,0,0),       DT_RGB(26,26,26),   DT_RGB(232,232,232), DT_RGB(255,255,255), DT_RGB(190,190,190),
    DT_RGB(207,207,207), DT_RGB(90,90,90),   DT_RGB(38,38,38),    DT_RGB(0,200,255),   DT_RGB(0,200,255),
    DT_RGB(0,0,0),       DT_RGB(46,224,127), DT_RGB(255,158,27),  DT_RGB(0,200,255),   DT_RGB(8,26,34),
    DT_RGB(44,44,44) },
  { "NIGHT",
    DT_RGB(0,0,0),       DT_RGB(22,4,4),     DT_RGB(200,70,58),   DT_RGB(255,90,74),   DT_RGB(122,42,34),
    DT_RGB(166,58,48),   DT_RGB(74,20,16),   DT_RGB(34,8,6),      DT_RGB(200,40,28),   DT_RGB(255,106,85),
    DT_RGB(0,0,0),       DT_RGB(255,138,112),DT_RGB(255,106,85),  DT_RGB(255,90,74),   DT_RGB(20,3,2),
    DT_RGB(50,12,10) },
  { "DAY",
    DT_RGB(255,255,255), DT_RGB(241,238,228),DT_RGB(26,26,26),    DT_RGB(0,0,0),       DT_RGB(94,94,94),
    DT_RGB(42,42,42),    DT_RGB(138,138,138),DT_RGB(214,210,198), DT_RGB(20,70,184),   DT_RGB(20,70,184),
    DT_RGB(255,255,255), DT_RGB(11,122,59),  DT_RGB(184,80,0),    DT_RGB(20,70,184),   DT_RGB(227,234,248),
    DT_RGB(225,222,212) },
  { "PHOSPHOR",
    DT_RGB(2,10,4),      DT_RGB(10,31,15),   DT_RGB(108,240,140), DT_RGB(184,255,200), DT_RGB(47,122,69),
    DT_RGB(88,200,116),  DT_RGB(31,90,48),   DT_RGB(14,42,22),    DT_RGB(51,255,102),  DT_RGB(51,255,102),
    DT_RGB(2,16,6),      DT_RGB(184,255,200),DT_RGB(51,255,102),  DT_RGB(51,255,102),  DT_RGB(6,24,11),
    DT_RGB(16,48,26) },
};

static const ez_theme_t *T;

//------------------------------------------------------------------------------
// Number formatting (no printf)
//------------------------------------------------------------------------------
char *ez_fmt_uint(char *p, uint32_t v) {
  char tmp[12];
  int n = 0;
  do { tmp[n++] = '0' + v % 10; v /= 10; } while (v);
  while (n) *p++ = tmp[--n];
  *p = 0;
  return p;
}

char *ez_fmt_fixed(char *p, float v, int decimals) {
  if (v < 0) { *p++ = '-'; v = -v; }
  uint32_t scale = 1;
  for (int i = 0; i < decimals; i++) scale *= 10;
  uint32_t n = (uint32_t)(v * scale + 0.5f);
  p = ez_fmt_uint(p, n / scale);
  if (decimals) {
    *p++ = '.';
    uint32_t f = n % scale;
    for (uint32_t s = scale / 10; s; s /= 10) { *p++ = '0' + (f / s) % 10; }
    *p = 0;
  }
  return p;
}

// A level as power with a fitting unit: "2.24 W", "15.8 mW", "501 pW"
char *ez_fmt_power(char *p, float dbm) {
  static const char *const unit[] = {"W", "mW", "uW", "nW", "pW", "fW", "aW"};
  float w = powf(10.0f, dbm / 10.0f) / 1000.0f;   // watts
  int u = 0;
  while (w < 0.9995f && u < 6) { w *= 1000.0f; u++; }
  p = ez_fmt_fixed(p, w, w < 9.995f ? 2 : w < 99.95f ? 1 : 0);
  *p++ = ' ';
  const char *s = unit[u];
  while (*s) *p++ = *s++;
  *p = 0;
  return p;
}

// A level always in milliwatts: "75.9 mW", "0.501 mW", below 0.1 mW with a power
// of ten: "7.59e-5 mW" (-41.2 dBm)
char *ez_fmt_mw(char *p, float dbm, bool unit) {
  float mw = powf(10.0f, dbm / 10.0f);
  if (mw >= 0.09995f) {                          // three digits: 0.501, 1.00, 10.0, 501
    p = ez_fmt_fixed(p, mw, mw < 0.9995f ? 3 : mw < 9.995f ? 2 : mw < 99.95f ? 1 : 0);
  } else {
    int ex = 0;
    while (mw < 0.9995f && ex > -30) { mw *= 10.0f; ex--; }
    p = ez_fmt_fixed(p, mw, 2);
    *p++ = 'e';
    *p++ = '-';
    int n = -ex;
    if (n >= 10) *p++ = '0' + n / 10;
    *p++ = '0' + n % 10;
  }
  const char *s = unit ? " mW" : "";
  while (*s) *p++ = *s++;
  *p = 0;
  return p;
}

static char *cat(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

// Integer arithmetic: a float keeps only 7 digits, not enough for 5.3 GHz to the Hz
char *ez_fmt_freq(char *p, ez_freq_t hz, int decimals) {
  uint32_t unit = hz >= 1000000000u ? 1000000000u : hz >= 1000000u ? 1000000u : hz >= 1000u ? 1000u : 1u;
  const char *name = unit == 1000000000u ? " GHz" : unit == 1000000u ? " MHz" : unit == 1000u ? " kHz" : " Hz";
  uint32_t scale = 1, d = 0;
  while (d < (uint32_t)decimals && scale < unit) { scale *= 10; d++; }
  ez_freq_t q = (hz * scale + unit / 2) / unit;      // rounded, in units of 1/scale
  p = ez_fmt_uint(p, (uint32_t)(q / scale));
  if (d) {
    *p++ = '.';
    uint32_t f = (uint32_t)(q % scale);
    for (uint32_t s = scale / 10; s; s /= 10) *p++ = '0' + (f / s) % 10;
  }
  return cat(p, name);
}

//------------------------------------------------------------------------------
// Shared pieces
//------------------------------------------------------------------------------
static void tri_left(int cx, int cy, int s, dt_color_t c) {
  int16_t p[6] = {cx + s / 2, cy - s, cx + s / 2, cy + s, cx - s + s / 4, cy};
  dt_poly(p, 3, c);
}
static void tri_right(int cx, int cy, int s, dt_color_t c) {
  int16_t p[6] = {cx - s / 2, cy - s, cx - s / 2, cy + s, cx + s - s / 4, cy};
  dt_poly(p, 3, c);
}
static void tri_up(int cx, int cy, int s, dt_color_t c) {
  int16_t p[6] = {cx - s, cy + s / 2, cx + s, cy + s / 2, cx, cy - s + s / 4};
  dt_poly(p, 3, c);
}
static void tri_down(int cx, int cy, int s, dt_color_t c) {
  int16_t p[6] = {cx - s, cy - s / 2, cx + s, cy - s / 2, cx, cy + s - s / 4};
  dt_poly(p, 3, c);
}

static int sb_key_x[2][2];            // x from, to of the status bar keys, -1 none

int ez_status_key_at(int x) {
  for (int k = EZ_SAVE_BMP; k <= EZ_SAVE_CSV; k++)
    if (sb_key_x[k][0] >= 0 && x >= sb_key_x[k][0] && x < sb_key_x[k][1]) return k;
  return -1;
}

static void status_bar(const ez_model_t *m) {
  int h = EZ_STATUS_H;
  dt_rect(0, 0, 30, h - 1, T->accent);
  dt_text(15, 4, &dt_font_bodyb, T->on_accent, DT_CENTER, "EZ");
  int x = 30;
#ifdef EZ_CALLSIGN                                    // "by OE4JHW" next to the badge
  {
    int cw = dt_text_width(&dt_font_small, "by " EZ_CALLSIGN) + 16;
    dt_text(x + 8, 5, &dt_font_small, T->muted, DT_LEFT, "by " EZ_CALLSIGN);
    x += cw;
    dt_vline(x, 0, h, 1, T->border);
  }
#endif
  int w = dt_text_width(&dt_font_small, m->title) + 16;
  dt_text(x + 8, 5, &dt_font_small, T->accent_text, DT_LEFT, m->title);
  if (m->help) {
    int hx = x + w - 2;
    dt_frame(hx, 4, 15, 15, 1, T->muted);
    dt_text(hx + 8, 5, &dt_font_small, T->muted, DT_CENTER, "?");
    w += 19;
  }
  dt_vline(x + w, 0, h, 1, T->border);
  int left = x + w;                                   // end of the title
  int r = DT_W;
  char buf[8];
  if (m->battery >= 0) {
    char *e = ez_fmt_uint(buf, m->battery); e[0] = '%'; e[1] = 0;
    w = dt_text_width(&dt_font_small, buf) + 14;
    r -= w;
    dt_text(r + 7, 5, &dt_font_small, m->battery < 15 ? T->warn : T->text, DT_LEFT, dt_strdup(buf));
    dt_vline(r, 0, h, 1, T->border);
  }
  // SAVE CSV and SAVE BMP keys left of the battery
  sb_key_x[0][0] = sb_key_x[0][1] = sb_key_x[1][0] = sb_key_x[1][1] = -1;
  for (int k = EZ_SAVE_BMP; k <= EZ_SAVE_CSV; k++) {
    if (!((m->save_keys >> k) & 1)) continue;
    const char *l = k == EZ_SAVE_BMP ? "SAVE BMP" : "SAVE CSV";
    w = dt_text_width(&dt_font_small, l) + 12;
    r -= w + 2;
    dt_rect(r + 1, 2, w, h - 5, T->accent);        // a key: 2 primitives
    dt_text(r + 1 + w / 2, 5, &dt_font_small, T->on_accent, DT_CENTER, l);
    sb_key_x[k][0] = r;
    sb_key_x[k][1] = r + w + 2;
  }
  if (m->save_keys) dt_vline(r, 0, h, 1, T->border);
  // Chips that do not fit between the title and the battery are left out, the
  // last one first (chip[0] matters most)
  int shown = 3;
  for (;;) {
    int need = 0;
    for (int i = 0; i < shown; i++)
      if (m->chip[i]) need += dt_text_width(&dt_font_small, m->chip[i]) + 14;
    if (left + need <= r || shown == 0) break;
    shown--;
  }
  for (int i = shown - 1; i >= 0; i--) {
    if (!m->chip[i]) continue;
    w = dt_text_width(&dt_font_small, m->chip[i]) + 14;
    r -= w;
    dt_text(r + 7, 5, &dt_font_small, (m->chip_warn >> i) & 1 ? T->warn : T->text, DT_LEFT, m->chip[i]);
    dt_vline(r, 0, h, 1, T->border);
  }
  dt_hline(0, h - 1, DT_W, 1, T->border);
}

void ez_scan_keys(ez_model_t *m, bool hold, bool paused) {
  m->chip[2] = hold ? "HOLD" : NULL;
  m->keys[EZ_SCAN_BAND] = "BAND";
  m->keys[EZ_SCAN_PAUSE] = paused ? EZ_KEY_RIGHT : EZ_KEY_PAUSE;
  m->keys[EZ_SCAN_HOLD] = hold ? "LIVE" : "HOLD";
  m->keys[EZ_SCAN_CHECK] = "CHECK";
  m->keys[EZ_SCAN_VIEW] = m->wf ? "LIST" : "WF";
  m->keys[EZ_SCAN_MENU] = "MENU";
  m->main_key = m->n_peaks ? EZ_SCAN_CHECK : -1;
}

static int key_count(const ez_model_t *m) {
  int n = 0;
  while (n < EZ_SCAN_KEYS && m->keys[n]) n++;
  return n;
}

int ez_key_at(const ez_model_t *m, int x) {
  int n = key_count(m);
  if (!n) return -1;
  int k = x * n / DT_W;
  return k < n ? k : n - 1;
}

static void soft_keys(const ez_model_t *m) {
  int n = key_count(m);
  if (!n) return;
  dt_hline(0, EZ_KEYS_Y, DT_W, 1, T->accent);
  for (int k = 0; k < n; k++) {
    int x = k * DT_W / n, w = (k + 1) * DT_W / n - x;
    int bx = x + 3, bw = w - 6, by = EZ_KEYS_Y + 5, bh = EZ_KEYS_H - 9;
    bool main = (k == m->main_key);
    if (main) dt_rect(bx, by, bw, bh, T->accent);
    else { dt_rect(bx, by, bw, bh, T->panel); dt_frame(bx, by, bw, bh, 1, T->border); }
    dt_color_t c = main ? T->on_accent : T->accent_text;
    int cy = by + bh / 2;
    if (m->keys[k][0] == EZ_KEY_LEFT[0])       tri_left(x + w / 2, cy, 10, c);
    else if (m->keys[k][0] == EZ_KEY_RIGHT[0]) tri_right(x + w / 2, cy, 10, c);
    else if (m->keys[k][0] == EZ_KEY_PAUSE[0]) {
      dt_rect(x + w / 2 - 7, cy - 9, 5, 18, c);
      dt_rect(x + w / 2 + 2, cy - 9, 5, 18, c);
    }
    else if (m->keys[k][0] == EZ_KEY_FLIP[0]) {   // DISPLAY, then a triangle up and one down
      int tw = dt_text_width(&dt_font_bodyb, "DISPLAY"), lx = x + w / 2 - (tw + 36) / 2;
      dt_text(lx, cy - dt_font_bodyb.height / 2, &dt_font_bodyb, c, DT_LEFT, "DISPLAY");
      tri_up(lx + tw + 12, cy - 1, 6, c);
      tri_down(lx + tw + 28, cy + 1, 6, c);
    }
    else dt_text(x + w / 2, cy - dt_font_bodyb.height / 2, &dt_font_bodyb, c, DT_CENTER, m->keys[k]);
  }
}

static void banner(const ez_model_t *m) {
  if (!m->banner) return;
  int h = 24, y = EZ_KEYS_Y - h;
  dt_rect(0, y, DT_W, h, T->warn);
  dt_text(12, y + 4, &dt_font_body, T->on_accent, DT_LEFT, m->banner);
}

// Five squares, the first n filled, ending at x_right
static void rating(int x_right, int y, int s, int n) {
  int pitch = s + s / 2 - 1;
  int x = x_right - 4 * pitch - s;
  dt_color_t off = T->border;
  for (int i = 0; i < 5; i++) dt_rect(x + i * pitch, y, s, s, i < n ? T->accent : off);
}

// Label / value row between x0 and x1
static void row(int x0, int x1, int y, int h, const ez_item_t *it) {
  int ty = y + (h - dt_font_body.height) / 2;
  dt_text(x0 + 14, ty, &dt_font_small, T->muted, DT_LEFT, it->label);
  if (it->value)
    dt_text(x1 - 12, ty, &dt_font_body, it->good ? T->good : it->warn ? T->warn : T->strong, DT_RIGHT, it->value);
  dt_hline(x0, y + h - 1, x1 - x0, 1, T->rule);
}

// Word-wrapped text, returns the height used
static int wrap(int x, int y, int w, const dt_font_t *f, dt_color_t c, const char *s, int line_h) {
  char line[72];
  int lines = 0;
  while (*s) {
    int len = 0, fit = 0;
    while (s[len] && s[len] != '\n' && len < 71) {
      if (s[len] == ' ') {
        memcpy(line, s, len); line[len] = 0;
        if (dt_text_width(f, line) > w) break;
        fit = len;
      }
      len++;
    }
    if (!s[len] || s[len] == '\n') {
      memcpy(line, s, len); line[len] = 0;
      if (dt_text_width(f, line) <= w || !fit) fit = len;
    }
    if (!fit) fit = len;
    memcpy(line, s, fit); line[fit] = 0;
    dt_text(x, y + lines * line_h, f, c, DT_LEFT, dt_strdup(line));
    lines++;
    s += fit;
    if (*s == '\n') { s++; lines++; }       // a blank line between paragraphs
    while (*s == ' ') s++;
  }
  return lines * line_h;
}

// The big readout: label, huge digits with the unit, verdict with squares. Returns its bottom.
static int readout(const ez_model_t *m, int x0, int x1, int y) {
  int h = 142;
  dt_rect(x0, y, x1 - x0, h, T->panel);
  dt_rect(x0, y, 5, h, T->accent);
  if (m->big_label) dt_text(x0 + 16, y + 8, &dt_font_small, T->muted, DT_LEFT, m->big_label);
  if (m->big) {
    int w = dt_text_width(&dt_font_huge, m->big);
    dt_text(x0 + 12, y + 8, &dt_font_huge, T->strong, DT_LEFT, m->big);
    if (m->big_unit) dt_text(x0 + 18 + w, y + 54, &dt_font_big, T->text, DT_LEFT, m->big_unit);
  }
  int vy = y + 98;
  if (m->verdict)
    dt_text(x0 + 16, vy, &dt_font_big, m->verdict_good ? T->good : m->verdict_warn ? T->warn : T->text,
            DT_LEFT, m->verdict);
  if (m->rating) rating(x1 - 14, vy + 5, 13, m->rating);
  if (m->sub) {                                   // the bigger font where it fits
    const dt_font_t *f = dt_text_width(&dt_font_body, m->sub) <= x1 - x0 - 28 ? &dt_font_body : &dt_font_small;
    dt_text(x0 + 16, vy + 23, f, T->muted, DT_LEFT, m->sub);
  }
  return y + h;
}

static void rows_block(const ez_model_t *m, int x0, int x1, int y, int y1) {
  if (!m->n_rows) return;
  int h = (y1 - y) / m->n_rows;
  if (h > 30) h = 30;
  for (int i = 0; i < m->n_rows; i++) row(x0, x1, y + i * h, h, &m->rows[i]);
}

//------------------------------------------------------------------------------
// Spectrum chart
//------------------------------------------------------------------------------
typedef struct { int x, y, w, h; } box_t;

static int chart_y(const ez_model_t *m, const box_t *b, float db) {
  float t = (m->ref - db) / m->range;
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return b->y + (int)(t * (b->h - 1) + 0.5f);
}
static int chart_xi(const ez_model_t *m, const box_t *b, int i) {
  return b->x + (m->n_trace > 1 ? i * (b->w - 1) / (m->n_trace - 1) : 0);
}
static int chart_xf(const ez_model_t *m, const box_t *b, ez_freq_t f) {
  if (m->f_stop <= m->f_start || f <= m->f_start) return b->x;
  if (f >= m->f_stop) return b->x + b->w - 1;
  return b->x + (int)((float)(f - m->f_start) * (b->w - 1) / (float)(m->f_stop - m->f_start));
}

// Grid, labels, trace. The box is the plot area; labels go below it (18 px).
static void chart(const ez_model_t *m, const box_t *b, bool db_labels) {
  char buf[24];
  // shaded pass band (Filter Test)
  if (m->span_lo >= 0 && m->span_hi > m->span_lo) {
    int xa = chart_xi(m, b, m->span_lo), xb = chart_xi(m, b, m->span_hi);
    dt_rect(xa, b->y, xb - xa + 1, b->h, T->fill);
  }
  // horizontal grid every 10 dB
  int step = m->range > 60 ? 20 : 10;
  float top = floorf(m->ref / step) * step;
  for (float g = top; g >= m->ref - m->range; g -= step) {
    int y = chart_y(m, b, g);
    dt_hline(b->x, y, b->w, 1, T->grid);
    if (db_labels && y > b->y + 2 && y < b->y + b->h - 14) {
      ez_fmt_fixed(buf, g, 0);
      dt_text(b->x + 3, y + 1, &dt_font_small, T->muted, DT_LEFT, dt_strdup(buf));
    }
  }
  for (int i = 1; i < 10; i++) dt_vline(b->x + i * b->w / 10, b->y, b->h, 1, T->grid);
  dt_frame(b->x, b->y, b->w, b->h, 1, T->border);
  // limit line
  if (!isnan(m->limit)) {
    int y = chart_y(m, b, m->limit);
    dt_hdash(b->x, y, b->w, 1, 6, 4, T->warn);
    if (m->limit_label) dt_text(b->x + b->w - 4, y - 15, &dt_font_small, T->warn, DT_RIGHT, m->limit_label);
  }
  // target
  if (m->target >= m->f_start && m->target <= m->f_stop && m->target)
    dt_vdash(chart_xf(m, b, m->target), b->y, b->h, 1, 4, 4, T->muted);
  // trace
  // Trace: one point per group of samples, the highest of the group (a spectrum
  // must not lose a narrow peak), sent in chunks that share their end point
  if (m->trace && m->n_trace > 1) {
    int n = m->n_trace, np = n;
    if (np > EZ_POLY_MAX) np = EZ_POLY_MAX;
    if (np > b->w) np = b->w;
    int16_t pts[2 * 32];
    int k = 0;
    for (int j = 0; j < np; j++) {
      int i0 = j * n / np, i1 = (j + 1) * n / np;
      float v = m->trace[i0];
      for (int i = i0 + 1; i < i1; i++) if (m->trace[i] > v) v = m->trace[i];
      pts[2 * k] = b->x + (np > 1 ? j * (b->w - 1) / (np - 1) : 0);
      pts[2 * k + 1] = chart_y(m, b, v);
      if (++k == 32 || j == np - 1) {
        dt_polyline(pts, k, 2, T->trace);
        pts[0] = pts[2 * (k - 1)]; pts[1] = pts[2 * (k - 1) + 1];
        k = 1;
      }
    }
  }
  // marker
  if (m->marker >= 0 && m->marker < m->n_trace) {
    int x = chart_xi(m, b, m->marker), y = chart_y(m, b, m->trace[m->marker]);
    dt_vline(x, b->y, b->h, 1, T->strong);
    tri_down(x, y - 9, 6, T->strong);
  }
  // frequency labels
  int ly = b->y + b->h + 2;
  ez_fmt_freq(buf, m->f_start, 3);
  dt_text(b->x, ly, &dt_font_small, T->muted, DT_LEFT, dt_strdup(buf));
  ez_fmt_freq(buf, m->f_stop, 3);
  dt_text(b->x + b->w, ly, &dt_font_small, T->muted, DT_RIGHT, dt_strdup(buf));
}

//------------------------------------------------------------------------------
// Screens
//------------------------------------------------------------------------------
#define LW 250                              // left column of the readout screens

static void build_menu(const ez_model_t *m) {
  int lw = 300, y = EZ_STATUS_H;
  int rh = (EZ_KEYS_Y - EZ_STATUS_H) / (m->n_items ? m->n_items : 1);
  if (rh > 44) rh = 44;
  char num[4];
  for (int i = 0; i < m->n_items; i++, y += rh) {
    const ez_item_t *it = &m->items[i];
    bool sel = (i == m->sel);
    if (sel) { dt_rect(0, y, lw, rh - 1, T->panel); dt_rect(0, y, 6, rh - 1, T->accent); }
    dt_hline(0, y + rh - 1, lw, 1, T->rule);
    num[0] = '0'; num[1] = '1' + i; num[2] = 0;
    dt_text(18, y + (rh - dt_font_small.height) / 2, &dt_font_small, T->text, DT_LEFT, dt_strdup(num));
    dt_text(42, y + (rh - dt_font_big.height) / 2, &dt_font_big, sel ? T->accent_text : T->text, DT_LEFT, it->label);
    int r = lw - 12;
    if (sel) { tri_right(r - 4, y + rh / 2, 6, T->accent_text); r -= 16; }
    if (it->value)
      dt_text(r, y + (rh - dt_font_small.height) / 2, &dt_font_small,
              it->good ? T->good : it->warn ? T->warn : T->text, DT_RIGHT, it->value);
  }
  // note panel
  dt_vline(lw, EZ_STATUS_H, EZ_KEYS_Y - EZ_STATUS_H, 1, T->border);
  int nx = lw + 18, nw = DT_W - nx - 14;
  // the heading; too wide for the panel ("Transmitter Check"): on two lines
  int ny = EZ_STATUS_H + 46;
  if (m->n_items) {
    ny = EZ_STATUS_H + 12 + wrap(nx, EZ_STATUS_H + 12, nw, &dt_font_big, T->accent_text, m->items[m->sel].label, 25) + 9;
  }
  if (m->note) wrap(nx, ny, nw, &dt_font_body, T->para, m->note, 19);
}

static void build_list(const ez_model_t *m) {
  int y = EZ_STATUS_H, rh = (EZ_KEYS_Y - EZ_STATUS_H) / (m->n_items ? m->n_items : 1);
  if (rh > 34) rh = 34;
  for (int i = 0; i < m->n_items; i++, y += rh) {
    const ez_item_t *it = &m->items[i];
    bool sel = (i == m->sel);
    if (sel) { dt_rect(0, y, DT_W, rh - 1, T->panel); dt_rect(0, y, 6, rh - 1, T->accent); }
    dt_hline(0, y + rh - 1, DT_W, 1, T->rule);
    dt_text(20, y + (rh - dt_font_big.height) / 2, &dt_font_big, sel ? T->accent_text : T->text, DT_LEFT, it->label);
    if (it->value)
      dt_text(DT_W - 16, y + (rh - dt_font_body.height) / 2, &dt_font_body,
              it->good ? T->good : it->warn ? T->warn : T->text, DT_RIGHT, it->value);
  }
}

// Signal Check, Transmitter Check and Filter Test share this: readout and rows
// on the left, a chart on the right
static void build_readout_chart(const ez_model_t *m, bool bars) {
  int bottom = m->banner ? EZ_KEYS_Y - 24 : EZ_KEYS_Y;
  int y = readout(m, 0, LW, EZ_STATUS_H);
  rows_block(m, 0, LW, y, bottom);
  dt_vline(LW, EZ_STATUS_H, bottom - EZ_STATUS_H, 1, T->border);
  box_t b = {LW + 12, EZ_STATUS_H + 12, DT_W - LW - 24, bottom - EZ_STATUS_H - 12 - 22};
  if (!bars) { chart(m, &b, true); return; }
  // Transmitter Check: one bar per harmonic in dBc, the fundamental as 0 dBc
  char buf[16];
  float range = 80.0f;
  int ax = 40;                                   // room for the dBc labels
  int n = m->n_harm + 1, pitch = (b.w - ax) / n, bw = pitch * 3 / 5;
  for (int g = 0; g <= 80; g += 20) {
    int gy = b.y + (int)(g / range * (b.h - 1));
    dt_hline(b.x, gy, b.w, 1, T->grid);
    buf[0] = 0;
    if (g) { char *p = buf; *p++ = '-'; ez_fmt_uint(p, g); } else cat(buf, "0 dBc");
    if (gy > b.y + 2 || !g) dt_text(b.x + 3, gy + 1, &dt_font_small, T->muted, DT_LEFT, dt_strdup(buf));
  }
  int ly = b.y + (int)(-m->limit / range * (b.h - 1));
  for (int i = 0; i < n; i++) {
    float dbc = i ? m->harm[i - 1] : 0.0f;
    int x = b.x + ax + i * pitch + (pitch - bw) / 2;
    int top = b.y + (int)(-dbc / range * (b.h - 1));
    if (top < b.y) top = b.y;
    if (top > b.y + b.h - 3) top = b.y + b.h - 3;   // below -80 dBc: a stub, still visible
    bool high = i && dbc > m->limit;
    dt_rect(x, top, bw, b.y + b.h - top, i == 0 ? T->accent : high ? T->warn : T->good);
    char *p = ez_fmt_uint(buf, i + 1); cat(p, "H");
    dt_text(x + bw / 2, b.y + b.h + 2, &dt_font_smallb, T->text, DT_CENTER, dt_strdup(buf));
    if (i) {
      ez_fmt_fixed(buf, dbc, 0);
      int ty = top - 16; if (ty < b.y + 2) ty = b.y + 2;
      dt_text(x + bw / 2, ty, &dt_font_small, high ? T->warn : T->text, DT_CENTER, dt_strdup(buf));
    }
  }
  dt_hdash(b.x, ly, b.w, 1, 6, 4, T->warn);
  if (m->limit_label) dt_text(b.x + b.w - 4, ly - 15, &dt_font_small, T->warn, DT_RIGHT, m->limit_label);
  dt_frame(b.x, b.y, b.w, b.h, 1, T->border);
}

// Waterfall colors as in the tinySA firmware: blue (weak), green, red (strong)
uint16_t ez_wf_pixel(float dbm, float lo) {
  int ratio = (int)((dbm - lo) * (510.0f / EZ_WF_RANGE));
  int b = 255 - ratio, r = ratio - 255;
  if (b > 255) b = 255;
  if (b < 0) b = 0;
  if (r > 255) r = 255;
  if (r < 0) r = 0;
  int g = 255 - b - r, c[3] = {r, g, b};
  for (int i = 0; i < 3; i++) {
    int x = c[i];
    c[i] = x < 64 ? x * 2 : x < 128 ? 128 + (x - 64) : x < 192 ? 192 + (x - 128) / 2 : 225 + (x - 192) / 4;
    if (c[i] > 255) c[i] = 255;
  }
  uint16_t v = DT_RGB(c[0], c[1], c[2]);
  return (uint16_t)((v >> 8) | (v << 8));         // byte order of the display
}

void ez_wf_row(uint16_t *out, int w, const float *trace, int n, float lo) {
  for (int x = 0; x < w; x++) {
    int i0 = x * n / w, i1 = (x + 1) * n / w;
    if (i1 <= i0) i1 = i0 + 1;
    float v = trace[i0];
    for (int i = i0 + 1; i < i1 && i < n; i++) if (trace[i] > v) v = trace[i];
    out[x] = ez_wf_pixel(v, lo);
  }
}

void ez_wf_bar(uint16_t *out, float lo) {
  for (int x = 0; x < EZ_WF_BAR_W; x++) {
    uint16_t c = ez_wf_pixel(lo + x * EZ_WF_RANGE / (EZ_WF_BAR_W - 1), lo);
    for (int y = 0; y < EZ_WF_BAR_H; y++) out[y * EZ_WF_BAR_W + x] = c;
  }
}

static void build_scan(const ez_model_t *m) {
  char buf[24];
  box_t b = {12, EZ_STATUS_H + 8, DT_W - 24, 94};
  chart(m, &b, true);
  // numbers over the peaks
  for (int i = 0; i < m->n_peaks; i++) {
    int x = chart_xf(m, &b, m->peaks[i].freq), y = chart_y(m, &b, m->peaks[i].level) - 18;
    if (y < b.y + 1) y = b.y + 1;
    ez_fmt_uint(buf, i + 1);
    bool sel = (i == m->sel);
    if (sel) dt_rect(x - 7, y - 1, 14, 16, T->accent);
    dt_text(x, y, &dt_font_smallb, sel ? T->on_accent : T->strong, DT_CENTER, dt_strdup(buf));
  }
  int y = b.y + b.h + 22, rh = 22;
  if (m->wf) {                                    // the waterfall in place of the list
    dt_hline(0, y - 1, DT_W, 1, T->border);
    dt_text(20, y + 3, &dt_font_small, T->muted, DT_LEFT, "WATERFALL");
    if (m->wf_note)
      dt_text(DT_W - 16, y + 3, &dt_font_smallb, T->accent_text, DT_RIGHT, m->wf_note);
    else {
      ez_fmt_fixed(buf, m->wf_lo, 0);
      dt_text(EZ_WF_BAR_X - 6, y + 3, &dt_font_small, T->muted, DT_RIGHT, dt_strdup(buf));
      char *e = ez_fmt_fixed(buf, m->wf_lo + EZ_WF_RANGE, 0); cat(e, " dBm");
      dt_text(EZ_WF_BAR_X + EZ_WF_BAR_W + 6, y + 3, &dt_font_small, T->muted, DT_LEFT, dt_strdup(buf));
    }
    dt_rect(0, EZ_WF_Y, DT_W, EZ_WF_BOT - EZ_WF_Y, DT_RGB(0, 0, 0));
    return;
  }
  // list of the strongest signals
  dt_hline(0, y - 1, DT_W, 1, T->border);
  dt_text(20, y + 3, &dt_font_small, T->muted, DT_LEFT, "#");
  dt_text(48, y + 3, &dt_font_small, T->muted, DT_LEFT, "FREQUENCY");
  dt_text(222, y + 3, &dt_font_small, T->muted, DT_RIGHT, "LEVEL");
  dt_text(292, y + 3, &dt_font_small, T->muted, DT_RIGHT, "POWER mW");
  dt_text(312, y + 3, &dt_font_small, T->muted, DT_LEFT, "STRENGTH");
  dt_text(DT_W - 16, y + 3, &dt_font_small, T->muted, DT_RIGHT, "USUALLY");
  y += 20;
  if (!m->n_peaks)
    dt_text(DT_W / 2, y + 18, &dt_font_body, T->muted, DT_CENTER,
            m->note ? m->note : m->n_trace ? "No signals above the noise" : "Measuring ...");
  int shown = m->n_peaks;
  int room = ((m->banner ? EZ_KEYS_Y - 24 : EZ_KEYS_Y) - y) / rh;
  if (shown > room) shown = room;
  for (int i = 0; i < shown; i++, y += rh) {
    const ez_peak_t *p = &m->peaks[i];
    bool sel = (i == m->sel);
    if (sel) { dt_rect(0, y, DT_W, rh - 1, T->panel); dt_rect(0, y, 6, rh - 1, T->accent); }
    int ty = y + 3;
    ez_fmt_uint(buf, i + 1);
    dt_text(20, ty, &dt_font_bodyb, sel ? T->accent_text : T->muted, DT_LEFT, dt_strdup(buf));
    ez_fmt_freq(buf, p->freq, 4);
    dt_text(48, ty, &dt_font_bodyb, sel ? T->accent_text : T->strong, DT_LEFT, dt_strdup(buf));
    char *e = ez_fmt_fixed(buf, p->level, 1); cat(e, " dBm");
    dt_text(222, ty, &dt_font_body, T->text, DT_RIGHT, dt_strdup(buf));
    ez_fmt_mw(buf, p->level, false);            // the unit is in the heading
    dt_text(292, ty, &dt_font_body, T->text, DT_RIGHT, dt_strdup(buf));
    // strength bar from -120 to -20 dBm
    float t = (p->level + 120.0f) / 100.0f;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    dt_rect(312, y + 7, 60, 7, T->border);
    dt_rect(312, y + 7, (int)(t * 60), 7, T->accent);
    if (p->name) dt_text(DT_W - 16, ty, &dt_font_body, T->muted, DT_RIGHT, p->name);
    dt_hline(0, y + rh - 1, DT_W, 1, T->rule);
  }
}

#define GEN_W 340
static void gen_field(int y, int h, const char *label, const char *value, const dt_font_t *f,
                      const char *unit, bool sel) {
  if (sel) { dt_rect(0, y, GEN_W, h - 1, T->panel); dt_rect(0, y, 6, h - 1, T->accent); }
  dt_hline(0, y + h - 1, GEN_W, 1, T->rule);
  dt_text(20, y + 8, &dt_font_small, sel ? T->accent_text : T->muted, DT_LEFT, label);
  int w = dt_text_width(f, value);
  int vy = y + 24 + (h - 24 - f->height) / 2;
  dt_text(18, vy, f, sel ? T->strong : T->text, DT_LEFT, value);
  if (unit) dt_text(24 + w, vy + f->ascent - dt_font_big.ascent, &dt_font_big, T->text, DT_LEFT, unit);
}

static void build_gen(const ez_model_t *m) {
  int y = EZ_STATUS_H;
  gen_field(y, 112, "FREQUENCY", m->gen_freq, &dt_font_huge, "MHz", m->gen_field == 0);
  gen_field(y + 112, 68, "LEVEL", m->gen_level, &dt_font_title, "dBm", m->gen_field == 1);
  gen_field(y + 180, 68, "MODULATION", m->gen_mod, &dt_font_title, NULL, m->gen_field == 2);
  // output state
  int x0 = GEN_W;
  dt_vline(x0, EZ_STATUS_H, EZ_KEYS_Y - EZ_STATUS_H, 1, T->border);
  int bx = x0 + 16, bw = DT_W - bx - 16, by = EZ_STATUS_H + 16, bh = 96;
  if (m->gen_on) dt_rect(bx, by, bw, bh, T->good);
  else dt_frame(bx, by, bw, bh, 2, T->border);
  dt_text(bx + bw / 2, by + 14, &dt_font_small, m->gen_on ? T->on_accent : T->muted, DT_CENTER, "OUTPUT");
  dt_text(bx + bw / 2, by + 36, &dt_font_title, m->gen_on ? T->on_accent : T->muted, DT_CENTER, m->gen_on ? "ON" : "OFF");
  if (m->gen_step) {
    dt_text(bx, by + bh + 16, &dt_font_small, T->muted, DT_LEFT, "JOG STEP");
    dt_text(bx + bw, by + bh + 14, &dt_font_bodyb, T->accent_text, DT_RIGHT, m->gen_step);
  }
  if (m->note) wrap(bx, by + bh + 44, bw, &dt_font_small, T->para, m->note, 16);
}

static void port_box(int x, int y, const char *name, const char *sub) {
  dt_rect(x, y, 96, 44, T->panel);
  dt_frame(x, y, 96, 44, 2, T->accent);
  dt_text(x + 48, y + 5, &dt_font_bodyb, T->accent_text, DT_CENTER, name);
  dt_text(x + 48, y + 24, &dt_font_small, T->muted, DT_CENTER, sub);
}

// Filter Test reference: the noise source straight into RF. m->verdict: progress line
static void build_normalize(const ez_model_t *m) {
  int y = EZ_STATUS_H + 20;
  dt_text(24, y, &dt_font_title, T->strong, DT_LEFT, "Noise source straight to RF");
  int ax = 60, bx = 300, py = y + 52;
  port_box(ax, py, "NOISE", "source");
  port_box(bx, py, "RF", "tinySA input");
  int16_t c[8] = {(int16_t)(ax + 48), (int16_t)(py + 44), (int16_t)(ax + 48), (int16_t)(py + 76),
                  (int16_t)(bx + 48), (int16_t)(py + 76), (int16_t)(bx + 48), (int16_t)(py + 44)};
  dt_polyline(c, 4, 4, T->accent);
  dt_text((ax + bx + 96) / 2, py + 82, &dt_font_small, T->muted, DT_CENTER,
          "the cables and adapters the filter will use, without the filter");
  int ny = py + 106;
  if (m->verdict) {
    dt_text(24, ny, &dt_font_bodyb, m->verdict_warn ? T->warn : T->accent_text, DT_LEFT, m->verdict);
    ny += 24;
  }
  if (m->note) wrap(24, ny, DT_W - 48, &dt_font_body, T->para, m->note, 19);
}

// Self test. Before it runs: the cable from CAL to RF. Then: a headline (m->verdict),
// the tests in two columns, the hint (m->banner) above the keys.
static void build_selftest(const ez_model_t *m) {
  if (!m->st_n) {
    int y = EZ_STATUS_H + 20;
    dt_text(24, y, &dt_font_title, T->strong, DT_LEFT, "Connect CAL to RF");
    int ax = 60, bx = 300, py = y + 52;
    port_box(ax, py, "CAL", "output");
    port_box(bx, py, "RF", "input");
    int16_t c[8] = {(int16_t)(ax + 48), (int16_t)(py + 44), (int16_t)(ax + 48), (int16_t)(py + 76),
                    (int16_t)(bx + 48), (int16_t)(py + 76), (int16_t)(bx + 48), (int16_t)(py + 44)};
    dt_polyline(c, 4, 4, T->accent);
    dt_text((ax + bx + 96) / 2, py + 82, &dt_font_small, T->muted, DT_CENTER, "the short cable that came with the tinySA");
    if (m->note) wrap(24, py + 106, DT_W - 48, &dt_font_body, T->para, m->note, 19);
    return;
  }
  static const char *const word[4] = {"WAITING", "PASS", "FAIL", "CRITICAL"};
  int y = EZ_STATUS_H + 8;
  if (m->verdict)
    dt_text(16, y, &dt_font_big, m->verdict_good ? T->good : m->verdict_warn ? T->warn : T->accent_text,
            DT_LEFT, m->verdict);
  y += 34;
  dt_hline(0, y - 4, DT_W, 1, T->border);
  int rows = (m->st_n + 1) / 2, rh = 26, cw = DT_W / 2;
  int bottom = m->banner ? EZ_KEYS_Y - 24 : EZ_KEYS_Y;
  if (rows * rh > bottom - y) rh = (bottom - y) / rows;
  char num[4];
  for (int i = 0; i < m->st_n; i++) {
    int x = (i / rows) * cw, ry = y + (i % rows) * rh;
    uint8_t st = m->st_status[i] < 4 ? m->st_status[i] : 0;
    bool cur = (i == m->st_cur);
    dt_color_t c = cur ? T->accent_text : st == 1 ? T->good : st == 2 ? T->warn : st == 3 ? T->accent : T->muted;
    if (cur) dt_rect(x, ry, cw - 1, rh - 1, T->panel);
    char *e = ez_fmt_uint(num, i + 1); (void)e;
    dt_text(x + 34, ry + (rh - dt_font_body.height) / 2, &dt_font_bodyb, T->text, DT_RIGHT, dt_strdup(num));
    int tx = x + 46;
    const char *w = cur ? "RUNNING" : word[st];
    dt_text(tx, ry + (rh - dt_font_body.height) / 2, &dt_font_bodyb, c, DT_LEFT, w);
    if (!cur && st >= 2 && m->st_cause[i] && m->st_cause[i][0])
      dt_text(tx + dt_text_width(&dt_font_bodyb, w) + 10, ry + (rh - dt_font_small.height) / 2,
              &dt_font_small, T->para, DT_LEFT, m->st_cause[i]);
    dt_hline(x, ry + rh - 1, cw - 1, 1, T->rule);
  }
  dt_vline(cw - 1, y - 4, rows * rh + 4, 1, T->border);
}

// Transmitter Check, full screen: one row per harmonic with its frequency, its value
// (the fundamental 1H in dBm, the harmonics in dBc) and a bar for the dBc
// (0 to -80, longer = stronger), the limit as a dashed line.
// m->limit: the limit in dBc; m->verdict / m->sub: the summary line under the rows.
static void build_txdetail(const ez_model_t *m) {
  char buf[24];
  int y = EZ_STATUS_H + 4;
  dt_text(14, y + 2, &dt_font_small, T->muted, DT_LEFT, "HARMONIC");
  dt_text(96, y + 2, &dt_font_small, T->muted, DT_LEFT, "FREQUENCY");
  dt_text(330, y + 2, &dt_font_small, T->muted, DT_RIGHT, "LEVEL");
  int bx = 342, bw = DT_W - bx - 12;
  y += 20;
  dt_hline(0, y - 1, DT_W, 1, T->border);
  int bottom = (m->banner ? EZ_KEYS_Y - 24 : EZ_KEYS_Y) - 28;
  int n = m->hn ? m->hn : 1, rh = (bottom - y) / n;
  if (rh > 34) rh = 34;
  float lim = isnan(m->limit) ? -200 : m->limit;
  for (int k = 0; k < m->hn; k++) {
    int ry = y + k * rh, ty = ry + (rh - dt_font_big.height) / 2, sy = ry + (rh - dt_font_body.height) / 2;
    char *p = ez_fmt_uint(buf, k + 1); cat(p, "H");
    dt_text(18, ty, &dt_font_big, k ? T->strong : T->accent_text, DT_LEFT, dt_strdup(buf));
    if (m->hf[k]) { ez_fmt_freq(buf, m->hf[k], 4); dt_text(96, sy, &dt_font_body, T->text, DT_LEFT, dt_strdup(buf)); }
    if (!m->hval[k]) {
      dt_text(330, sy, &dt_font_body, T->muted, DT_RIGHT, m->hf[k] ? "not measured" : "-");
    } else {
      float dbc = m->hdbm[k] - m->hdbm[0];
      bool high = k && dbc > lim;
      dt_color_t c = k == 0 ? T->accent : high ? T->warn : T->good;
      // the value and its unit: 1H in dBm, the harmonics in dBc
      if (k == 0) ez_fmt_fixed(buf, m->hdbm[0], 1);
      else ez_fmt_fixed(buf, dbc, 0);
      const char *unit = k == 0 ? "dBm" : "dBc";
      int uw = dt_text_width(&dt_font_body, unit);
      dt_text(330, sy, &dt_font_body, T->muted, DT_RIGHT, unit);
      dt_text(330 - uw - 6, ty, &dt_font_big, k == 0 ? T->strong : high ? T->warn : T->good, DT_RIGHT, dt_strdup(buf));
      float t = (dbc + 80.0f) / 80.0f;
      if (t < 0.02f) t = 0.02f;
      if (t > 1) t = 1;
      dt_rect(bx, ry + 7, bw, rh - 14, T->panel);
      dt_rect(bx, ry + 7, (int)(t * bw), rh - 14, c);
    }
    dt_hline(0, ry + rh - 1, DT_W, 1, T->rule);
  }
  // the limit across the bars
  if (lim > -80 && lim < 0) {
    int lx = bx + (int)((lim + 80.0f) / 80.0f * bw);
    dt_vdash(lx, y - 2, n * rh + 2, 1, 4, 3, T->warn);
    ez_fmt_fixed(buf, lim, 0);
    dt_text(lx, EZ_STATUS_H + 6, &dt_font_small, T->warn, DT_CENTER, dt_strdup(buf));
  }
  int sy = y + n * rh + 6;
  if (m->verdict)
    dt_text(14, sy, &dt_font_bodyb, m->verdict_good ? T->good : m->verdict_warn ? T->warn : T->text, DT_LEFT, m->verdict);
  if (m->sub)
    dt_text(DT_W - 12, sy + 1, &dt_font_body, T->para, DT_RIGHT, m->sub);
}

// Keypad: 4 x 4 keys under the value
const uint8_t ez_kp_order[16] = {
  7, 8, 9, EZ_KP_BACK,
  4, 5, 6, EZ_KP_GHZ,
  1, 2, 3, EZ_KP_MHZ,
  0, EZ_KP_DOT, EZ_KP_CANCEL, EZ_KP_KHZ };
static const char *const kp_label[EZ_KP_COUNT] = {
  "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "DEL", "GHz", "MHz", "kHz", "CANCEL" };
#define KP_Y 96
#define KP_H ((DT_H - KP_Y) / 4)
#define KP_W (DT_W / 4)

int ez_keypad_at(int x, int y) {
  if (y < KP_Y || x < 0 || x >= DT_W || y >= DT_H) return -1;
  int r = (y - KP_Y) / KP_H, c = x / KP_W;
  if (r > 3) r = 3;
  return r * 4 + c;
}

static void build_keypad(const ez_model_t *m) {
  int y = EZ_STATUS_H;
  dt_text(20, y + 10, &dt_font_small, T->muted, DT_LEFT, m->kp_hint ? m->kp_hint : "TYPE THE FREQUENCY, THEN ITS UNIT");
  dt_rect(14, y + 30, DT_W - 28, 40, T->panel);
  dt_frame(14, y + 30, DT_W - 28, 40, 1, T->accent);
  dt_text(DT_W - 26, y + 36, &dt_font_title, T->strong, DT_RIGHT, m->kp_value && m->kp_value[0] ? m->kp_value : "0");
  for (int i = 0; i < 16; i++) {
    int k = ez_kp_order[i];
    int x = (i % 4) * KP_W, ky = KP_Y + (i / 4) * KP_H;
    if (m->kp_plain && (k == EZ_KP_DOT || k == EZ_KP_GHZ || k == EZ_KP_KHZ)) continue;   // not used
    bool unit = (k == EZ_KP_GHZ || k == EZ_KP_MHZ || k == EZ_KP_KHZ);
    bool sel = (i == m->kp_sel);
    int bx = x + 3, by = ky + 3, bw = KP_W - 6, bh = KP_H - 6;
    if (sel) dt_rect(bx, by, bw, bh, T->accent);
    else { dt_rect(bx, by, bw, bh, T->panel); dt_frame(bx, by, bw, bh, 1, unit ? T->accent : T->border); }
    const dt_font_t *f = k <= EZ_KP_DOT ? &dt_font_title : &dt_font_bodyb;
    if (k == EZ_KP_GHZ || k == EZ_KP_MHZ || k == EZ_KP_KHZ) f = &dt_font_big;
    dt_text(x + KP_W / 2, ky + (KP_H - f->height) / 2, f, sel ? T->on_accent : unit ? T->accent_text : T->text,
            DT_CENTER, m->kp_plain && k == EZ_KP_MHZ ? "OK" : kp_label[k]);
  }
}

static void build_soon(const ez_model_t *m) {
  dt_text(DT_W / 2, 110, &dt_font_title, T->strong, DT_CENTER, m->title);
  dt_text(DT_W / 2, 160, &dt_font_body, T->para, DT_CENTER, "This screen comes in a later EasySA version.");
}

static void message(const ez_model_t *m) {
  int w = dt_text_width(&dt_font_big, m->msg) + 60;
  if (w > DT_W - 40) w = DT_W - 40;
  int x = (DT_W - w) / 2, y = 120;
  dt_rect(x, y, w, 64, T->panel);
  dt_frame(x, y, w, 64, 2, T->accent);
  dt_text(DT_W / 2, y + 20, &dt_font_big, T->strong, DT_CENTER, m->msg);
}

// An explanation in place of the screen (the keys stay): one tap closes it
static void build_info(const ez_model_t *m) {
  int x = 20, y = EZ_STATUS_H + 12;
  dt_text(x, y, &dt_font_big, T->accent_text, DT_LEFT, m->info_title);
  y += 34;
  for (int i = 0; i < 2; i++)
    if (m->info_big[i]) { dt_text(x, y, &dt_font_big, T->strong, DT_LEFT, m->info_big[i]); y += 28; }
  y += 8;
  dt_hline(x, y, DT_W - 2 * x, 1, T->rule);
  y += 10;
  if (m->info) y += wrap(x, y, DT_W - 2 * x, &dt_font_body, T->para, m->info, 19) + 8;
  if (m->info2) wrap(x, y, DT_W - 2 * x, &dt_font_body, T->para, m->info2, 19);
}

// The greeting at power on: two lines in a box, the first n0 / n1 letters, a cursor
// after the text of line cur (-1: none)
void ez_build_greeting(int theme, const char *l0, int n0, const char *l1, int n1, int cur) {
  T = &ez_themes[theme < EZ_THEME_COUNT ? theme : 0];
  dt_gfx_begin(T->bg);
  int w = 420, h = EZ_GREET_H, x = (DT_W - w) / 2, y = EZ_GREET_Y;
  dt_rect(x, y, w, h, T->panel);
  dt_frame(x, y, w, h, 2, T->accent);
  const char *l[2] = {l0, l1};
  int n[2] = {n0, n1};
  char b[48];
  for (int i = 0; i < 2; i++) {
    int k = n[i] < (int)sizeof b - 1 ? n[i] : (int)sizeof b - 1;
    memcpy(b, l[i], k);
    b[k] = 0;
    int ty = y + 26 + i * 40;
    if (k) dt_text(x + 24, ty, &dt_font_big, T->accent_text, DT_LEFT, dt_strdup(b));
    if (cur == i) dt_rect(x + 24 + (k ? dt_text_width(&dt_font_big, b) + 3 : 0), ty + 2, 12, 20, T->accent);
  }
}

void ez_build(const ez_model_t *m) {
  T = &ez_themes[m->theme < EZ_THEME_COUNT ? m->theme : 0];
  dt_gfx_begin(T->bg);
  status_bar(m);
  if (m->info_title) build_info(m);
  else switch (m->screen) {
  case EZ_SCR_MENU:      build_menu(m); break;
  case EZ_SCR_LIST:      build_list(m); break;
  case EZ_SCR_SIGNAL:
  case EZ_SCR_FILTER:    build_readout_chart(m, false); break;
  case EZ_SCR_TX:        build_readout_chart(m, true); break;
  case EZ_SCR_SCAN:      build_scan(m); break;
  case EZ_SCR_GEN:       build_gen(m); break;
  case EZ_SCR_NORMALIZE: build_normalize(m); break;
  case EZ_SCR_KEYPAD:    build_keypad(m); break;
  case EZ_SCR_SOON:      build_soon(m); break;
  case EZ_SCR_SELFTEST:  build_selftest(m); break;
  case EZ_SCR_TXDETAIL:  build_txdetail(m); break;
  }
  banner(m);
  if (m->screen != EZ_SCR_KEYPAD) soft_keys(m);
  if (m->msg) message(m);
}
