/*
 * EasySA Lite PC simulator (tinySA Basic, 320 x 240): draws every screen with
 * made-up measurements and saves screenshots (PPM) to ./out-lite. Uses the same
 * ezl_screens.c and ezl_gfx.c as the firmware, and the firmware's fonts.
 *
 *   tools/sim/ezl_sim.sh      (builds it and runs it)
 *
 * GPL v3 or later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ezl_screens.h"
#include "ezl_wf.h"

static uint16_t fb[EZL_H][EZL_W];
static uint16_t buf[2048];                       // as big as the firmware's spi_buffer
static uint8_t mem[EZL_MEM_SIZE];
uint16_t *ezl_buf = buf;
int ezl_buf_pixels = 2048;
uint8_t *ezl_mem = mem;
static long sent;

uint16_t ezl_native(ezl_color_t c) { return c; }

void ezl_send(int x, int y, int w, int h)
{
  for (int r = 0; r < h; r++)
    for (int c = 0; c < w; c++)
      if (y + r < EZL_H && x + c < EZL_W) fb[y + r][x + c] = buf[r * w + c];
  sent += w * h;
}

static int shot_n;
static void save_ppm(const char *name)
{
	char path[96];
	snprintf(path, sizeof path, "out-lite/%02d_%s.ppm", ++shot_n, name);
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6 %d %d 255\n", EZL_W, EZL_H);
	for (int y = 0; y < EZL_H; y++) {
		for (int x = 0; x < EZL_W; x++) {
			uint16_t v = fb[y][x];
			fputc(((v >> 11) & 31) * 255 / 31, f);
			fputc(((v >> 5) & 63) * 255 / 63, f);
			fputc((v & 31) * 255 / 31, f);
		}
	}
	fclose(f);
	printf("%-28s %6ld pixels sent (%.2f screens)\n", path, sent, sent / (double)(EZL_W * EZL_H));
}

static void shot(const ezl_model_t *m, const char *name)
{
	memset(fb, 0x55, sizeof fb);                    // grey: shows anything not drawn
	sent = 0;
	ezl_draw(m);
	save_ppm(name);
}

static float trace[290];
static void noise(float floor, unsigned seed)
{
  srand(seed);
  for (int i = 0; i < 290; i++) trace[i] = floor + (rand() % 60) / 10.0f;
}
static void peak(int at, float level, int width)
{
  for (int i = at - width * 3; i <= at + width * 3; i++) {
    if (i < 0 || i >= 290) continue;
    float d = (float)(i - at) / width, v = level - 6.0f * d * d;
    if (v > trace[i]) trace[i] = v;
  }
}

static void base(ezl_model_t *m, int screen, const char *title)
{
  memset(m, 0, sizeof *m);
  m->screen = screen;
  m->title = title;
  m->battery = 83;
  m->main_key = -1;
  m->marker = m->target = -1;
  m->limit = -43;
}

static void shot_band_scan_wf(ezl_model_t *m)
{
	m->wf = 1;
	m->wf_clear = 1;
	m->wf_lo = -110.0f;
	m->keys[3] = "LIST";
	memset(fb, 0x55, sizeof fb);
	sent = 0;
	ezl_draw(m);

	int rows = ezl_wf_chunk_rows(EZL_WF_W, (int)sizeof buf, EZL_WF_READ_BPP);
	for (int step = 0; step < EZL_WF_H; step++) {
		noise(-104.0f, (unsigned)(10 + step));
		peak(232, -41.0f - (step % 7), 3);
		peak(255, -63.0f, 3);
		if (step % 12 < 4) peak(150, -56.0f, 3);
		if (step > 20 && step < 48) peak(40, -76.0f, 3);
		for (int y = EZL_WF_BOT - 1; y > EZL_WF_Y;) {
			int n = y - EZL_WF_Y < rows ? y - EZL_WF_Y : rows;
			for (int r = 0; r < n; r++)
				memcpy(&buf[r * EZL_WF_W], &fb[y - n + r][EZL_WF_X],
				       EZL_WF_W * sizeof(uint16_t));
			for (int r = 0; r < n; r++)
				memcpy(&fb[y - n + 1 + r][EZL_WF_X], &buf[r * EZL_WF_W],
				       EZL_WF_W * sizeof(uint16_t));
			y -= n;
		}
		if (ezl_wf_row(buf, EZL_WF_W, trace, 290, m->wf_lo) > 0)
			memcpy(&fb[EZL_WF_Y][EZL_WF_X], buf, EZL_WF_W * sizeof(uint16_t));
	}

	/* Verify existing waterfall rows survive a partial redraw */
	m->wf_clear = 0;
	ezl_draw(m);
	int px_x = EZL_WF_X + (int)((int32_t)232 * (EZL_WF_W - 1) / 289);
	if (fb[EZL_WF_Y + 24][px_x] == 0) {
		fprintf(stderr, "waterfall area unexpectedly cleared on partial redraw\n");
		exit(1);
	}
	save_ppm("band-scan-waterfall");
}

