/*
 * EasySA Lite: drawing in boxes, see ezl_gfx.h.
 * GPL v3 or later, same as the tinySA firmware.
 */
#include <string.h>
#include "ezl_gfx.h"

// The firmware's fonts (Font5x7.c, Font7x13b.c, Font10x14.c, numfont20x22.c)
extern const uint8_t x5x7_bits[];
extern const uint8_t x7x11b_bits[];
extern const uint8_t x10x14_bits[];
extern const uint8_t numfont16x22[];
#define FIRST_CHAR 0x16

static const uint8_t font_h[EZL_F_COUNT] = {7, 11, 14, 28, 22, 44};

int ezl_font_h(int font) { return font_h[font]; }

// Index into the digit font: 0-9, '.', '-'; anything else: -1
static int num_index(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c == '.') return 10;
  if (c == '-') return 11;
  return -1;
}

// Width of one character in font pixels (before scaling), and where its bits are
static int glyph(int font, uint8_t c, const uint8_t **bits)
{
  switch (font) {
  case EZL_F_S:
    *bits = &x5x7_bits[(c - FIRST_CHAR) * 7];
    return 8 - (**bits & 7);
  case EZL_F_M:
    *bits = &x7x11b_bits[(c - FIRST_CHAR) * 11];
    return 8 - (**bits & 7);
  case EZL_F_L: case EZL_F_XL:
    *bits = &x10x14_bits[(c - FIRST_CHAR) * 2 * 14];
    return 14 - ((*bits)[1] & 7);
  default: {
    int i = num_index(c);
    if (i < 0) { *bits = 0; return 8; }       // a gap
    *bits = &numfont16x22[i * 2 * 22];
    return i == 10 ? 8 : 16;                  // the dot: its left half
  }
  }
}

static int scale(int font) { return font == EZL_F_XL || font == EZL_F_NUM2 ? 2 : 1; }

int ezl_text_w(int font, const char *s)
{
  int w = 0;
  const uint8_t *b;
  while (*s) w += glyph(font, (uint8_t)*s++, &b);
  return w * scale(font);
}

// Is pixel (px, py) of a glyph set? Fonts 5x7 and 7x11: one byte a row;
// 10x14 and digits: two bytes a row, MSB first.
static bool glyph_bit(int font, const uint8_t *bits, int px, int py)
{
  if (font <= EZL_F_M) return (bits[py] << px) & 0x80;
  return (((uint16_t)bits[py * 2] << 8 | bits[py * 2 + 1]) << px) & 0x8000;
}

//------------------------------------------------------------------------------
// The box
//------------------------------------------------------------------------------
enum { I_RECT, I_DASH, I_TEXT };
typedef struct {                  // 16 bytes
  int16_t x, y, w, h;
  const char *s;
  ezl_color_t c;
  uint8_t kind, font;
} item_t;

#define ITEMS_MAX 28
static item_t items[ITEMS_MAX];
static uint8_t n_items, pool_n;
#define ezl_chart_cache (ezl_mem + EZL_MEM_CHART)

const char *ezl_keep(const char *s)
{
  int len = strlen(s) + 1;
  if (pool_n + len > EZL_POOL_SIZE) return "";
  char *d = (char *)ezl_mem + EZL_MEM_POOL + pool_n;
  memcpy(d, s, len);
  pool_n += len;
  return d;
}
static int16_t bx, by, bw, bh;
static ezl_color_t bbg;

static struct {
  bool on;
  int16_t x, y, w, h, marker, target_x, limit_y;
  const float *v;
  int n;
  float ref, range;
  ezl_color_t trace, grid, mark, dash;
} chart;

void ezl_begin(int x, int y, int w, int h, ezl_color_t bg)
{
  bx = x; by = y; bw = w; bh = h; bbg = bg;
  n_items = 0;
  pool_n = 0;
  chart.on = false;
}

static item_t *add(int kind, int x, int y, int w, int h, ezl_color_t c)
{
  if (n_items >= ITEMS_MAX) return NULL;
  item_t *it = &items[n_items++];
  it->kind = kind; it->x = x; it->y = y; it->w = w; it->h = h; it->c = c;
  return it;
}

void ezl_rect(int x, int y, int w, int h, ezl_color_t c) { add(I_RECT, x, y, w, h, c); }

void ezl_dash(int x, int y, int w, int h, ezl_color_t c) { add(I_DASH, x, y, w, h, c); }

void ezl_text(int x, int y, int font, ezl_color_t c, int align, const char *s)
{
  if (!s || !*s) return;
  int w = ezl_text_w(font, s);
  if (align == EZL_CENTER) x -= w / 2;
  else if (align == EZL_RIGHT) x -= w;
  item_t *it = add(I_TEXT, x, y, w, font_h[font], c);
  if (it) { it->font = font; it->s = s; }
}

void ezl_chart(int x, int y, int w, int h, const float *v, int n, float ref, float range,
               ezl_color_t trace, ezl_color_t grid, int marker, ezl_color_t mark,
               int target_x, int limit_y, ezl_color_t dash)
{
  chart.on = true;
  chart.x = x; chart.y = y; chart.w = w; chart.h = h;
  chart.v = v; chart.n = n; chart.ref = ref; chart.range = range;
  chart.trace = trace; chart.grid = grid; chart.marker = marker; chart.mark = mark;
  chart.target_x = target_x; chart.limit_y = limit_y; chart.dash = dash;
}

