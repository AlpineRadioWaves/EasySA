/*
 * EasySA: task screens for the tinySA Ultra, in the style of NanoVNA-DipStick.
 * Each screen is drawn from a plain data model (ez_model_t), so the same code
 * runs in the firmware and in the PC simulator (tools/sim/ez_sim.c).
 * Landscape 480 x 320. GPL v3 or later, same as the tinySA firmware.
 */
#pragma once
#include "dt_gfx.h"

typedef uint64_t ez_freq_t;     // Hz: the Ultra goes past 4.29 GHz

typedef struct {
  const char *name;
  dt_color_t bg, panel, text, strong, muted, para, border, rule, accent, accent_text,
             on_accent, good, warn, trace, fill, grid;
} ez_theme_t;

#define EZ_THEME_COUNT 5
extern const ez_theme_t ez_themes[EZ_THEME_COUNT];

enum {
  EZ_SCR_MENU = 0,   // main menu (list with a note panel on the right)
  EZ_SCR_LIST,       // generic list: bands, settings
  EZ_SCR_SIGNAL,     // Signal Check: level and frequency of one signal
  EZ_SCR_SCAN,       // Band Scan: spectrum of a band and its strongest signals
  EZ_SCR_TX,         // Transmitter Check: fundamental and harmonics
  EZ_SCR_GEN,        // Signal Generator
  EZ_SCR_FILTER,     // Filter Test: response through the generator output
  EZ_SCR_NORMALIZE,  // Filter Test: connect OUT to IN with a cable
  EZ_SCR_KEYPAD,     // type a frequency
  EZ_SCR_SOON,       // a screen that is not built yet
  EZ_SCR_SELFTEST,   // the firmware's self test: instructions, then the list of tests
  EZ_SCR_TXDETAIL,   // Transmitter Check, full screen: every harmonic with frequency and level
  EZ_SCR_COUNT
};

// Shown next to the EZ badge in the status bar
#ifndef EZ_CALLSIGN
#define EZ_CALLSIGN "OE4JHW"
#endif

// Layout
#define EZ_STATUS_H  24
#define EZ_KEYS_Y    272
#define EZ_KEYS_H    (DT_H - EZ_KEYS_Y)
#define EZ_KEY_LEFT  "\x01"      // drawn as a triangle
#define EZ_KEY_RIGHT "\x02"
#define EZ_KEY_FLIP  "\x03"      // drawn as DISPLAY and two triangles, up and down
#define EZ_KEY_PAUSE "\x04"      // two vertical bars

enum { EZ_SCAN_BAND, EZ_SCAN_PAUSE, EZ_SCAN_HOLD, EZ_SCAN_CHECK, EZ_SCAN_VIEW, EZ_SCAN_MENU, EZ_SCAN_KEYS };

// Glyphs outside ASCII in the fonts
#define EZ_OHM   "\x7f"
#define EZ_MINUS "\x81"

#define EZ_LIST_MAX   12
#define EZ_ROWS_MAX   6
#define EZ_POLY_MAX   240        // a trace is drawn with at most this many points (peak per column)
#define EZ_PEAKS_MAX  6
#define EZ_HARM_MAX   5
#define EZ_ST_MAX     16         // self tests shown

typedef struct {
  const char *label;
  const char *value;             // right-hand text, may be NULL
  uint8_t good, warn;            // value color
} ez_item_t;

typedef struct {
  ez_freq_t freq;                // Hz
  float level;                   // dBm
  const char *name;              // what usually sits there, may be NULL
} ez_peak_t;