int main(void)
{
  if (getenv("EZL_THEME")) ezl_set_theme(atoi(getenv("EZL_THEME")));   // the other themes
  ezl_model_t m;
  // Main menu
  base(&m, EZL_SCR_MENU, "MAIN MENU");
  static const char *const lab[] = {"Signal Check", "Band Scan", "TX Check", "Generator", "Settings"};
  static const char *const val[] = {"145.500 MHz", "2 m", "20 m", "off", NULL};
  for (int i = 0; i < 5; i++) m.items[i] = (ezl_item_t){lab[i], val[i], 0, 0};
  m.n_items = 5;
  m.note = "How strong is a signal, and is it on the right frequency? Pick a frequency, read the level.";
  m.keys[0] = "UP"; m.keys[1] = "DOWN"; m.keys[2] = "OPEN"; m.main_key = 2;
  shot(&m, "main-menu");

  // Signal Check
  base(&m, EZL_SCR_SIGNAL, "SIGNAL CHECK");
  m.chip[0] = "LOW IN"; m.chip[1] = "RBW 10 kHz";
  m.big_label = "LEVEL AT PEAK"; m.big = "-23.4"; m.big_unit = "dBm";
  m.verdict = "STRONG"; m.verdict_good = 1; m.rating = 5; m.sub = "S9+70  -  4.57 uW";
  m.rows[0] = (ezl_item_t){"TARGET", "145.5000 MHz", 0, 0};
  m.rows[1] = (ezl_item_t){"PEAK AT", "145.5012 MHz", 0, 0};
  m.rows[2] = (ezl_item_t){"OFFSET", "+1.2 kHz", 0, 0};
  m.rows[3] = (ezl_item_t){"SPAN (PRESS JOG)", "1 MHz", 0, 0};
  m.n_rows = 4;
  noise(-100, 1); peak(146, -23.4f, 2);
  m.trace = trace; m.n_trace = 290; m.ref = -20; m.range = 100; m.marker = 146; m.target = 145;
  m.f_left = "145.000 MHz"; m.f_right = "146.000 MHz";
  m.keys[0] = "<"; m.keys[1] = "FREQ"; m.keys[2] = ">"; m.keys[3] = "SPAN"; m.keys[4] = "MENU"; m.main_key = 1;
  shot(&m, "signal-check");
  m.big = "-104.2"; m.verdict = "NO SIGNAL"; m.verdict_good = 0; m.verdict_warn = 1; m.rating = 0;
  m.sub = "S0  -  38.0 fW"; m.marker = -1; noise(-108, 3);
  m.chip[0] = "HIGH IN"; m.rows[0].value = "433.9200 MHz"; m.rows[1].value = "-"; m.rows[2].value = "-";
  m.f_left = "433.420 MHz"; m.f_right = "434.420 MHz";
  m.banner = NULL;
  shot(&m, "signal-check-no-signal");

  // Band Scan
  base(&m, EZL_SCR_SCAN, "BAND SCAN");
  m.chip[0] = "2 m  144-146 MHz"; m.chip[1] = "LOW IN";
  noise(-102, 2); peak(40, -77.5f, 3); peak(150, -58.7f, 3); peak(232, -41.2f, 3); peak(255, -63.0f, 3);
  m.trace = trace; m.n_trace = 290; m.ref = -20; m.range = 100;
  m.f_left = "144.000 MHz"; m.f_right = "146.000 MHz";
  m.peaks[0] = (ezl_peak_t){"145.5000 MHz", "-41.2 dBm", "FM calling", 232};
  m.peaks[1] = (ezl_peak_t){"144.8000 MHz", "-58.7 dBm", "APRS", 150};
  m.peaks[2] = (ezl_peak_t){"145.6000 MHz", "-63.0 dBm", "Repeater", 255};
  m.peaks[3] = (ezl_peak_t){"144.3000 MHz", "-77.5 dBm", "SSB calling", 40};
  m.n_peaks = 4;
  m.keys[0] = "BAND"; m.keys[1] = "HOLD"; m.keys[2] = "CHECK"; m.keys[3] = "WF"; m.keys[4] = "MENU";
  m.main_key = 2;
  shot(&m, "band-scan");
  shot_band_scan_wf(&m);

  // Transmitter Check
  base(&m, EZL_SCR_TX, "TX CHECK");
  m.chip[0] = "20 m"; m.chip[1] = "EXT ATT 40 dB";
  m.big_label = "FUNDAMENTAL (1H)"; m.big = "27.0"; m.big_unit = "dBm";
  m.verdict = "CLEAN"; m.verdict_good = 1; m.sub = "0.50 W at 14.2003 MHz";
  m.rows[0] = (ezl_item_t){"WORST", "2H  -52 dBc", 1, 0};
  m.rows[1] = (ezl_item_t){"MARGIN", "9 dB", 1, 0};
  m.rows[2] = (ezl_item_t){"EXT ATTENUATOR (JOG)", "40 dB", 0, 0};
  m.rows[3] = (ezl_item_t){"AT THE INPUT", "-13.0 dBm", 1, 0};
  m.n_rows = 4;
  float h[5] = {-52, -61, -67, -74, -78};
  memcpy(m.harm, h, sizeof h); m.n_harm = 5; m.kmax = 6;
  m.keys[0] = "ATT"; m.keys[1] = "LIMIT"; m.keys[2] = "BAND"; m.keys[3] = "RESET"; m.keys[4] = "MENU";
  shot(&m, "transmitter-check");
  m.chip[0] = "2 m"; m.big = "37.0"; m.verdict = "INPUT TOO STRONG"; m.verdict_good = 0; m.verdict_warn = 1;
  m.rows[3] = (ezl_item_t){"AT THE INPUT", "-3.0 dBm", 0, 1};
  m.n_harm = 1; m.kmax = 2; m.harm[0] = -38;
  m.banner = "Over -10 dBm at the input: add attenuation";
  shot(&m, "transmitter-check-strong");

  // Signal Generator
  base(&m, EZL_SCR_GEN, "SIGNAL GENERATOR");
  m.chip[0] = "AM / FM: LOW";
  m.gen_freq = "145.500"; m.gen_level = "-30.0"; m.gen_mod = "FM 5 kHz"; m.gen_step = "100 kHz";
  m.gen_port = "LOW OUT"; m.gen_on = 1; m.gen_field = 0;
  m.note = "Level -76 to -6 dBm. Tap OUTPUT to switch it on or off.";
  m.keys[0] = "FIELD"; m.keys[1] = "STEP"; m.keys[2] = "FREQ"; m.keys[3] = "MENU"; m.main_key = -1;
  m.chip[0] = NULL;
  shot(&m, "signal-generator");
  m.gen_freq = "433.920"; m.gen_level = "5.0"; m.gen_mod = "OFF"; m.gen_on = 0; m.gen_field = 1; m.gen_port = "HIGH OUT";
  m.note = "Level -38 to +13 dBm. Tap OUTPUT to switch it on or off.";
  shot(&m, "signal-generator-high");

  // Lists
  base(&m, EZL_SCR_LIST, "BAND SCAN: AMATEUR VHF / UHF");
  static const char *const bl[] = {"8 m", "6 m", "4 m", "2 m", "70 cm"};
  static const char *const bv[] = {"40-41 MHz", "50-52 MHz", "70-70.5 MHz", "144-146 MHz", "430-440 MHz"};
  for (int i = 0; i < 5; i++) m.items[i] = (ezl_item_t){bl[i], bv[i], 0, 0};
  m.n_items = 5; m.sel = 3;
  m.keys[0] = "UP"; m.keys[1] = "DOWN"; m.keys[2] = "SELECT"; m.keys[3] = "BACK"; m.main_key = 2;
  shot(&m, "band-list");
  base(&m, EZL_SCR_LIST, "SETTINGS");
  m.items[0] = (ezl_item_t){"Region (band plan)", "1 Europe, Africa", 0, 0};
  m.items[1] = (ezl_item_t){"Theme", "Orange", 0, 0};
  m.items[2] = (ezl_item_t){"Touch calibration", NULL, 0, 0};
  m.items[3] = (ezl_item_t){"Firmware update (DFU)", "press twice", 0, 0};
  m.items[4] = (ezl_item_t){"About", "EasySA Lite 0.8", 0, 0};
  m.n_items = 5; m.sel = 1;
  m.keys[0] = "UP"; m.keys[1] = "DOWN"; m.keys[2] = "SELECT"; m.keys[3] = "BACK"; m.main_key = 2;
  shot(&m, "settings");

  // Keypad
  base(&m, EZL_SCR_KEYPAD, "SIGNAL CHECK: FREQUENCY");
  m.kp_value = "433.92"; m.kp_sel = 7;
  shot(&m, "keypad");

  memset(&m, 0, sizeof m);
  m.screen = EZL_SCR_REMOTE; m.title = "REMOTE"; m.battery = 83; m.main_key = -1;
  shot(&m, "remote");
  return 0;
}
