/*
 * EasySA Lite: the screens of the tinySA Basic (320 x 240), drawn from a small
 * data model (ezl_model_t) so the same code runs in the firmware and in the PC
 * simulator (tools/sim/ezl_sim.c). GPL v3 or later, same as the tinySA firmware.
 */
#pragma once
#include "ezl_gfx.h"

enum {
  EZL_SCR_MENU = 0,  // main menu
  EZL_SCR_LIST,      // a list: settings, band groups, bands
  EZL_SCR_SIGNAL,    // Signal Check
  EZL_SCR_SCAN,      // Band Scan
  EZL_SCR_TX,        // Transmitter Check
  EZL_SCR_GEN,       // Signal Generator
  EZL_SCR_KEYPAD,    // type a frequency
  EZL_SCR_REMOTE,    // "ui off": a program on the computer uses the tinySA
  EZL_SCR_COUNT
};

// Layout
#define EZL_STATUS_H 18
#define EZL_KEYS_Y   200            // 40 px keys, big enough for a finger
#define EZL_KEYS_H   (EZL_H - EZL_KEYS_Y)
#define EZL_LIST_MAX 12
#define EZL_ROWS_MAX 4
#define EZL_PEAKS    4
#define EZL_HARM     5               // 2H .. 6H

// Colors (one theme: orange on black, as EasySA's ORANGE)
// Colors from the theme in use (Settings): orange, black / white, white / black
enum { EZL_C_BG, EZL_C_PANEL, EZL_C_TEXT, EZL_C_STRONG, EZL_C_MUTED, EZL_C_BORDER, EZL_C_RULE,
       EZL_C_ACCENT, EZL_C_ON_ACC, EZL_C_GOOD, EZL_C_WARN, EZL_C_GRID, EZL_C_COUNT };
#define EZL_THEMES 3
extern const ezl_color_t *ezl_pal;
void ezl_set_theme(int t);
#define EZL_BG       (ezl_pal[EZL_C_BG])
#define EZL_PANEL    (ezl_pal[EZL_C_PANEL])
#define EZL_TEXT     (ezl_pal[EZL_C_TEXT])
#define EZL_STRONG   (ezl_pal[EZL_C_STRONG])
#define EZL_MUTED    (ezl_pal[EZL_C_MUTED])
#define EZL_BORDER   (ezl_pal[EZL_C_BORDER])
#define EZL_RULE     (ezl_pal[EZL_C_RULE])
#define EZL_ACCENT   (ezl_pal[EZL_C_ACCENT])
#define EZL_ON_ACC   (ezl_pal[EZL_C_ON_ACC])
#define EZL_GOOD     (ezl_pal[EZL_C_GOOD])
#define EZL_WARN     (ezl_pal[EZL_C_WARN])
#define EZL_GRID     (ezl_pal[EZL_C_GRID])

typedef struct {
  const char *label, *value;
  uint8_t good, warn;
} ezl_item_t;

typedef struct {
  const char *freq, *level, *name;  // "145.5000 MHz", "-41.2 dBm", what usually sits there (or NULL)
  int16_t idx;                      // index into the trace
} ezl_peak_t;

typedef struct {
  uint8_t screen;
  // status bar
  const char *title;
  const char *chip[2];              // right-hand cells
  uint8_t chip_warn;                // bit n: chip[n] in the warn color
  int8_t battery;                   // percent, -1 unknown
  // soft keys, left to right; main_key: the filled one, -1 none
  const char *keys[5];
  int8_t main_key;
  // lists (menu, settings, bands)
  ezl_item_t items[EZL_LIST_MAX];
  uint8_t n_items, sel;
  const char *note;                 // menu: what the selected entry does; generator: help
  // big readout
  const char *big_label, *big, *big_unit, *verdict, *sub;
  uint8_t verdict_good, verdict_warn, rating;
  ezl_item_t rows[EZL_ROWS_MAX];
  uint8_t n_rows;
  // chart
  const float *trace;               // dBm, not copied
  uint16_t n_trace;
  int16_t marker, target;           // trace indices, -1 none
  float ref, range;                 // top of the chart and its height, dB
  const char *f_left, *f_right;     // frequencies under the chart
  // Band Scan
  ezl_peak_t peaks[EZL_PEAKS];
  uint8_t n_peaks;
	uint8_t wf, wf_clear;             // show waterfall and clear its area when set
	float wf_lo;                      // waterfall floor dBm (top = wf_lo + 70)
  // Transmitter Check: dBc of 2H .. (n_harm + 1)H, and the limit
  float harm[EZL_HARM], limit;
  uint8_t n_harm, kmax;             // kmax: harmonics in range (1H included)
  // Signal Generator
  const char *gen_freq, *gen_level, *gen_mod, *gen_step, *gen_port;
  uint8_t gen_on, gen_field;
  // keypad
  const char *kp_value, *kp_hint;
  uint8_t kp_sel;
  // a warning above the keys, a message in the middle (NULL none)
  const char *banner, *msg;
} ezl_model_t;

// Keypad: 4 x 4 keys, row by row
enum { EZL_KP_0 = 0, EZL_KP_9 = 9, EZL_KP_DOT, EZL_KP_BACK, EZL_KP_MHZ, EZL_KP_KHZ, EZL_KP_CANCEL, EZL_KP_NONE };
extern const uint8_t ezl_kp_order[16];
int  ezl_keypad_at(int x, int y);        // grid position under a touch, -1 none

void ezl_draw(const ezl_model_t *m);     // draw the whole screen
int  ezl_key_at(const ezl_model_t *m, int x);   // soft key under a touch at x, -1 none

// Touch areas (same numbers as the drawing)
#define EZL_LIST_ROW_H  24
#define EZL_MENU_ROW_H  36
#define EZL_MENU_W      196
#define EZL_SCAN_LIST_Y 128
#define EZL_SCAN_ROW_H  18
#define EZL_LEFT_W      184          // Signal Check, Transmitter Check: the readout
#define EZL_GEN_W       220          // Signal Generator: the three fields

// Number formatting without printf
char *ezl_fmt_uint(char *p, uint32_t v);
char *ezl_fmt_fixed(char *p, float v, int decimals);
char *ezl_fmt_power(char *p, float dbm);
char *ezl_fmt_freq(char *p, uint32_t hz, int decimals);   // "433.920 MHz"
char *ezl_cat(char *p, const char *s);