// Row of a value in the chart, clamped
static int chart_row(float db)
{
  int r = (int)((chart.ref - db) * (chart.h - 1) / chart.range + 0.5f);
  return r < 0 ? 0 : r >= chart.h ? chart.h - 1 : r;
}

// The rows each column covers, worked out once a frame (no FPU on the tinySA
// Basic): from the last point of the column before to the points of this one
static void chart_prepare(void)
{
  int n = chart.n, w = chart.w, prev = -1;
  for (int cx = 0; cx < w; cx++) {
    int i0 = (int)((int32_t)cx * (n - 1) / (w - 1));
    int i1 = (int)((int32_t)(cx + 1) * (n - 1) / (w - 1)) - 1;
    if (i1 < i0) i1 = i0;
    if (cx == w - 1) i1 = n - 1;
    int a = 255, b = 0;
    for (int i = i0; i <= i1; i++) {
      int r = chart_row(chart.v[i]);
      if (r < a) a = r;
      if (r > b) b = r;
      prev = r;
    }
    if (cx > 0) {                                // join the column before
      int r = ezl_chart_cache[EZL_W + cx - 1];
      if (r < a) a = r;
      if (r > b) b = r;
    }
    ezl_chart_cache[cx] = a;
    ezl_chart_cache[EZL_W + cx] = prev;          // the last point, for the next column
    ezl_chart_cache[2 * EZL_W + cx] = b;
  }
}

static void put(uint16_t *row, int x, int x0, int x1, uint16_t px)
{
  if (x >= x0 && x < x1) row[x - x0] = px;
}

void ezl_end(void)
{
  int rows = ezl_buf_pixels / bw;
  if (rows < 1) return;
  if (rows > bh) rows = bh;
  uint16_t bg = ezl_native(bbg);
  int16_t grid_row[12];
  int n_grid = 0;
  if (chart.on) {
    if (chart.n >= 2) chart_prepare();
    for (int k = 0; k * 10 <= (int)chart.range && n_grid < 12; k++)   // a line every 10 dB
      grid_row[n_grid++] = (int16_t)((int32_t)k * 10 * (chart.h - 1) / (int)chart.range);
  }
  for (int y0 = by; y0 < by + bh; y0 += rows) {
    int nr = by + bh - y0 < rows ? by + bh - y0 : rows;
    for (int i = 0; i < bw * nr; i++) ezl_buf[i] = bg;
    for (int r = 0; r < nr; r++) {
      int y = y0 + r;
      uint16_t *row = &ezl_buf[r * bw];
      for (int k = 0; k < n_items; k++) {
        const item_t *it = &items[k];
        if (y < it->y || y >= it->y + it->h) continue;
        uint16_t px = ezl_native(it->c);
        int x0 = it->x < bx ? bx : it->x, x1 = it->x + it->w > bx + bw ? bx + bw : it->x + it->w;
        if (it->kind == I_RECT) {
          for (int x = x0; x < x1; x++) row[x - bx] = px;
        } else if (it->kind == I_DASH) {
          if (it->w >= it->h) {                   // 5 on, 3 off
            for (int x = x0; x < x1; x++) if ((x - it->x) % 8 < 5) row[x - bx] = px;
          } else if ((y - it->y) % 8 < 5) {
            for (int x = x0; x < x1; x++) row[x - bx] = px;
          }
        } else {                                  // text
          int s = scale(it->font), py = (y - it->y) / s, x = it->x;
          for (const char *c = it->s; *c; c++) {
            const uint8_t *bits;
            int gw = glyph(it->font, (uint8_t)*c, &bits);
            if (bits)
              for (int gx = 0; gx < gw; gx++)
                if (glyph_bit(it->font, bits, gx, py))
                  for (int k2 = 0; k2 < s; k2++) put(row, x + gx * s + k2, bx, bx + bw, px);
            x += gw * s;
          }
        }
      }
      if (chart.on && y >= chart.y && y < chart.y + chart.h) {
        int cy = y - chart.y;
        uint16_t grid = ezl_native(chart.grid), tr = ezl_native(chart.trace);
        uint16_t mk = ezl_native(chart.mark), da = ezl_native(chart.dash);
        bool gline = cy == chart.h - 1;
        for (int g = 0; g < n_grid; g++) if (grid_row[g] == cy) gline = true;
        for (int cx = 0; cx < chart.w; cx++) {
          int x = chart.x + cx;
          if (x < bx || x >= bx + bw) continue;
          uint16_t *p = &row[x - bx];
          if (gline || cx == 0 || cx == chart.w - 1 || cx * 4 / chart.w != (cx + 1) * 4 / chart.w) *p = grid;
          if (cx == chart.target_x && cy % 6 < 3) *p = da;
          if (cy == chart.limit_y && cx % 8 < 5) *p = da;
          if (chart.n >= 2) {
            int lo = ezl_chart_cache[cx], hi = ezl_chart_cache[2 * EZL_W + cx];
            if (cy >= lo && cy <= hi) *p = tr;
            if (chart.marker >= 0 && cx == (int)((int32_t)chart.marker * (chart.w - 1) / (chart.n - 1)) && cy < lo) *p = mk;
          }
        }
      }
    }
    ezl_send(bx, y0, bw, nr);
  }
}