typedef struct {
  uint8_t screen, theme;
  // status bar
  const char *title;
  const char *chip[3];           // right-hand cells, e.g. "433.92 MHz", "ATT 40 dB"
  uint8_t chip_warn;             // bit n: chip[n] in the warn color
  uint8_t save_keys;             // status bar keys: bit 0 SAVE BMP, bit 1 SAVE CSV
  uint8_t help;                  // "?" next to the title
  int8_t battery;                // percent, -1 unknown
  // soft keys, left to right; main = index of the filled one (-1 none)
  const char *keys[EZ_SCAN_KEYS];
  int8_t main_key;
  // lists
  ez_item_t items[EZ_LIST_MAX];
  uint8_t n_items, sel;
  const char *note;              // menu: what the selected entry does
  // big readout
  const char *big_label;         // e.g. "LEVEL AT PEAK"
  const char *big;               // digits, '-' and '.' only (huge font)
  const char *big_unit;          // e.g. "dBm"
  const char *verdict;           // e.g. "STRONG"
  uint8_t verdict_good, verdict_warn;
  uint8_t rating;                // 0-5 squares
  const char *sub;               // small line under the verdict
  // label / value rows
  ez_item_t rows[EZ_ROWS_MAX];
  uint8_t n_rows;
  // spectrum chart
  const float *trace;            // dBm (Filter Test: dB against the normalized cable), not copied
  uint16_t n_trace;
  ez_freq_t f_start, f_stop;     // Hz
  float ref, range;              // top of the chart and its height, dB
  int16_t marker;                // index into trace[], -1 none
  ez_freq_t target;              // Hz, 0 none: dashed line
  float limit;                   // horizontal dashed line, dB; NAN none
  const char *limit_label;
  int16_t span_lo, span_hi;      // Filter Test: shaded -3 dB pass band (indices), -1 none
  // Band Scan
  ez_peak_t peaks[EZ_PEAKS_MAX];
  uint8_t n_peaks;
  // Band Scan waterfall in place of the list: its color scale, and a message in its heading
  uint8_t wf;
  float wf_lo;                   // dBm at the blue end; the red end is EZ_WF_RANGE higher
  const char *wf_note;
  // Transmitter Check: dBc of 2f .. 6f
  float harm[EZ_HARM_MAX];
  uint8_t n_harm;
  // warning banner above the keys, NULL none
  const char *banner;
  // Signal Generator
  uint8_t gen_on;
  const char *gen_freq, *gen_level, *gen_mod;
  uint8_t gen_field;             // 0 freq, 1 level, 2 modulation: the one the jog changes
  const char *gen_step;
  // keypad: the text typed so far and the key the jog is on
  const char *kp_value;
  const char *kp_hint;           // the line above the value, NULL: for a frequency
  bool kp_plain;                 // a plain number: no dot, the MHz key says OK, no GHz / kHz
  uint8_t kp_sel;
  // message over the screen, NULL none
  const char *msg;
  // explanation over the whole screen, info_title NULL none: a heading, two big
  // lines, then two paragraphs (each may be NULL)
  const char *info_title, *info_big[2], *info, *info2;
  // self test: st_n tests (0: the instructions), status 0 waiting 1 pass 2 fail 3 critical,
  // st_cur: the one running (-1 none)
  uint8_t st_n, st_status[EZ_ST_MAX];
  int8_t st_cur;
  const char *st_cause[EZ_ST_MAX];
  // Transmitter Check, full screen: 1H .. hn H. hval: measured (0: not yet / out of range)
  uint8_t hn, hval[EZ_HARM_MAX + 1];
  ez_freq_t hf[EZ_HARM_MAX + 1];
  float hdbm[EZ_HARM_MAX + 1];
} ez_model_t;

// Keypad keys, in screen order (4 x 4)
enum { EZ_KP_0 = 0, EZ_KP_9 = 9, EZ_KP_DOT, EZ_KP_BACK, EZ_KP_GHZ, EZ_KP_MHZ, EZ_KP_KHZ, EZ_KP_CANCEL, EZ_KP_COUNT };
extern const uint8_t ez_kp_order[16];         // key at grid position (row by row)
int  ez_keypad_at(int x, int y);              // grid position under a touch, -1 none

void ez_build(const ez_model_t *m);           // fill the display list for this screen
void ez_scan_keys(ez_model_t *m, bool hold, bool paused);
#define EZ_GREET_Y 100                         // the greeting's box: rows 100 to 219
#define EZ_GREET_H 120
// the greeting at power on: the first n0 / n1 letters of two lines, a cursor on line cur (-1 none)
void ez_build_greeting(int theme, const char *l0, int n0, const char *l1, int n1, int cur);
int  ez_key_at(const ez_model_t *m, int x);   // soft key under a touch at x, -1 none
enum { EZ_SAVE_BMP, EZ_SAVE_CSV };
int  ez_status_key_at(int x);                  // status bar key at x (last screen built), -1 none

// Band Scan waterfall: the screen draws its heading, the area black and the labels of the
// scale; the rows and the color bar are written to the display directly (ez_wf_row),
// one row per sweep, the newest on top
#define EZ_WF_X      12               // under the chart, column for column
#define EZ_WF_W      (DT_W - 24)
#define EZ_WF_Y      168
#define EZ_WF_BOT    EZ_KEYS_Y
#define EZ_WF_RANGE  70.0f            // dB from blue to red
#define EZ_WF_BAR_X  260              // the color bar in the heading
#define EZ_WF_BAR_Y  153
#define EZ_WF_BAR_W  140
#define EZ_WF_BAR_H  9
uint16_t ez_wf_pixel(float dbm, float lo);    // a pixel as the display takes it
// one row of w pixels from n trace values (the highest per column)
void ez_wf_row(uint16_t *out, int w, const float *trace, int n, float lo);
void ez_wf_bar(uint16_t *out, float lo);      // the color bar, EZ_WF_BAR_W x EZ_WF_BAR_H

// Number formatting without printf
char *ez_fmt_uint(char *p, uint32_t v);
char *ez_fmt_fixed(char *p, float v, int decimals);
char *ez_fmt_power(char *p, float dbm);
char *ez_fmt_mw(char *p, float dbm, bool unit);
char *ez_fmt_freq(char *p, ez_freq_t hz, int decimals);      // "433.920 MHz"
