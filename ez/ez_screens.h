/*
 * EasySA: task screens for the tinySA Ultra, in the style of NanoVNA-DipStick.
 * Each screen is drawn from a plain data model (ez_model_t), so the same code
 * runs in the firmware and in the PC simulator (tools/sim/ez_sim.c).
 * Landscape 480 x 320. GPL v3 or later, same as the tinySA firmware.
 */
#pragma once
#include "dt_gfx.h"

typedef struct {
  const char *name;
  dt_color_t bg, panel, text, strong, muted, para, border, rule, accent, accent_text,
             on_accent, good, warn, trace, fill, grid;
} ez_theme_t;

#define EZ_THEME_COUNT 4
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
  EZ_SCR_COUNT
};

// Layout
#define EZ_STATUS_H  24
#define EZ_KEYS_Y    272
#define EZ_KEYS_H    (DT_H - EZ_KEYS_Y)
#define EZ_KEY_LEFT  "\x01"      // drawn as a triangle
#define EZ_KEY_RIGHT "\x02"

// Glyphs outside ASCII in the fonts
#define EZ_OHM   "\x7f"
#define EZ_MINUS "\x81"

#define EZ_LIST_MAX   10
#define EZ_ROWS_MAX   6
#define EZ_TRACE_MAX  290        // one point per pixel of the widest chart
#define EZ_PEAKS_MAX  6
#define EZ_HARM_MAX   5

typedef struct {
  const char *label;
  const char *value;             // right-hand text, may be NULL
  uint8_t good, warn;            // value color
} ez_item_t;

typedef struct {
  uint32_t freq;                 // Hz
  float level;                   // dBm
  const char *name;              // what usually sits there, may be NULL
} ez_peak_t;

typedef struct {
  uint8_t screen, theme;
  // status bar
  const char *title;
  const char *chip[3];           // right-hand cells, e.g. "433.92 MHz", "ATT 40 dB"
  uint8_t chip_warn;             // bit n: chip[n] in the warn color
  uint8_t help;                  // "?" next to the title
  int8_t battery;                // percent, -1 unknown
  // soft keys, left to right; main = index of the filled one (-1 none)
  const char *keys[5];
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
  float trace[EZ_TRACE_MAX];     // dBm (Filter Test: dB against the normalized cable)
  uint16_t n_trace;
  uint32_t f_start, f_stop;      // Hz
  float ref, range;              // top of the chart and its height, dB
  int16_t marker;                // index into trace[], -1 none
  uint32_t target;               // Hz, 0 none: dashed line
  float limit;                   // horizontal dashed line, dB; NAN none
  const char *limit_label;
  int16_t span_lo, span_hi;      // Filter Test: shaded -3 dB pass band (indices), -1 none
  // Band Scan
  ez_peak_t peaks[EZ_PEAKS_MAX];
  uint8_t n_peaks;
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
} ez_model_t;

void ez_build(const ez_model_t *m);           // fill the display list for this screen
int  ez_key_at(const ez_model_t *m, int x);   // soft key under a touch at x, -1 none

// Number formatting without printf
char *ez_fmt_uint(char *p, uint32_t v);
char *ez_fmt_fixed(char *p, float v, int decimals);
char *ez_fmt_freq(char *p, uint32_t hz, int decimals_mhz);   // "433.920 MHz"
