/*
 * Screenshots for the user manual (doc/manual/): every EasySA screen, filled the way
 * the firmware (ez_ui.c) fills it, with made-up measurements.
 *
 *   cd tools/sim
 *   gcc -m32 -O1 -DDT_LANDSCAPE -DDT_MAX_PRIMS=135 -DDT_MAX_POINTS=560 -I../../ez -o ez_manual \
 *       ez_manual.c ../../ez/ez_screens.c ../../ez/dt_gfx.c ../../ez/dt_fonts.c -lm
 *   mkdir -p ../../doc/manual && ./ez_manual
 *
 * Writes PPM files to ../../doc/manual; convert them to PNG (e.g. with Python's PIL).
 * GPL v3 or later.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ez_screens.h"

#ifndef EZ_DOC_VERSION
#define EZ_DOC_VERSION "0.34"
#endif
#ifndef EZ_DOC_HASH
#define EZ_DOC_HASH "0000000"
#endif

static uint8_t fb[DT_DH][DT_DW][3];
static uint16_t band[DT_DW * 32];
static uint8_t gfx_mem[5000];      // as much as the firmware has (plot.c plot_memory)

static void flush(int y, int h, const uint16_t *buf) {
  for (int r = 0; r < h; r++)
    for (int x = 0; x < DT_DW; x++) {
      uint16_t v = buf[r * DT_DW + x];
      v = (uint16_t)((v >> 8) | (v << 8));
      fb[y + r][x][0] = ((v >> 11) & 31) * 255 / 31;
      fb[y + r][x][1] = ((v >> 5) & 63) * 255 / 63;
      fb[y + r][x][2] = (v & 31) * 255 / 31;
    }
}

static void (*after_render)(void);   // draws on the display directly, as the firmware does

static void put_px(int x, int y, uint16_t v) {   // v in the display's byte order
  v = (uint16_t)((v >> 8) | (v << 8));
  fb[y][x][0] = ((v >> 11) & 31) * 255 / 31;
  fb[y][x][1] = ((v >> 5) & 63) * 255 / 63;
  fb[y][x][2] = (v & 31) * 255 / 31;
}

static void shot_built(const char *name) {
  dt_gfx_render(0, DT_H, band, sizeof band / 2, flush);
  if (after_render) { after_render(); after_render = NULL; }
  if (dt_gfx_overflow()) printf("WARNING: %s overflowed the display list\n", name);
  char path[128];
  snprintf(path, sizeof path, "../../doc/manual/%s.ppm", name);
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  fprintf(f, "P6 %d %d 255\n", DT_DW, DT_DH);
  fwrite(fb, 1, sizeof fb, f);
  fclose(f);
  printf("%-28s %3d prims\n", name, dt_gfx_prim_count());
}

static void shot(const ez_model_t *m, const char *name) {
  ez_build(m);
  shot_built(name);
}

static float trace_buf[450];
static float noise(void) { return (rand() % 1000) / 1000.0f * 6.0f - 3.0f; }

static void fake_trace(ez_model_t *m, float floor_db, const ez_freq_t *f, const float *lv, int nc, float rbw) {
  m->n_trace = 450;
  m->trace = trace_buf;
  for (int i = 0; i < 450; i++) {
    float fi = m->f_start + (float)(m->f_stop - m->f_start) * i / 449;
    float p = powf(10, (floor_db + noise()) / 10);
    for (int c = 0; c < nc; c++) {
      float d = (fi - f[c]) / rbw;
      p += powf(10, lv[c] / 10) * expf(-d * d * 2.8f);
    }
    trace_buf[i] = 10 * log10f(p);
  }
}

// Band Scan waterfall: 2 m with an FM QSO, APRS bursts, a repeater and a weak SSB signal
static void paint_waterfall(void) {
  static uint16_t row[EZ_WF_W];
  ez_model_t t;
  memset(&t, 0, sizeof t);
  t.f_start = 144000000; t.f_stop = 146000000;
  ez_freq_t f[4];
  float lv[4];
  srand(11);
  int fm_on = 1, fm_left = 9;
  for (int r = 0; r < EZ_WF_BOT - EZ_WF_Y; r++) {
    int n = 0;
    if (--fm_left <= 0) { fm_on = !fm_on; fm_left = 6 + rand() % 13; }
    if (fm_on) { f[n] = 145500000; lv[n++] = -41; }
    if (r % 14 == 3) { f[n] = 144800000; lv[n++] = -58; }
    if ((r / 25) % 3 != 2) { f[n] = 145600000; lv[n++] = -63; }
    if (r > 20 && r < 80) { f[n] = 144300000; lv[n++] = -77 + 4 * sinf(r / 3.0f); }
    fake_trace(&t, -104, f, lv, n, 12000);
    ez_wf_row(row, EZ_WF_W, trace_buf, 450, -110);
    for (int x = 0; x < EZ_WF_W; x++) put_px(EZ_WF_X + x, EZ_WF_Y + r, row[x]);
  }
  static uint16_t bar[EZ_WF_BAR_W * EZ_WF_BAR_H];
  ez_wf_bar(bar, -110);
  for (int y = 0; y < EZ_WF_BAR_H; y++)
    for (int x = 0; x < EZ_WF_BAR_W; x++) put_px(EZ_WF_BAR_X + x, EZ_WF_BAR_Y + y, bar[y * EZ_WF_BAR_W + x]);
}

static void base(ez_model_t *m, int screen, const char *title) {
  memset(m, 0, sizeof *m);
  m->screen = screen;
  m->title = title;
  m->battery = 83;
  m->marker = -1;
  m->st_cur = -1;
  m->limit = NAN;
  m->span_lo = m->span_hi = -1;
  m->main_key = -1;
  m->save_keys = 1 << EZ_SAVE_BMP;
  if (screen == EZ_SCR_SIGNAL || screen == EZ_SCR_SCAN || screen == EZ_SCR_TX ||
      screen == EZ_SCR_TXDETAIL || screen == EZ_SCR_FILTER)
    m->save_keys |= 1 << EZ_SAVE_CSV;
  if (screen == EZ_SCR_KEYPAD) m->save_keys = 0;
}

static void list_keys(ez_model_t *m, const char *action) {
  m->keys[0] = "UP"; m->keys[1] = "DOWN"; m->keys[2] = action; m->keys[3] = "BACK"; m->main_key = 2;
}

int main(void) {
  ez_model_t m;
  dt_gfx_set_memory(gfx_mem, sizeof gfx_mem);
  srand(7);

  // Main menu
  // the greeting at power on (a frame of its own, not a model)
  ez_build_greeting(0, "GREETINGS PROFESSOR FALKEN.", 27, "SHALL WE PLAY A GAME?", 21, 1);
  shot_built("00-greeting");
  base(&m, EZ_SCR_MENU, "MAIN MENU");
  const char *menu[][2] = {{"Signal Check", "433.920 MHz"}, {"Band Scan", "2 m"}, {"Transmitter Check", "20 m"},
                           {"Signal Generator", "off"}, {"Filter Test", "1 MHz - 30 MHz"}, {"Settings", NULL}};
  for (int i = 0; i < 6; i++) { m.items[i].label = menu[i][0]; m.items[i].value = menu[i][1]; }
  m.n_items = 6;
  m.note = "How strong is a signal, and is it on the right frequency? Pick a frequency, read the level.";
  m.keys[0] = "UP"; m.keys[1] = "DOWN"; m.keys[2] = "OPEN"; m.keys[3] = EZ_KEY_FLIP; m.main_key = 2;
  shot(&m, "01-main-menu");
  {
    ez_model_t q = m;
    q.info_title = "TURN THE DISPLAY?";
    q.info_big[0] = "The screen turns upside down.";
    q.info2 = "The touch and the jog turn with it. To turn it back, press DISPLAY again. "
              "The setting is kept over power off.";
    memset(q.keys, 0, sizeof q.keys);
    q.keys[0] = "TURN"; q.keys[1] = "CANCEL"; q.main_key = 1;
    q.save_keys = 0;
    shot(&q, "01c-turn-display");
  }
  m.sel = 2;
  m.note = "A transmitter's power and its harmonics 2H to 6H, through an attenuator. Clean or not, against a limit.";
  shot(&m, "01b-main-menu-transmitter");
  m.sel = 0;

  // Signal Check
  base(&m, EZ_SCR_SIGNAL, "SIGNAL CHECK");
  m.chip[0] = "RBW 3.0 kHz";
  m.big_label = "LEVEL AT PEAK"; m.big = "-23.4"; m.big_unit = "dBm";
  m.verdict = "STRONG"; m.verdict_good = 1; m.rating = 5; m.sub = "S9+70  " EZ_MINUS "  4.57 uW";
  m.f_start = 433420000; m.f_stop = 434420000; m.target = 433920000;
  { ez_freq_t f[] = {433921200}; float lv[] = {-23.4f}; fake_trace(&m, -98, f, lv, 1, 4000); }
  m.ref = -10; m.range = 100;
  { int b = 0; for (int i = 1; i < 450; i++) if (trace_buf[i] > trace_buf[b]) b = i; m.marker = b; }
  m.rows[0] = (ez_item_t){"TARGET", "433.9200 MHz"};
  m.rows[1] = (ez_item_t){"PEAK AT", "433.9212 MHz"};
  m.rows[2] = (ez_item_t){"OFFSET", "+1.2 kHz"};
  m.rows[3] = (ez_item_t){"SPAN  (PRESS JOG)", "1 MHz"};
  m.n_rows = 4;
  m.keys[0] = EZ_KEY_LEFT; m.keys[1] = "FREQ"; m.keys[2] = EZ_KEY_RIGHT; m.keys[3] = "SPAN"; m.keys[4] = "MENU";
  m.main_key = 1;
  shot(&m, "02-signal-check");

  // Keypad
  base(&m, EZ_SCR_KEYPAD, "FREQUENCY");
  m.kp_value = "145.5"; m.kp_sel = 11;
  shot(&m, "03-keypad");

  // Band Scan
  base(&m, EZ_SCR_SCAN, "BAND SCAN");
  m.chip[0] = "2 m  144-146 MHz"; m.chip[1] = "RBW 10.0 kHz";
  m.f_start = 144000000; m.f_stop = 146000000;
  {
    ez_freq_t f[] = {145500000, 144800000, 145600000, 144300000};
    float lv[] = {-41.2f, -58.7f, -63.0f, -77.5f};
    fake_trace(&m, -104, f, lv, 4, 12000);
    const char *nm[] = {"FM calling", "APRS", "Repeater", "SSB calling"};
    for (int i = 0; i < 4; i++) m.peaks[i] = (ez_peak_t){f[i], lv[i], nm[i]};
    m.n_peaks = 4;
  }
  m.ref = -20; m.range = 100;
  m.keys[0] = "BAND"; m.keys[1] = "HOLD"; m.keys[2] = "CHECK"; m.keys[3] = "WATERFALL"; m.keys[4] = "MENU";
  m.main_key = 2;
  shot(&m, "04-band-scan");
  m.wf = 1; m.wf_lo = -110; m.keys[3] = "LIST";
  after_render = paint_waterfall;
  shot(&m, "04c-waterfall");
  m.wf = 0;
  {
    ez_model_t i = m;
    i.info_title = "POWER IN MILLIWATT (mW)";
    i.info_big[0] = "-41.2 dBm  =  7.59e-5 mW";
    i.info_big[1] = "=  0.0000759 mW  =  75.9 nW";
    i.info = "e-5 means: times ten to the power -5. Move the decimal point 5 places to the left.";
    i.info2 = "Every 10 dB is a factor of ten: 0 dBm = 1 mW, -10 dBm = 0.1 mW, -20 dBm = 0.01 mW "
              "(1e-2), -30 dBm = 0.001 mW (1e-3) ... -100 dBm = 1e-10 mW. Tap to close.";
    memset(i.keys, 0, sizeof i.keys);
    i.keys[0] = "CLOSE"; i.main_key = 0;
    shot(&i, "04b-band-scan-power-info");
  }

  // Band groups and bands
  base(&m, EZ_SCR_LIST, "BAND SCAN: GROUP");
  m.items[0] = (ez_item_t){"Amateur HF", "160 m to 10 m"};
  m.items[1] = (ez_item_t){"Amateur VHF / UHF", "8 m to 23 cm"};
  m.items[2] = (ez_item_t){"Radio and devices", "CB to ISM, cellular"};
  m.items[3] = (ez_item_t){"Custom range", "433.05-434.79 MHz"};
  m.n_items = 4; m.sel = 1;
  list_keys(&m, "OPEN");
  shot(&m, "05-band-groups");
  base(&m, EZ_SCR_LIST, "BAND SCAN: BAND");
  m.items[0] = (ez_item_t){"8 m", "40-41 MHz"};
  m.items[1] = (ez_item_t){"6 m", "50-52 MHz"};
  m.items[2] = (ez_item_t){"4 m", "69.9-70.5 MHz"};
  m.items[3] = (ez_item_t){"2 m", "144-146 MHz"};
  m.items[4] = (ez_item_t){"70 cm", "430-440 MHz"};
  m.items[5] = (ez_item_t){"23 cm", "1240-1300 MHz"};
  m.n_items = 6; m.sel = 3;
  list_keys(&m, "OPEN");
  shot(&m, "06-band-list");
  // LTE / NR, inside Radio and devices; and the Custom range
  base(&m, EZ_SCR_LIST, "BAND SCAN: CELLULAR");
  {
    static const char *const n[12] = {"700 MHz", "800 MHz", "850 MHz", "900 MHz", "1500 MHz", "1800 MHz", "1900 MHz", "2100 MHz", "2300 MHz",
                                      "2600 MHz", "3500 MHz", "3700 MHz"};
    static const char *const v[12] = {"729-803 MHz", "791-821 MHz", "869-894 MHz", "925-960 MHz", "1427-1518 MHz", "1805-1880 MHz", "1930-1995 MHz",
                                      "2110-2200 MHz", "2300-2400 MHz", "2496-2690 MHz", "3300-3800 MHz", "3700-4200 MHz"};
    for (int i = 0; i < 12; i++) m.items[i] = (ez_item_t){n[i], v[i], 0, i > 3};
  }
  m.n_items = 12; m.sel = 4;
  list_keys(&m, "OPEN");
  shot(&m, "06e-cellular");
  base(&m, EZ_SCR_LIST, "BAND SCAN: CUSTOM");
  m.items[0] = (ez_item_t){"Start", "433.05 MHz"};
  m.items[1] = (ez_item_t){"Stop", "434.79 MHz"};
  m.items[2] = (ez_item_t){"Use this range", "433.05-434.79 MHz"};
  m.n_items = 3; m.sel = 2;
  list_keys(&m, "CHOOSE");
  shot(&m, "06f-custom-range");
  // The same group with IARU Region 2 chosen in Settings
  base(&m, EZ_SCR_LIST, "BAND SCAN: BAND");
  m.items[0] = (ez_item_t){"6 m", "50-54 MHz"};
  m.items[1] = (ez_item_t){"2 m", "144-148 MHz"};
  m.items[2] = (ez_item_t){"1.25 m", "222-225 MHz"};
  m.items[3] = (ez_item_t){"70 cm", "420-450 MHz"};
  m.items[4] = (ez_item_t){"33 cm", "902-928 MHz"};
  m.items[5] = (ez_item_t){"23 cm", "1240-1300 MHz"};
  m.n_items = 6; m.sel = 1;
  list_keys(&m, "OPEN");
  shot(&m, "06b-band-list-region2");
  base(&m, EZ_SCR_LIST, "BAND SCAN: BAND");
  m.items[0] = (ez_item_t){"CB", "26.965-27.405 MHz"};
  m.items[1] = (ez_item_t){"FM radio", "88-108 MHz"};
  m.items[2] = (ez_item_t){"Airband", "118-137 MHz"};
  m.items[3] = (ez_item_t){"MURS", "151.82-154.6 MHz"};
  m.items[4] = (ez_item_t){"NOAA WX", "162.4-162.55 MHz"};
  m.items[5] = (ez_item_t){"FRS/GMRS", "462.55-467.725 MHz"};
  m.items[6] = (ez_item_t){"LTE 700", "729-756 MHz"};
  m.items[7] = (ez_item_t){"Cell 850", "869-894 MHz"};
  m.items[8] = (ez_item_t){"ISM 915", "902-928 MHz"};
  m.items[9] = (ez_item_t){"WiFi 2.4", "2400-2483.5 MHz"};
  m.n_items = 10; m.sel = 5;
  list_keys(&m, "OPEN");
  shot(&m, "06c-devices-region2");
  base(&m, EZ_SCR_LIST, "BAND SCAN: BAND");
  {
    static const char *const n[8] = {"CB", "FM radio", "Airband", "DAB+", "PMR446", "WiFi 2.4", "ISM", "Cellular network"};
    static const char *const v[8] = {"26.965-27.405 MHz", "87.5-108 MHz", "118-137 MHz", "174-240 MHz", "446-446.2 MHz",
                                     "2400-2483.5 MHz", "3 bands  >", "12 bands  >"};
    for (int i = 0; i < 8; i++) m.items[i] = (ez_item_t){n[i], v[i]};
  }
  m.n_items = 8; m.sel = 7;
  list_keys(&m, "OPEN");
  shot(&m, "06d-devices-region1");

  // Transmitter Check: clean
  base(&m, EZ_SCR_TX, "TRANSMITTER CHECK");
  m.chip[0] = "20 m"; m.chip[1] = "EXT ATT 40 dB";
  m.big_label = "FUNDAMENTAL  (1H)"; m.big = "27.0"; m.big_unit = "dBm";
  m.verdict = "CLEAN"; m.verdict_good = 1; m.sub = "0.50 W at 14.2003 MHz";
  m.harm[0] = -52; m.harm[1] = -61; m.harm[2] = -67; m.harm[3] = -74; m.harm[4] = -78; m.n_harm = 5;
  m.limit = -43; m.limit_label = "limit -43 dBc";
  m.rows[0] = (ez_item_t){"WORST", "2H  -52 dBc", 1, 0};
  m.rows[1] = (ez_item_t){"MARGIN", "9 dB", 1, 0};
  m.rows[2] = (ez_item_t){"EXTERNAL ATTENUATOR  (JOG)", "40 dB"};
  m.rows[3] = (ez_item_t){"AT THE RF INPUT", "-13.0 dBm", 1, 0};
  m.n_rows = 4;
  m.keys[0] = "ATT"; m.keys[1] = "LIMIT"; m.keys[2] = "BAND"; m.keys[3] = "RESET"; m.keys[4] = "MENU";
  shot(&m, "07-transmitter-check");

  // The same, PTT released: held
  m.chip[2] = "HELD";
  shot(&m, "07b-transmitter-check-held");

  // Full screen harmonics
  {
    ez_model_t d = m;
    d.screen = EZ_SCR_TXDETAIL; d.title = "HARMONICS";
    memset(d.keys, 0, sizeof d.keys);
    d.keys[0] = "RESET"; d.keys[1] = "ATT TEST"; d.keys[2] = "BACK"; d.main_key = 2;
    float lv[] = {27.0f, -25.0f, -34.0f, -40.0f, -47.0f, -51.0f};
    ez_freq_t f0 = 14200300;
    d.hn = 6;
    for (int k = 0; k < 6; k++) { d.hval[k] = 1; d.hf[k] = f0 * (k + 1); d.hdbm[k] = lv[k]; }
    d.sub = "worst 2H  -52 dBc,  margin 9 dB";
    shot(&d, "07c-harmonics");
    // ATT TEST: running, passed, failed
    d.verdict = "ATT TEST"; d.verdict_good = 0; d.verdict_warn = 0;
    d.keys[1] = "STOP TEST";
    d.banner = "ATT TEST running: keep the transmitter keyed";
    d.sub = "ATT TEST 2/2, internal 31 dB: 4H";
    shot(&d, "07d-att-test-running");
    d.keys[1] = "ATT TEST"; d.banner = NULL;
    d.verdict = "CLEAN"; d.verdict_good = 1;
    d.chip[2] = "ATT TEST OK";
    d.sub = "ATT TEST OK: changed 0.8 dB at most";
    shot(&d, "07e-att-test-ok");
    d.chip[2] = NULL;
    d.verdict = "TINYSA HARMONICS"; d.verdict_good = 0; d.verdict_warn = 1;
    d.banner = "ATT TEST: the tinySA makes harmonics. Add external attenuation";
    d.sub = "2H changed 9.6 dB with 10 dB more inside";
    shot(&d, "07f-att-test-fail");
  }
  m.chip[2] = NULL;

  // Transmitter Check: too much at the input
  m.big = "33.5"; m.sub = "2.24 W at 14.2003 MHz";
  m.verdict = "INPUT TOO STRONG"; m.verdict_good = 0; m.verdict_warn = 1;
  m.harm[0] = -45; m.harm[1] = -55;
  m.rows[0] = (ez_item_t){"WORST", "2H  -45 dBc", 1, 0};
  m.rows[1] = (ez_item_t){"MARGIN", "2 dB", 1, 0};
  m.rows[3] = (ez_item_t){"AT THE RF INPUT", "-6.5 dBm", 0, 1};
  m.banner = "Over -10 dBm at the input: add attenuation, or ATT TEST (tap the bars)";
  shot(&m, "08-transmitter-check-too-strong");

  // Signal Generator
  base(&m, EZ_SCR_GEN, "SIGNAL GENERATOR");
  m.chip[0] = "SINE";
  m.gen_freq = "145.500"; m.gen_level = "-30.0"; m.gen_mod = "FM 5 kHz";
  m.gen_field = 0; m.gen_on = 1; m.gen_step = "10 kHz";
  m.note = "Level -115 to -19 dBm. Jog changes the marked value. Tap OUTPUT to switch it on or off.";
  m.keys[0] = "FIELD"; m.keys[1] = "STEP"; m.keys[2] = "FREQ"; m.keys[3] = "MENU";
  m.main_key = -1;
  shot(&m, "09-signal-generator");

  // Filter Test: reference
  base(&m, EZ_SCR_NORMALIZE, "FILTER TEST");
  m.note = "Range 5.700 MHz to 15.700 MHz. Press REFERENCE, wait, then put the filter in.";
  m.verdict = "MEASURING THE REFERENCE  7 / 16";
  m.keys[0] = "START"; m.keys[1] = "STOP"; m.keys[2] = "REFERENCE"; m.keys[3] = "MENU"; m.main_key = 2;
  shot(&m, "10-filter-reference");

  // Filter Test: band pass
  base(&m, EZ_SCR_FILTER, "FILTER TEST");
  m.chip[0] = "NORMALIZED"; m.chip[1] = "RBW 30.0 kHz";
  m.big_label = EZ_MINUS "3 dB WIDTH"; m.big = "2.41"; m.big_unit = "MHz";
  m.verdict = "BAND PASS"; m.sub = "centre 10.700 MHz";
  m.f_start = 5700000; m.f_stop = 15700000;
  m.n_trace = 450; m.trace = trace_buf;
  for (int i = 0; i < 450; i++) {
    float f = 5.7f + 10.0f * i / 449, d = (f - 10.7f) / 1.205f;
    float db = -1.3f - 10 * log10f(1 + powf(d * d, 3));
    trace_buf[i] = (db < -55 ? -55 : db) + noise() * 0.4f;
  }
  m.ref = 5; m.range = 80;
  m.span_lo = (int)((9.495f - 5.7f) / 10 * 449); m.span_hi = (int)((11.905f - 5.7f) / 10 * 449);
  m.limit = -4.3f; m.limit_label = EZ_MINUS "3 dB";
  m.rows[0] = (ez_item_t){"INSERTION LOSS", "1.3 dB"};
  m.rows[1] = (ez_item_t){EZ_MINUS "3 dB EDGES", "9.495 MHz / 11.905 MHz"};
  m.rows[2] = (ez_item_t){EZ_MINUS "40 dB WIDTH", "11.587 MHz"};
  m.rows[3] = (ez_item_t){"SHAPE FACTOR 40 / 3", "4.8"};
  m.n_rows = 4;
  m.keys[0] = "START"; m.keys[1] = "STOP"; m.keys[2] = "REFERENCE"; m.keys[3] = "MEASURE"; m.keys[4] = "MENU";
  m.main_key = 3;
  shot(&m, "11-filter-test");

  // Settings
  base(&m, EZ_SCR_LIST, "SETTINGS");
  m.items[0] = (ez_item_t){"Theme", "ORANGE"};
  m.items[1] = (ez_item_t){"IARU region (band limits)", "1 Europe, Africa"};
  m.items[2] = (ez_item_t){"Date and time", "2026-12-13 20:27"};
  m.items[3] = (ez_item_t){"Ultra mode (above 800 MHz)", "ON", 1, 0};
  m.items[4] = (ez_item_t){"Self test", "pass", 1, 0};
  m.items[5] = (ez_item_t){"Touch calibration", "5 points"};
  m.items[6] = (ez_item_t){"Greeting at power on", "ON"};
  m.items[7] = (ez_item_t){"SD card as USB drive", NULL};
  m.items[8] = (ez_item_t){"Install firmware from SD card", NULL};
  m.items[9] = (ez_item_t){"Firmware update (DFU)", NULL};
  m.items[10] = (ez_item_t){"EasySA " EZ_DOC_VERSION, "EasySA4_" EZ_DOC_HASH};
  m.n_items = 11; m.sel = 7;
  list_keys(&m, "CHANGE");
  shot(&m, "12-settings");
  base(&m, EZ_SCR_KEYPAD, "DATE");
  m.kp_value = "2026-12-1"; m.kp_sel = 11; m.kp_plain = true;
  m.kp_hint = "TYPE THE DATE: YYYYMMDD, THEN OK.  NOW 2026-12-13 20:27";
  shot(&m, "12b-date");
  // the SD card as a USB drive
  base(&m, EZ_SCR_LIST, "USB DISK");
  m.save_keys = 0;
  m.info_title = "USB DISK";
  m.info_big[0] = "The SD card is a USB drive";
  m.info_big[1] = "SD card, 30436 MB";
  m.info2 = "Copy the files on the computer. Measuring is stopped. When you are done, eject "
            "the drive on the computer, then touch the screen or press the jog.";
  m.keys[0] = "DONE"; m.main_key = 0;
  shot(&m, "12c-usb-disk");
  // a program on the computer uses the tinySA ("ui off")
  base(&m, EZ_SCR_MENU, "REMOTE");
  m.save_keys = 0;
  m.info_title = "REMOTE";
  m.info_big[0] = "Controlled by";
  m.info_big[1] = "remote computer";
  m.info2 = "A program on the computer uses the tinySA. Touch the screen or press the jog "
            "to use it here again.";
  m.main_key = -1;
  shot(&m, "16b-remote");
  // install firmware from the SD card: the files, then the question
  base(&m, EZ_SCR_LIST, "INSTALL FIRMWARE: FILE");
  m.items[0] = (ez_item_t){"EasySA-0.21-tinySA-Ultra.bin", NULL};
  m.items[1] = (ez_item_t){"EasySA-0.20-tinySA-Ultra.bin", NULL};
  m.items[2] = (ez_item_t){"tinySA4_v1.4-345.bin", NULL};
  m.n_items = 3; m.sel = 2;
  list_keys(&m, "CHOOSE");
  shot(&m, "12d-firmware-files");
  base(&m, EZ_SCR_LIST, "INSTALL FIRMWARE");
  m.save_keys = 0;
  m.info_title = "INSTALL FIRMWARE?";
  m.info_big[0] = "Installed: EasySA4_" EZ_DOC_HASH;
  m.info_big[1] = "New: tinySA4_v1.4-345-gf38c7d7";
  m.info = "tinySA4_v1.4-345.bin";
  m.info2 = "Settings and calibration are kept. It takes about 15 seconds, then the "
            "tinySA restarts. Do not switch it off meanwhile.";
  m.keys[0] = "INSTALL"; m.keys[1] = "CANCEL"; m.main_key = 1;
  shot(&m, "12e-firmware-ask");

  // Self test
  base(&m, EZ_SCR_SELFTEST, "SELF TEST");
  m.note = "The tinySA checks itself with its own test signal; this takes a while. "
           "Your settings and calibration stay as they are. Then press START.";
  m.keys[0] = "START"; m.keys[1] = "BACK"; m.main_key = 0;
  shot(&m, "13-self-test-start");
  base(&m, EZ_SCR_SELFTEST, "SELF TEST");
  m.st_n = 14;
  for (int i = 0; i < 14; i++) { m.st_status[i] = i < 4 ? 1 : 0; m.st_cause[i] = ""; }
  m.st_cur = 4;
  m.verdict = "RUNNING TEST 5 OF 14";
  shot(&m, "14-self-test-running");
  base(&m, EZ_SCR_SELFTEST, "SELF TEST");
  m.st_n = 14;
  for (int i = 0; i < 14; i++) { m.st_status[i] = i < 2 ? 1 : 0; m.st_cause[i] = ""; }
  m.st_status[2] = 2; m.st_cause[2] = "Signal level ";
  m.verdict = "RUNNING TEST 3 OF 14";
  m.banner = "Cable connected? Touch screen to continue";
  shot(&m, "15-self-test-no-cable");
  base(&m, EZ_SCR_SELFTEST, "SELF TEST");
  m.st_n = 14;
  for (int i = 0; i < 14; i++) { m.st_status[i] = 1; m.st_cause[i] = ""; }
  m.verdict = "ALL 14 TESTS PASSED"; m.verdict_good = 1;
  m.keys[0] = "AGAIN"; m.keys[1] = "BACK"; m.main_key = 0;
  shot(&m, "16-self-test-done");
  return 0;
}
