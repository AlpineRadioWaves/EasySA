/*
 * EasySA Lite (tinySA Basic, 320 x 240): drawing in boxes.
 *
 * A screen is drawn as a series of boxes. Each box collects a few rectangles,
 * texts and at most one chart, then is rendered in horizontal strips through a
 * small pixel buffer and sent to the LCD. Nothing is drawn twice on the panel,
 * so nothing flickers, and no display list for the whole screen is needed (the
 * tinySA Basic has 16 KB of RAM).
 *
 * Pure C: the same code runs in the firmware and in the PC simulator
 * (tools/sim/ezl_sim.c). GPL v3 or later, same as the tinySA firmware.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>

#define EZL_W 320
#define EZL_H 240

typedef uint16_t ezl_color_t;                 // standard RGB565
#define EZL_RGB(r, g, b) ((ezl_color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// Fonts: the tinySA firmware's own bitmap fonts
enum {
  EZL_F_S = 0,      // 5x7
  EZL_F_M,          // 7x11 bold
  EZL_F_L,          // 10x14
  EZL_F_XL,         // 10x14 at twice the size
  EZL_F_NUM,        // 16x22 digits ('0'-'9', '.', '-' only)
  EZL_F_NUM2,       // the digits at twice the size
  EZL_F_COUNT
};
enum { EZL_LEFT = 0, EZL_CENTER = 1, EZL_RIGHT = 2 };

int  ezl_font_h(int font);
int  ezl_text_w(int font, const char *s);

// Platform (firmware: ezl_ui.c, simulator: ezl_sim.c)
extern uint16_t *ezl_buf;                     // pixel buffer, EZL_BUF_PIXELS
extern int ezl_buf_pixels;
uint16_t ezl_native(ezl_color_t c);           // a color as the LCD wants it in the buffer
void ezl_send(int x, int y, int w, int h);    // send w * h pixels of ezl_buf
// Work memory, EZL_MEM_SIZE bytes (firmware: the classic graph's buffers, which
// never draw in EasySA): the chart's columns, wrapped lines, a small text pool
// for the box being drawn, and the screen texts of ezl_ui.c
extern uint8_t *ezl_mem;
#define EZL_MEM_CHART 0                       // 3 * EZL_W
#define EZL_MEM_WRAP  (3 * EZL_W)             // EZL_WRAP_SIZE
#define EZL_WRAP_SIZE 200
#define EZL_MEM_POOL  (EZL_MEM_WRAP + EZL_WRAP_SIZE)
#define EZL_POOL_SIZE 80
#define EZL_MEM_TEXT  (EZL_MEM_POOL + EZL_POOL_SIZE)
#define EZL_TEXT_SIZE 200
#define EZL_MEM_SIZE  (EZL_MEM_TEXT + EZL_TEXT_SIZE)
// A copy of s that lives until the box is drawn (for texts built on the stack)
const char *ezl_keep(const char *s);

// A box: everything inside (x, y, w, h), drawn by ezl_end() at once
void ezl_begin(int x, int y, int w, int h, ezl_color_t bg);
void ezl_rect(int x, int y, int w, int h, ezl_color_t c);
void ezl_dash(int x, int y, int w, int h, ezl_color_t c);   // dashed along the longer side: 5 on, 3 off
void ezl_text(int x, int y, int font, ezl_color_t c, int align, const char *s);   // s must live until ezl_end()
// A spectrum chart in (x, y, w, h): n values (dB) from top (ref) down range dB.
// marker: index drawn as a line, -1 none; target_x: column of a dashed line, -1 none;
// limit_y: row of a dashed line, -1 none.
void ezl_chart(int x, int y, int w, int h, const float *v, int n, float ref, float range,
               ezl_color_t trace, ezl_color_t grid, int marker, ezl_color_t mark,
               int target_x, int limit_y, ezl_color_t dash);
void ezl_end(void);
