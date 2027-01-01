/*
 * EasySA Lite: replaces ui.c in the EasySA build for the tinySA Basic
 * (make TARGET=F072 EASY=1). Four task screens (Signal Check, Band Scan,
 * Transmitter Check, Signal Generator) and a few settings, on the 320 x 240
 * screen, in the RAM and flash the tinySA Basic has left once the menus are gone.
 *
 * The jog, touch, touch calibration, DFU and the small helpers the rest of the
 * firmware calls are taken from ui.c (Copyright (c) 2014-2015 TAKAHASHI Tomohiro,
 * 2020-2022 Erik Kaashoek) by way of EasySA for the tinySA Ultra
 * (github.com/AlpineRadioWaves/EasySA, ez/ez_ui.c).
 * The logic of the screens follows EasySA's ez_ui.c, cut down and fitted to the two
 * inputs and two outputs of the tinySA Basic: LOW up to 350 MHz, HIGH from 240
 * to 959 MHz. EasySA Lite picks the port from the frequency and says which.
 *
 * GPL v3 or later, same as the tinySA firmware.
 */
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "nanovna.h"
#include <string.h>
#include <math.h>
#include "ezl_screens.h"
#include "ezl_wf.h"
#include "../ez_touchcal.h"

#pragma GCC push_options
#pragma GCC optimize ("Os")

#define EZL_VERSION "0.8"

//==============================================================================
// What the rest of the firmware expects from ui.c
//==============================================================================
uistat_t uistat = {
 current_trace: 0,
 lever_mode: LM_MARKER,
 marker_delta: FALSE,
 marker_noise: FALSE,
 marker_tracking : FALSE,
 auto_center_marker : FALSE,
 text : "",
};

volatile uint8_t operation_requested = OP_NONE;
volatile uint8_t break_execute = false;
volatile uint8_t abort_enabled = false;
uint8_t menu_current_level = 0;
char kp_buf[16];
char low_level_help_text[12] = "-76..-6";
const char * const averageText[] = { "OFF", "MINH", "MAXH", "MAXD", " AVER4", "A16", "AVER", "QUASI", "TABLE", "DECONV"};
const char * const unit_string[MAX_UNIT_TYPE*2] = { "dBm", "dBmV", "dB"S_MICRO"V", "RAW", "Vrms", "Vpp", "W", "dBV",
                                                    "dB",  "dB",   "dB",           "RAW", "Vrms", "Vpp", "W", "dB" };
// main.c pushes these when it starts in an output mode; EasySA has no menus
const menuitem_t menu_mode[1];
const menuitem_t menu_lowoutputmode[1];
const menuitem_t menu_highoutputmode[1];

extern bool dirty;
static volatile bool ez_dirty = true;   // the screen must be drawn again
static bool wf_blank = true;            // waterfall area needs black clear on next draw

void menu_invoke(int item)                       { (void)item; }
void menu_move_top(void)                         { }
void menu_push_lowoutput(void)                   { }
void menu_push_highoutput(void)                  { }
void menu_push_submenu(const menuitem_t *s)      { (void)s; }
void set_numeric_value(void)                     { }
int  current_menu_is_form(void)                  { return false; }
void draw_menu(void)                             { ez_dirty = true; }
void draw_cal_status(void)                       { }
void ui_mode_menu(void)                          { ez_dirty = true; }
void ui_mode_normal(void)                        { ez_dirty = true; }
// The classic graph never draws: EasySA owns the whole screen
bool isFullScreenMode(void)                      { return true; }
void ez_selftest_progress(void)                  { }

void ui_set_keypad_text(const char *text)
{
  plot_printf(kp_buf, sizeof(kp_buf), "%s", text);
}

void ui_measure(int m, int argc, char *argv[])
{
  (void)m; (void)argc; (void)argv;
  shell_printf("measure: not in EasySA Lite, use the original tinySA firmware\r\n");
}

// Called by the self test (console): back to the mode's defaults
void menu_autosettings_cb(int item, uint16_t data)
{
  (void)item; (void)data;
  reset_settings(setting.mode);
  markers_reset();
  dirty = true;
  ez_dirty = true;
}

void drawMessageBox(const char *header, char *text, uint32_t delay)
{
  int x = (LCD_WIDTH-MESSAGE_BOX_WIDTH)/2, y = LCD_HEIGHT/2-40;
  ili9341_set_background(LCD_MENU_COLOR);
  ili9341_fill(x, y, MESSAGE_BOX_WIDTH, 60);
  ili9341_set_foreground(LCD_MENU_TEXT_COLOR);
  ili9341_drawstring_7x13(header, x + 10, y + 5);
  ili9341_set_background(LCD_FG_COLOR);
  ili9341_fill(x + 3, y + bFONT_STR_HEIGHT + 8, MESSAGE_BOX_WIDTH - 6, 60 - bFONT_STR_HEIGHT - 8 - 3);
  ili9341_set_foreground(LCD_BG_COLOR);
  ili9341_drawstring_7x13(text, x + 20, y + bFONT_STR_HEIGHT + 8 + 14);
  chThdSleepMilliseconds(delay);
	wf_blank = true;
  ez_dirty = true;
}

// Also used by "reset dfu"
void enter_dfu(void)
{
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  ili9341_drawstring_7x13("DFU: Device Firmware Update Mode\n"
                          "To exit DFU mode, please reset device yourself.", 5, 5);
  *((unsigned long *)BOOT_FROM_SYTEM_MEMORY_MAGIC_ADDRESS) = BOOT_FROM_SYTEM_MEMORY_MAGIC;
  NVIC_SystemReset();
}

//==============================================================================
// Jog (from ui.c)
//==============================================================================
#define EVT_BUTTON_SINGLE_CLICK     0x01
#define EVT_BUTTON_DOWN_LONG        0x04
#define EVT_UP                      0x10
#define EVT_DOWN                    0x20
#define EVT_REPEAT                  0x40

#define BUTTON_DOWN_LONG_TICKS      MS2ST(500)
#define BUTTON_REPEAT_TICKS         MS2ST( 40)
#define BUTTON_DEBOUNCE_TICKS       MS2ST(  2)

#define BIT_UP1     3
#define BIT_PUSH    2
#define BIT_DOWN1   1

#define READ_PORT() palReadPort(GPIOA)
#define BUTTON_MASK 0b1110

static uint16_t last_button = 0b0000;
static uint32_t last_button_down_ticks;
static uint32_t last_button_repeat_ticks;

int btn_side(void)
{
  uint16_t cur_button = READ_PORT() & BUTTON_MASK;
  return (cur_button & (1<<BIT_UP1) || cur_button & (1<<BIT_DOWN1)) ? true : false;
}

static int btn_check(void)
{
  systime_t ticks;
  shell_run_pending(true);
  while(TRUE){
    ticks = chVTGetSystemTimeX();
    if(ticks - last_button_down_ticks > BUTTON_DEBOUNCE_TICKS)
      break;
    chThdSleepMilliseconds(10);
  }
  int status = 0;
  uint16_t cur_button = READ_PORT() & BUTTON_MASK;
  uint16_t button_set = (last_button ^ cur_button) & cur_button;
  last_button_down_ticks = ticks;
  last_button = cur_button;

  if (button_set & (1<<BIT_PUSH))
    status |= EVT_BUTTON_SINGLE_CLICK;
  if (button_set & (1<<BIT_UP1))
    status |= (config.flip ? EVT_DOWN : EVT_UP);
  if (button_set & (1<<BIT_DOWN1))
    status |= (config.flip ? EVT_UP : EVT_DOWN);
  return status;
}

static int btn_wait_release(void)
{
  while (TRUE) {
    systime_t ticks = chVTGetSystemTimeX();
    systime_t dt = ticks - last_button_down_ticks;
    chThdSleepMilliseconds(1);
    uint16_t cur_button = READ_PORT() & BUTTON_MASK;
    uint16_t changed = last_button ^ cur_button;
    if (dt >= BUTTON_DOWN_LONG_TICKS && (cur_button & (1<<BIT_PUSH)))
      return EVT_BUTTON_DOWN_LONG;
    else if (changed & (1<<BIT_PUSH)) {
      last_button = cur_button;
      last_button_down_ticks = ticks;
      return EVT_BUTTON_SINGLE_CLICK;
    }
    if (changed) {
      last_button = cur_button;
      last_button_down_ticks = ticks;
      return 0;
    }
    if (dt > BUTTON_DOWN_LONG_TICKS &&
      ticks - last_button_repeat_ticks > BUTTON_REPEAT_TICKS) {
      int status = 0;
      if (cur_button & (1<<BIT_DOWN1))
        status |= (config.flip ? EVT_UP: EVT_DOWN) | EVT_REPEAT;
      if (cur_button & (1<<BIT_UP1))
        status |= (config.flip ? EVT_DOWN:EVT_UP) | EVT_REPEAT;
      last_button_repeat_ticks = ticks;
      return status;
    }
  }
}

//==============================================================================
// Touch (software touch module from ui.c)
//==============================================================================
#define EVT_TOUCH_NONE     0
#define EVT_TOUCH_DOWN     1
#define EVT_TOUCH_PRESSED  2
#define EVT_TOUCH_RELEASED 3

#define TOUCH_INTERRUPT_ENABLED   1
static uint8_t touch_status_flag = 0;
static int8_t last_touch_status = EVT_TOUCH_NONE;
static int16_t last_touch_x;
static int16_t last_touch_y;

#define TOUCH_X_N 3
#define TOUCH_Y_N 4
static int touch_measure_y(void)
{
  palClearPad(GPIOB, GPIOB_XN);
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_ANALOG);
  uint32_t v = 0, cnt = 1<<TOUCH_Y_N;
  do{v+=adc_single_read(ADC_TOUCH_Y);}while(--cnt);
  return v>>TOUCH_Y_N;
}

static int touch_measure_x(void)
{
  palSetPad(GPIOB, GPIOB_YN);
  palClearPad(GPIOA, GPIOA_YP);
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_INPUT);
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_INPUT_ANALOG);
  uint32_t v = 0, cnt = 1<<TOUCH_X_N;
  do{v+=adc_single_read(ADC_TOUCH_X);}while(--cnt);
  return v>>TOUCH_X_N;
}

static inline int touch_status(void)
{
  return adc_single_read(ADC_TOUCH_Y) > TOUCH_THRESHOLD;
}

static void touch_prepare_sense(void)
{
  palSetPadMode(GPIOB, GPIOB_YN, PAL_MODE_INPUT);
  palSetPadMode(GPIOA, GPIOA_YP, PAL_MODE_INPUT_PULLDOWN);
  palSetPad(GPIOB, GPIOB_XN);
  palSetPad(GPIOA, GPIOA_XP);
  palSetPadMode(GPIOB, GPIOB_XN, PAL_MODE_OUTPUT_PUSHPULL);
  palSetPadMode(GPIOA, GPIOA_XP, PAL_MODE_OUTPUT_PUSHPULL);
}

static void touch_start_watchdog(void)
{
  if (touch_status_flag&TOUCH_INTERRUPT_ENABLED) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_start_analog_watchdog();
#ifdef __REMOTE_DESKTOP__
  remote_mouse_down = 0;
#endif
}
static void touch_stop_watchdog(void)
{
  if (!(touch_status_flag&TOUCH_INTERRUPT_ENABLED)) return;
  touch_status_flag^=TOUCH_INTERRUPT_ENABLED;
  adc_stop_analog_watchdog();
}

static const GPTConfig gpt3cfg = {
  20,     // 200Hz timer clock. 200/10 = 20Hz touch check
  NULL,
  0x0020, // CR2:MMS=02 to output TRGO
  0
};

static void touch_init(void){
  touch_prepare_sense();
  gptStart(&GPTD3, &gpt3cfg);
  gptStartContinuous(&GPTD3, 10);
  touch_start_watchdog();
}

static int touch_check(void)
{
  shell_run_pending(true);
  touch_stop_watchdog();
  int stat = touch_status();
  if (stat) {
    int y = touch_measure_y();
    int x = touch_measure_x();
    touch_prepare_sense();
    if (touch_status())
    {
      last_touch_x = x;
      last_touch_y = y;
    }
#ifdef __REMOTE_DESKTOP__
    remote_mouse_down = 0;
  } else {
    stat = remote_mouse_down == 1;
#endif
  }
  if (stat != last_touch_status) {
    last_touch_status = stat;
    return stat ? EVT_TOUCH_PRESSED : EVT_TOUCH_RELEASED;
  }
  return stat ? EVT_TOUCH_DOWN : EVT_TOUCH_NONE;
}

void touch_set(int16_t x, int16_t y) {
  last_touch_x = x;
  last_touch_y = y;
}

static void touch_wait_release(void)
{
  while (touch_check() != EVT_TOUCH_NONE)
    chThdSleepMilliseconds(20);
}

static inline void touch_wait_released(void)
{
  while (touch_check() != EVT_TOUCH_RELEASED)
    ;
}

#define CALIBRATION_OFFSET 16
#define TOUCH_MARK_W        9
#define TOUCH_MARK_H        9
#define TOUCH_MARK_X        4
#define TOUCH_MARK_Y        4
static const uint8_t touch_bitmap[]={
  _BMP16(0b0000100000000000),
  _BMP16(0b0100100100000000),
  _BMP16(0b0010101000000000),
  _BMP16(0b0000100000000000),
  _BMP16(0b1111011110000000),
  _BMP16(0b0000100000000000),
  _BMP16(0b0010101000000000),
  _BMP16(0b0100100100000000),
  _BMP16(0b0000100000000000),
};

// A line of text in the 7x13 font, centred
static void cal_line(int y, const char *fmt, int a, int b)
{
  char t[40];
  plot_printf(t, sizeof t, fmt, a, b);
  ili9341_drawstring_7x13(t, (LCD_WIDTH - (int)strlen(t) * 7) / 2, y);
}

static void getTouchPoint(int x, int y, int step, const char *name, int16_t *data) {
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  ili9341_blitBitmap(x - TOUCH_MARK_X, y - TOUCH_MARK_Y, TOUCH_MARK_W, TOUCH_MARK_H, touch_bitmap);
  cal_line(LCD_HEIGHT/2 + 30, "TOUCH CALIBRATION: %d OF 5", step, 0);
  cal_line(LCD_HEIGHT/2 + 46, name, 0, 0);
  touch_wait_released();
  data[0] = last_touch_x;
  data[1] = last_touch_y;
}

// Five marks: the four corners and the middle, a least squares fit (ez_touchcal.c);
// if a touch lands more than 12 pixels from its mark, nothing is saved.
#define EZ_TOUCHCAL_MAX_ERR 12
void touch_cal_exec(void)
{
  static const struct { int16_t x, y; const char *name; } mark[5] = {
    {CALIBRATION_OFFSET, CALIBRATION_OFFSET, "TOUCH THE CROSS UPPER LEFT"},
    {LCD_WIDTH - 1 - CALIBRATION_OFFSET, CALIBRATION_OFFSET, "TOUCH THE CROSS UPPER RIGHT"},
    {LCD_WIDTH - 1 - CALIBRATION_OFFSET, LCD_HEIGHT - 1 - CALIBRATION_OFFSET, "TOUCH THE CROSS LOWER RIGHT"},
    {CALIBRATION_OFFSET, LCD_HEIGHT - 1 - CALIBRATION_OFFSET, "TOUCH THE CROSS LOWER LEFT"},
    {LCD_WIDTH / 2, LCD_HEIGHT / 2, "TOUCH THE CROSS IN THE MIDDLE"},
  };
  int16_t raw[5][2], target[5][2], cal[4];
  for (int i = 0; i < 5; i++) {
    getTouchPoint(mark[i].x, mark[i].y, i + 1, mark[i].name, raw[i]);
    target[i][0] = config.flip ? LCD_WIDTH - 1 - mark[i].x : mark[i].x;
    target[i][1] = config.flip ? LCD_HEIGHT - 1 - mark[i].y : mark[i].y;
  }
  float err = ez_touchcal_fit(5, raw, target, LCD_WIDTH, LCD_HEIGHT, CALIBRATION_OFFSET, cal);
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  if (err >= 0 && err <= EZ_TOUCHCAL_MAX_ERR) {
    for (int i = 0; i < 4; i++) config.touch_cal[i] = cal[i];
    config_save();
    cal_line(LCD_HEIGHT/2 - 16, "TOUCH CALIBRATION SAVED", 0, 0);
    cal_line(LCD_HEIGHT/2 + 4, "LARGEST ERROR %d PIXELS", (int)(err + 0.5f), 0);
  } else {
    cal_line(LCD_HEIGHT/2 - 16, "NOT SAVED: A TOUCH MISSED", 0, 0);
    cal_line(LCD_HEIGHT/2 + 4, "THE OLD ONE STAYS. TRY AGAIN", 0, 0);
  }
  chThdSleepMilliseconds(2000);
  ez_dirty = true;
}

void touch_position(int *x, int *y)
{
#ifdef __REMOTE_DESKTOP__
  if (remote_mouse_down) {
    *x = last_touch_x;
    *y = last_touch_y;
    return;
  }
#endif
  int tx = ((LCD_WIDTH-1-CALIBRATION_OFFSET)*(last_touch_x - config.touch_cal[0]) + CALIBRATION_OFFSET * (config.touch_cal[2] - last_touch_x)) / (config.touch_cal[2] - config.touch_cal[0]);
  if (tx<0) tx = 0; else if (tx>=LCD_WIDTH ) tx = LCD_WIDTH -1;
  int ty = ((LCD_HEIGHT-1-CALIBRATION_OFFSET)*(last_touch_y - config.touch_cal[1]) + CALIBRATION_OFFSET * (config.touch_cal[3] - last_touch_y)) / (config.touch_cal[3] - config.touch_cal[1]);
  if (ty<0) ty = 0; else if (ty>=LCD_HEIGHT) ty = LCD_HEIGHT-1;
  if (config.flip) {
    tx = LCD_WIDTH - 1 - tx;
    ty = LCD_HEIGHT - 1 - ty;
  }
  *x = tx;
  *y = ty;
}

void touch_draw_test(void)
{
  int x0, y0;
  int x1, y1;
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  ili9341_drawstring("TOUCH PANEL, DRAW LINES, PRESS BUTTON TO FINISH", OFFSETX, LCD_HEIGHT - FONT_GET_HEIGHT);
  while (touch_check() != EVT_TOUCH_PRESSED)
    ;
  do {
    if (touch_check() == EVT_TOUCH_PRESSED){
      touch_position(&x0, &y0);
      do {
        chThdSleepMilliseconds(50);
        touch_position(&x1, &y1);
        ili9341_line(x0, y0, x1, y1);
        x0 = x1;
        y0 = y1;
      } while (touch_check() != EVT_TOUCH_RELEASED);
    }
  } while (!(btn_check() & EVT_BUTTON_SINGLE_CLICK));
  ez_dirty = true;
}

void wait_user(void)
{
  touch_wait_released();
}

int check_touched(void)
{
  return touch_check() == EVT_TOUCH_RELEASED;
}

// Jog interrupt (from ui.c)
static void extcb1(EXTDriver *extp, expchannel_t channel)
{
  (void)extp;
  if (channel < 9) {
    operation_requested|=OP_LEVER;
    break_execute = true;
  }
}

static const EXTConfig extcfg = {
  {
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_RISING_EDGE | EXT_CH_MODE_AUTOSTART | EXT_MODE_GPIOA, extcb1},
    {EXT_CH_MODE_RISING_EDGE | EXT_CH_MODE_AUTOSTART | EXT_MODE_GPIOA, extcb1},
    {EXT_CH_MODE_RISING_EDGE | EXT_CH_MODE_AUTOSTART | EXT_MODE_GPIOA, extcb1},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL}
  }
};

void handle_touch_interrupt(void)
{
  operation_requested|= OP_TOUCH;
}

//==============================================================================
// Drawing: the platform side of ezl_gfx.c
//==============================================================================
uint16_t *ezl_buf = spi_buffer;
int ezl_buf_pixels = SPI_BUFFER_SIZE;
uint8_t *ezl_mem;                                // the classic graph's buffers (plot_borrow_memory)

uint16_t ezl_native(ezl_color_t c) { return (uint16_t)(c << 8 | c >> 8); }
void ezl_send(int x, int y, int w, int h) { ili9341_bulk(x, y, w, h); }

//==============================================================================
// EasySA Lite
//==============================================================================
static ezl_model_t M;
static uint8_t ez_screen = EZL_SCR_MENU;
static uint8_t menu_sel;
static uint8_t dfu_armed;            // Settings: the first press on Firmware update arms it

// Text for the current frame (model strings point in here), in ezl_mem
static int txt_n;
static const char *keep(const char *s)
{
  int len = strlen(s) + 1;
  if (txt_n + len > EZL_TEXT_SIZE) return "";
  char *d = (char *)ezl_mem + EZL_MEM_TEXT + txt_n;
  memcpy(d, s, len);
  txt_n += len;
  return d;
}
#define cat_str ezl_cat
#define EZ_LINE 64

static void sweep_on(void)  { sweep_mode |= SWEEP_ENABLE; }
static void sweep_off(void) { sweep_mode &= ~SWEEP_ENABLE; }

//------------------------------------------------------------------------------
// The ports of the tinySA Basic: LOW 0.1 to 350 MHz, HIGH 240 to 959 MHz, in
// and out. A range that fits on LOW goes there: its attenuator, filter and
// calibration are better there.
//------------------------------------------------------------------------------
#define LOW_MAX   ((freq_t)DEFAULT_MAX_FREQ)            // 350 MHz
#define HIGH_MIN  ((freq_t)HIGH_MIN_FREQ_MHZ * 1000000)
#define HIGH_MAX  ((freq_t)HIGH_MAX_FREQ_MHZ * 1000000)
#define FREQ_MIN  ((freq_t)100000)

static void input_for(freq_t hi)
{
  int mode = hi <= LOW_MAX ? M_LOW : M_HIGH;
  if (setting.mode != mode) set_mode(mode);
}
static const char *input_name(void) { return setting.mode == M_HIGH ? "HIGH IN" : "LOW IN"; }

//------------------------------------------------------------------------------
// Bands (kHz), grouped for the band lists, per IARU region. Only what the tinySA
// Basic reaches (up to 959 MHz). New bands go at the end: the index is kept.
//------------------------------------------------------------------------------
enum { GRP_HF, GRP_VHF, GRP_DEV, GROUP_COUNT };
#define R1 1
#define R2 2
#define R3 4
#define RALL (R1 | R2 | R3)
typedef struct { const char *name; uint8_t group, regions; uint32_t lo[3], hi[3]; } ezband_t;
#define SAME(lo, hi) {lo, lo, lo}, {hi, hi, hi}
static const ezband_t bands[] = {
  {"160 m", GRP_HF, RALL, {1810, 1800, 1800}, {2000, 2000, 2000}},
  {"80 m",  GRP_HF, RALL, {3500, 3500, 3500}, {3800, 4000, 3900}},
  {"40 m",  GRP_HF, RALL, {7000, 7000, 7000}, {7200, 7300, 7200}},
  {"30 m",  GRP_HF, RALL, SAME(10100, 10150)},
  {"20 m",  GRP_HF, RALL, SAME(14000, 14350)},
  {"17 m",  GRP_HF, RALL, SAME(18068, 18168)},
  {"15 m",  GRP_HF, RALL, SAME(21000, 21450)},
  {"12 m",  GRP_HF, RALL, SAME(24890, 24990)},
  {"10 m",  GRP_HF, RALL, SAME(28000, 29700)},
  {"6 m",   GRP_VHF, RALL, {50000, 50000, 50000}, {52000, 54000, 54000}},
  {"2 m",   GRP_VHF, RALL, {144000, 144000, 144000}, {146000, 148000, 148000}},
  {"70 cm", GRP_VHF, RALL, {430000, 420000, 430000}, {440000, 450000, 440000}},
  {"CB",       GRP_DEV, RALL, SAME(26965, 27405)},
  {"FM radio", GRP_DEV, RALL, {87500, 88000, 76000}, {108000, 108000, 108000}},
  {"Airband",  GRP_DEV, RALL, SAME(118000, 137000)},
  {"PMR446",   GRP_DEV, R1, SAME(446000, 446200)},
  {"ISM 433",  GRP_DEV, R1 | R3, SAME(433050, 434790)},
  {"ISM 868",  GRP_DEV, R1, SAME(863000, 870000)},
  {"LTE 800",  GRP_DEV, R1, SAME(791000, 821000)},
  {"GSM 900",  GRP_DEV, R1 | R3, SAME(925000, 959000)},
  {"DAB+",     GRP_DEV, R1 | R3, SAME(174000, 240000)},
  {"1.25 m",   GRP_VHF, R2, SAME(222000, 225000)},
  {"33 cm",    GRP_VHF, R2, SAME(902000, 928000)},
  {"MURS",     GRP_DEV, R2, SAME(151820, 154600)},
  {"NOAA WX",  GRP_DEV, R2, SAME(162400, 162550)},
  {"FRS/GMRS", GRP_DEV, R2, SAME(462550, 467725)},
  {"LTE 700",  GRP_DEV, R2, SAME(729000, 756000)},
  {"Cell 850", GRP_DEV, R2, SAME(869000, 894000)},
  {"ISM 915",  GRP_DEV, RALL, SAME(902000, 928000)},
  {"UHF CB",   GRP_DEV, R3, SAME(476400, 477420)},
  {"LTE 700",  GRP_DEV, R3, SAME(758000, 803000)},
  // Amateur bands of Region 1 only, and there only in some countries (4 m: IARU band plan 70.0-70.5 MHz)
  {"8 m",      GRP_VHF, R1, SAME(40000, 41000)},
  {"4 m",      GRP_VHF, R1, SAME(70000, 70500)},
};
#define BAND_COUNT (sizeof bands / sizeof bands[0])
#define BAND_2M  10
#define BAND_20M 4
static const char *const group_name[GROUP_COUNT] = {"Amateur HF", "Amateur VHF / UHF", "Radio and devices"};

static uint8_t ez_region;            // 0, 1, 2: IARU Region 1, 2, 3
static uint8_t ez_theme;             // 0 orange, 1 black / white, 2 white / black
static const char *const region_name[3] = {"1 Europe, Africa", "2 Americas", "3 Asia, Pacific"};

static bool band_ok(int b)       { return b >= 0 && b < (int)BAND_COUNT && (bands[b].regions >> ez_region) & 1; }
static uint32_t band_lo(int b)   { return bands[b].lo[ez_region]; }   // kHz
static uint32_t band_hi(int b)   { return bands[b].hi[ez_region]; }

// The n-th band of a group in the region in use, lowest first; -1 none
static int group_band(int g, int n)
{
  uint32_t after = 0;
  int found = -1;
  for (int k = 0; k <= n; k++) {
    found = -1;
    for (int b = 0; b < (int)BAND_COUNT; b++)
      if (bands[b].group == g && band_ok(b) && band_lo(b) > after &&
          (found < 0 || band_lo(b) < band_lo(found)))
        found = b;
    if (found < 0) return -1;
    after = band_lo(found);
  }
  return found;
}

static int group_count(int g)
{
  int n = 0;
  while (group_band(g, n) >= 0) n++;
  return n;
}

static int band_pos(int b)
{
  for (int n = 0; ; n++) {
    int k = group_band(bands[b].group, n);
    if (k < 0) return -1;
    if (k == b) return n;
  }
}

// What usually sits at a frequency (kHz ranges, the first match wins, per region)
typedef struct { uint32_t lo, hi; const char *name; uint8_t regions; } ezusual_t;
static const ezusual_t usual[] = {
  {1840, 1843, "FT8", RALL}, {3573, 3576, "FT8", RALL}, {7074, 7077, "FT8", RALL},
  {10136, 10139, "FT8", RALL}, {14074, 14077, "FT8", RALL}, {18100, 18103, "FT8", RALL},
  {21074, 21077, "FT8", RALL}, {24915, 24918, "FT8", RALL}, {28074, 28077, "FT8", RALL},
  {50313, 50316, "FT8", RALL},
  {121495, 121505, "Emergency", RALL},
  {144295, 144305, "SSB calling", R1}, {144795, 144805, "APRS", R1}, {145495, 145505, "FM calling", R1},
  {145594, 145800, "Repeater", R1},
  {432195, 432205, "SSB calling", R1}, {433495, 433505, "FM calling", R1}, {438640, 439430, "Repeater", R1},
  {433050, 434790, "ISM device", R1}, {446000, 446200, "PMR446", R1},
  {868095, 868105, "LoRaWAN", R1}, {868295, 868305, "LoRaWAN", R1}, {868495, 868505, "LoRaWAN", R1},
  {144195, 144205, "SSB calling", R2}, {144385, 144395, "APRS", R2}, {146515, 146525, "FM calling", R2},
  {145100, 145500, "Repeater", R2}, {146605, 147395, "Repeater", R2},
  {432095, 432105, "SSB calling", R2}, {445995, 446005, "FM calling", R2},
  {162395, 162555, "NOAA WX", R2}, {462545, 462730, "FRS/GMRS", R2}, {467545, 467730, "FRS/GMRS", R2},
  {151815, 151945, "MURS", R2}, {154565, 154605, "MURS", R2},
  {476400, 477420, "UHF CB", R3}, {433050, 434790, "ISM device", R3},
};

static const char *usual_name(freq_t f)
{
  uint32_t k = (uint32_t)(f / 1000);
  for (unsigned i = 0; i < sizeof usual / sizeof usual[0]; i++)
    if ((usual[i].regions >> ez_region) & 1 && k >= usual[i].lo && k <= usual[i].hi) return usual[i].name;
  return NULL;
}

// kHz as MHz with only the decimals it needs: 144, 87.5, 433.05, 18.068
static char *fmt_khz_mhz(char *p, uint32_t khz)
{
  p = ezl_fmt_uint(p, khz / 1000);
  uint32_t r = khz % 1000;
  if (r) {
    *p++ = '.';
    for (uint32_t d = 100; r; d /= 10) { *p++ = '0' + r / d; r %= d; }
    *p = 0;
  }
  return p;
}

static char *fmt_range(char *p, int band)
{
  uint32_t lo = band_lo(band), hi = band_hi(band);
  if (hi < 10000) {
    p = ezl_fmt_uint(p, lo);
    *p++ = '-';
    return cat_str(ezl_fmt_uint(p, hi), " kHz");
  }
  p = fmt_khz_mhz(p, lo);
  *p++ = '-';
  return cat_str(fmt_khz_mhz(p, hi), " MHz");
}

//------------------------------------------------------------------------------
// Kept over power off: the last of the five RTC backup registers of the tinySA
// Basic (main.c uses the first four). Everything but the frequencies fits.
//------------------------------------------------------------------------------
#if USED_BACKUP_SIZE != 4 || MAX_BACKUP_SIZE != 5
#error "EasySA Lite needs backup register 4"
#endif
#define EZ_BKP   ((volatile uint32_t *)&backup)[4]
#define EZ_MAGIC 1u                      // bits 30-31; bits 28-29: the theme

static const uint32_t sc_spans[] = {50000, 200000, 1000000, 5000000, 20000000};
#define SC_SPANS (sizeof sc_spans / sizeof sc_spans[0])
static freq_t sc_target = 145500000;
static uint8_t sc_span = 2;
static uint8_t bs_band = BAND_2M;
static const int8_t tx_limits[] = {-40, -43, -50, -60, -70};   // dBc
#define TX_LIMITS (sizeof tx_limits / sizeof tx_limits[0])
#define TX_ATT_MAX 70
static uint8_t tx_band = BAND_20M;
static uint8_t tx_att = 40;                      // dB, external attenuator
static uint8_t tx_limit = 1;                     // -43 dBc
// Signal Generator: the tinySA Basic has fixed AM depth and FM deviations
typedef struct { const char *name; uint8_t mod; } genmod_t;
static const genmod_t gen_mods[] = { {"OFF", MO_NONE}, {"AM", MO_AM}, {"FM narrow", MO_NFM}, {"FM wide", MO_WFM} };
#define GEN_MODS (sizeof gen_mods / sizeof gen_mods[0])
static const uint32_t gen_steps[] = {1000, 10000, 100000, 1000000, 10000000};
#define GEN_STEPS (sizeof gen_steps / sizeof gen_steps[0])
static freq_t gen_freq = 145500000;
static int16_t gen_level_x10 = -300;             // dBm x 10
static uint8_t gen_mod, gen_step = 2, gen_field;
static bool gen_on;                              // never kept: the output always starts off

static void ez_store(void)
{
  EZ_BKP = (EZ_MAGIC << 30) | ((uint32_t)ez_theme << 28) | ((uint32_t)gen_mod << 26) | ((uint32_t)gen_step << 23) |
           ((uint32_t)(tx_att / 10) << 20) | ((uint32_t)tx_limit << 17) | ((uint32_t)tx_band << 11) |
           ((uint32_t)bs_band << 5) | ((uint32_t)sc_span << 2) | ez_region;
}

static void ez_recall(void)
{
  uint32_t f = EZ_BKP;
  if ((f >> 30) != EZ_MAGIC) return;
  if (((f >> 28) & 3) < EZL_THEMES)       ez_theme = (f >> 28) & 3;
  ezl_set_theme(ez_theme);
  if ((f & 3) < 3)                        ez_region = f & 3;
  if (((f >> 2) & 7) < SC_SPANS)          sc_span = (f >> 2) & 7;
  if (((f >> 5) & 63) < BAND_COUNT)       bs_band = (f >> 5) & 63;
  if (((f >> 11) & 63) < BAND_COUNT)      tx_band = (f >> 11) & 63;
  if (((f >> 17) & 7) < TX_LIMITS)        tx_limit = (f >> 17) & 7;
  tx_att = ((f >> 20) & 7) * 10;
  if (((f >> 23) & 7) < GEN_STEPS)        gen_step = (f >> 23) & 7;
  gen_mod = (f >> 26) & 3;
}

static void bands_check(void)
{
  if (!band_ok(bs_band)) bs_band = BAND_2M;
  if (!band_ok(tx_band)) tx_band = BAND_20M;
}

static void no_external_gain(void)
{
  if (setting.external_gain != 0) set_external_gain(0);
}

// Noise floor: the mean of the points below the mean
static float noise_floor(void)
{
  int n = sweep_points;
  float sum = 0, low = 0;
  int nl = 0;
  for (int i = 0; i < n; i++) sum += actual_t[i];
  float mean = sum / n;
  for (int i = 0; i < n; i++)
    if (actual_t[i] <= mean) { low += actual_t[i]; nl++; }
  return nl ? low / nl : mean;
}

static int peak_index(void)
{
  int best = 0;
  for (int i = 1; i < sweep_points; i++)
    if (actual_t[i] > actual_t[best]) best = i;
  return best;
}

static char *fmt_rbw(char *p)
{
  p = cat_str(p, "RBW ");
  return ezl_fmt_freq(p, (uint32_t)actual_rbw_x10 * 100, 1);
}

static void chart_auto(float top)
{
  float ref = ceilf((top + 10.0f) / 10.0f) * 10.0f;
  M.ref = ref < -20 ? -20 : ref;
  M.range = 100;
  M.trace = actual_t;
  M.n_trace = sweep_points;
}

static void chart_freqs(freq_t a, freq_t b)
{
  char t[EZ_LINE];
  ezl_fmt_freq(t, a, 3); M.f_left = keep(t);
  ezl_fmt_freq(t, b, 3); M.f_right = keep(t);
}

//------------------------------------------------------------------------------
// Signal Check
//------------------------------------------------------------------------------
static bool sc_valid;
static int16_t sc_peak;
static float sc_level, sc_floor;

static void sc_apply(void)
{
  freq_t half = sc_spans[sc_span] / 2;
  if (sc_target < FREQ_MIN) sc_target = FREQ_MIN;
  if (sc_target > HIGH_MAX - half) sc_target = HIGH_MAX - half;
  // above LOW: the whole span on HIGH
  if (sc_target + half > LOW_MAX && sc_target < HIGH_MIN + half) sc_target = HIGH_MIN + half;
  input_for(sc_target + half);
  set_average(TRACE_ACTUAL, AV_OFF);
  no_external_gain();
  set_sweep_frequency(ST_CENTER, sc_target);
  set_sweep_frequency(ST_SPAN, sc_spans[sc_span]);
  set_sweep_frequency(ST_CENTER, sc_target);
  sc_valid = false;
  sweep_on();
  ez_store();
}

static void sc_analyze(void)
{
  if (sweep_points < 2) return;
  sc_peak = peak_index();
  sc_floor = noise_floor();
  sc_level = actual_t[sc_peak];
  sc_valid = true;
}

// "S9+50": HF S9 = -73 dBm, above 30 MHz S9 = -93 dBm
static char *fmt_smeter(char *p, float dbm, freq_t f)
{
  float s9 = f < 30000000 ? -73.0f : -93.0f;
  *p++ = 'S';
  if (dbm >= s9) {
    *p++ = '9';
    int over = (int)(dbm - s9 + 0.5f);
    if (over >= 1) { *p++ = '+'; p = ezl_fmt_uint(p, over); }
    *p = 0;
    return p;
  }
  int s = 9 - (int)((s9 - dbm) / 6.0f + 0.999f);
  if (s < 0) s = 0;
  return ezl_fmt_uint(p, s);
}

static void model_signal(void)
{
  char b[EZ_LINE], *e;
  M.screen = EZL_SCR_SIGNAL;
  M.title = "SIGNAL CHECK";
  M.chip[0] = input_name();
  if (actual_rbw_x10) { fmt_rbw(b); M.chip[1] = keep(b); }
  M.big_label = "LEVEL AT PEAK";
  M.big_unit = "dBm";
  M.keys[0] = "<"; M.keys[1] = "FREQ"; M.keys[2] = ">"; M.keys[3] = "SPAN"; M.keys[4] = "MENU";
  M.main_key = 1;
  ezl_fmt_freq(b, sc_target, 4);
  M.rows[0] = (ezl_item_t){"TARGET", keep(b), 0, 0};
  ezl_fmt_freq(b, sc_spans[sc_span], 0);
  M.rows[3] = (ezl_item_t){"SPAN (PRESS JOG)", keep(b), 0, 0};
  M.rows[1].label = "PEAK AT";
  M.rows[2].label = "OFFSET";
  M.n_rows = 4;
  freq_t half = sc_spans[sc_span] / 2;
  chart_freqs(sc_target - half, sc_target + half);
  if (!sc_valid) { M.verdict = "MEASURING"; return; }
  freq_t fp = getFrequency(sc_peak);
  float snr = sc_level - sc_floor;
  ezl_fmt_fixed(b, sc_level, sc_level <= -99.95f ? 0 : 1);
  M.big = keep(b);
  if (snr < 6.0f) {
    M.verdict = "NO SIGNAL"; M.verdict_warn = 1;
  } else {
    M.verdict_good = 1;
    M.rating = sc_level >= -30 ? 5 : sc_level >= -50 ? 4 : sc_level >= -70 ? 3 : sc_level >= -90 ? 2 : 1;
    static const char *const word[] = {"", "VERY WEAK", "WEAK", "MEDIUM", "GOOD", "STRONG"};
    M.verdict = word[M.rating];
  }
  e = fmt_smeter(b, sc_level, fp);
  e = cat_str(e, "  -  ");
  ezl_fmt_power(e, sc_level);
  M.sub = keep(b);
  if (snr >= 6.0f) {
    ezl_fmt_freq(b, fp, 4);
    M.rows[1].value = keep(b);
    int32_t off = (int32_t)(fp - sc_target);
    e = b;
    *e++ = off < 0 ? '-' : '+';
    ezl_fmt_freq(e, (uint32_t)(off < 0 ? -off : off), 1);
    M.rows[2].value = keep(b);
    M.marker = sc_peak;
  }
  chart_auto(sc_level);
  M.target = (int16_t)(sweep_points / 2);
  if (sc_level > 0.0f)
    M.banner = "DANGER: over 0 dBm at the input. Add attenuation now";
  else if (sc_level > -10.0f)
    M.banner = "Very strong signal: put an attenuator before the input";
}

static void sc_step(int dir)
{
  freq_t step = sc_spans[sc_span] / 10;
  if (dir < 0 && sc_target <= FREQ_MIN + step) return;
  sc_target = dir > 0 ? sc_target + step : sc_target - step;
  sc_apply();
}

//------------------------------------------------------------------------------
// Band Scan
//------------------------------------------------------------------------------
static bool bs_hold;                 // max hold: catch signals that come and go
static bool bs_wf;                   // show waterfall instead of peak list
static bool bs_valid;
static bool wf_new;                  // a finished sweep row is waiting to scroll
static uint32_t wf_span;             // band signature matching current waterfall rows
static uint8_t bs_sel, bs_n;
static int16_t bs_idx[EZL_PEAKS];

static void bs_apply(void)
{
  bs_valid = false;
  bs_n = bs_sel = 0;
  freq_t lo = (freq_t)band_lo(bs_band) * 1000, hi = (freq_t)band_hi(bs_band) * 1000;
  input_for(hi);
  no_external_gain();
  set_average(TRACE_ACTUAL, bs_hold ? AV_MAX_HOLD : AV_OFF);
  set_sweep_frequency(ST_START, lo);
  set_sweep_frequency(ST_STOP, hi > HIGH_MAX ? HIGH_MAX : hi);
  sweep_on();
  ez_store();
}

// The strongest local maxima, 10 dB over the noise, not closer than 1/40 of the band
static void bs_analyze(void)
{
  int n = sweep_points;
  if (n < 3) return;
  float thr = noise_floor() + 10.0f;
  int sep = n / 40 < 2 ? 2 : n / 40;
  bs_n = 0;
  while (bs_n < EZL_PEAKS) {
    int best = -1;
    for (int i = 1; i < n - 1; i++) {
      float v = actual_t[i];
      if (v < thr || v < actual_t[i - 1] || v < actual_t[i + 1]) continue;
      if (best >= 0 && v <= actual_t[best]) continue;
      bool near = false;
      for (int k = 0; k < bs_n; k++)
        if (i > bs_idx[k] - sep && i < bs_idx[k] + sep) { near = true; break; }
      if (!near) best = i;
    }
    if (best < 0) break;
    bs_idx[bs_n++] = best;
  }
  if (bs_sel >= bs_n) bs_sel = bs_n ? bs_n - 1 : 0;
  bs_valid = true;
}

static void model_scan(void)
{
  char b[EZ_LINE], *e;
  M.screen = EZL_SCR_SCAN;
  M.title = "BAND SCAN";
  e = cat_str(b, bands[bs_band].name);
  e = cat_str(e, "  ");
  fmt_range(e, bs_band);
  M.chip[0] = keep(b);
  M.chip[1] = bs_hold ? "MAX HOLD" : input_name();
  M.keys[0] = "BAND"; M.keys[1] = bs_hold ? "LIVE" : "HOLD"; M.keys[2] = "CHECK";
	M.keys[3] = bs_wf ? "LIST" : "WF"; M.keys[4] = "MENU";
  M.main_key = bs_n ? 2 : -1;
  M.sel = bs_sel;
	M.wf = bs_wf;
	M.wf_lo = bs_valid ? ezl_wf_floor(noise_floor()) : EZL_WF_DEF_FLOOR;
  chart_freqs((freq_t)band_lo(bs_band) * 1000, (freq_t)band_hi(bs_band) * 1000);
  M.ref = -20; M.range = 100;
  if (!bs_valid) return;
  float top = -120;
  for (int i = 0; i < bs_n; i++) {
    freq_t f = getFrequency(bs_idx[i]);
    float lv = actual_t[bs_idx[i]];
    ezl_fmt_freq(b, f, 4);
    M.peaks[i].freq = keep(b);
    e = ezl_fmt_fixed(b, lv, 1);
    cat_str(e, " dBm");
    M.peaks[i].level = keep(b);
    M.peaks[i].name = usual_name(f);
    M.peaks[i].idx = bs_idx[i];
    if (lv > top) top = lv;
  }
  M.n_peaks = bs_n;
  chart_auto(bs_n ? top : noise_floor() + 20);
}

//------------------------------------------------------------------------------
// Transmitter Check: a sweep of the band finds the fundamental, then one narrow
// sweep on each harmonic up to the top of the input in use. Every value is held
// when the transmitter stops, until RESET or a new signal.
//------------------------------------------------------------------------------
#define TX_HARM 6
static uint8_t tx_stage;             // 0: band sweep, k: sweep on k * f0
static freq_t tx_f0;
static float tx_res[TX_HARM];
static uint8_t tx_n, tx_kmax;
static bool tx_found;
static float tx_input = -150;        // dBm at the input in the last sweep

static freq_t tx_span(void) { return tx_f0 < 60000000 ? 200000 : 1000000; }

static void tx_band_sweep(void)
{
  tx_stage = 0;
  set_sweep_frequency(ST_START, (freq_t)band_lo(tx_band) * 1000);
  set_sweep_frequency(ST_STOP, (freq_t)band_hi(tx_band) * 1000);
}

static void tx_zoom(int k)
{
  tx_stage = k;
  set_sweep_frequency(ST_CENTER, tx_f0 * k);
  set_sweep_frequency(ST_SPAN, tx_span());
  set_sweep_frequency(ST_CENTER, tx_f0 * k);
}

static void tx_apply(void)
{
  input_for((freq_t)band_hi(tx_band) * 1000);
  set_average(TRACE_ACTUAL, AV_OFF);
  set_external_gain(-(float)tx_att);
  tx_n = 0;
  tx_found = false;
  tx_input = -150;
  tx_band_sweep();
  sweep_on();
  ez_store();
}

static void tx_analyze(void)
{
  int n = sweep_points;
  if (n < 2) return;
  int best = peak_index();
  float top = actual_t[best], fl = noise_floor();
  tx_input = top - (float)tx_att;
  if (tx_stage == 0) {
    tx_found = top - fl >= 20.0f;
    if (!tx_found) return;
    tx_f0 = getFrequency(best);
    tx_kmax = 1;
    while (tx_kmax < TX_HARM && tx_f0 * (tx_kmax + 1) + tx_span() / 2 <= maxFreq) tx_kmax++;
    tx_zoom(1);
    return;
  }
  if (tx_stage == 1) {
    if (top - fl < 20.0f) { tx_found = false; tx_band_sweep(); return; }   // gone: hold
    freq_t f = getFrequency(best);
    freq_t d = f > tx_f0 ? f - tx_f0 : tx_f0 - f;
    if (tx_n && d > tx_span() / 2) tx_n = 0;     // another signal: the old harmonics go
    tx_f0 = f;
  }
  tx_res[tx_stage - 1] = top;
  if (tx_n < tx_stage) tx_n = tx_stage;
  if (tx_stage < tx_kmax) { tx_zoom(tx_stage + 1); return; }
  tx_band_sweep();
}

static void model_tx(void)
{
  char b[EZ_LINE], *e;
  float lim = tx_limits[tx_limit];
  M.screen = EZL_SCR_TX;
  M.title = "TX CHECK";
  M.chip[0] = bands[tx_band].name;
  e = cat_str(b, "EXT ATT ");
  e = ezl_fmt_uint(e, tx_att);
  cat_str(e, " dB");
  M.chip[1] = tx_att ? keep(b) : "NO EXT ATT";
  M.chip_warn = tx_att ? 0 : 2;
  M.keys[0] = "ATT"; M.keys[1] = "LIMIT"; M.keys[2] = "BAND"; M.keys[3] = "RESET"; M.keys[4] = "MENU";
  M.big_label = setting.mode == M_HIGH ? "FUNDAMENTAL (1H), HIGH IN" : "FUNDAMENTAL (1H), LOW IN";
  M.big_unit = "dBm";
  M.limit = lim;
  M.kmax = tx_kmax;
  e = ezl_fmt_uint(b, tx_att);
  cat_str(e, " dB");
  M.rows[2] = (ezl_item_t){"EXT ATTENUATOR (JOG)", keep(b), 0, tx_att == 0};
  float in = tx_n ? tx_res[0] - (float)tx_att : tx_input;
  if (in > -149) {
    e = ezl_fmt_fixed(b, in, 1);
    cat_str(e, " dBm");
    M.rows[3] = (ezl_item_t){"AT THE INPUT", keep(b), in <= -10.0f, in > -10.0f};
  } else M.rows[3].label = "AT THE INPUT";
  M.rows[0].label = "WORST";
  M.rows[1].label = "MARGIN";
  M.n_rows = 4;
  if (tx_input > 0.0f)
    M.banner = "DANGER: over 0 dBm at the input. Add attenuation now";
  else if (tx_input > -10.0f)
    M.banner = "Over -10 dBm at the input: add attenuation";
  if (!tx_n) {
    M.verdict = tx_found ? "MEASURING" : "NO SIGNAL";
    M.verdict_warn = !tx_found;
    e = cat_str(b, "Key the transmitter on ");
    cat_str(e, bands[tx_band].name);
    if (!tx_found) M.sub = keep(b);
    return;
  }
  float p0 = tx_res[0];
  ezl_fmt_fixed(b, p0, 1);
  M.big = keep(b);
  e = ezl_fmt_power(b, p0);
  e = cat_str(e, " at ");
  ezl_fmt_freq(e, tx_f0, 4);
  M.sub = keep(b);
  int worst = -1;
  float wdbc = -200;
  M.n_harm = tx_n - 1;
  for (int k = 1; k < tx_n; k++) {
    float dbc = tx_res[k] - p0;
    M.harm[k - 1] = dbc;
    if (dbc > wdbc) { wdbc = dbc; worst = k; }
  }
  bool clean = worst < 0 || wdbc <= lim;
  M.verdict = tx_n < tx_kmax ? (tx_found ? "MEASURING" : "INCOMPLETE") : clean ? "CLEAN" : "HARMONICS HIGH";
  M.verdict_good = tx_n >= tx_kmax && clean;
  M.verdict_warn = tx_n >= tx_kmax ? !clean : !tx_found;
  // over -10 dBm the tinySA may make harmonics of its own: no verdict
  if (p0 - (float)tx_att > -10.0f) M.verdict = "INPUT TOO STRONG", M.verdict_good = 0, M.verdict_warn = 1;
  if (worst > 0) {
    e = ezl_fmt_uint(b, worst + 1);
    e = cat_str(e, "H  ");
    e = ezl_fmt_fixed(e, wdbc, 0);
    cat_str(e, " dBc");
    M.rows[0] = (ezl_item_t){"WORST", keep(b), clean, !clean};
    e = ezl_fmt_fixed(b, lim - wdbc, 0);
    cat_str(e, " dB");
    M.rows[1] = (ezl_item_t){"MARGIN", keep(b), clean, !clean};
  }
  if (tx_kmax < TX_HARM && tx_n >= tx_kmax && !M.banner)
    M.banner = setting.mode == M_HIGH ? "Higher harmonics: above 959 MHz, out of range"
                                      : "Higher harmonics: above 350 MHz, out of range of LOW";
}

static void tx_att_step(int dir)
{
  int a = tx_att + dir * 10;
  if (a < 0 || a > TX_ATT_MAX) return;
  tx_att = a;
  tx_apply();
}

//------------------------------------------------------------------------------
// Signal Generator: LOW output up to 350 MHz, HIGH output above. The hardware
// takes a change on the next pass of the sweep loop, so the sweep runs all the
// time on this screen.
//------------------------------------------------------------------------------
#define GEN_MIN 10000

static void gen_apply(void)
{
  if (gen_freq < GEN_MIN) gen_freq = GEN_MIN;
  if (gen_freq > HIGH_MAX) gen_freq = HIGH_MAX;
  int mode = gen_freq <= LOW_MAX ? M_GENLOW : M_GENHIGH;
  no_external_gain();
  if (setting.mode != mode) set_mode(mode);       // starts muted
  set_sweep_frequency(ST_CW, gen_freq);
  set_level(gen_level_x10 / 10.0f);
  gen_level_x10 = (int16_t)lroundf(setting.level * 10.0f);   // as clamped by the core
  set_modulation_frequency(1000);
  set_modulation(gen_mods[gen_mod].mod);
  setting.mute = !gen_on;
  dirty = true;
  sweep_on();
  ez_store();
}

// Leaving the generator: output off, back to an input mode, and one pass of the
// sweep loop so the hardware really stops sending
static void gen_stop(void)
{
  gen_on = false;
  setting.mute = true;
  set_modulation(MO_NONE);
  set_mode(M_LOW);
  dirty = true;
  resume_once(1);
}

static void gen_change(int dir)
{
  switch (gen_field) {
  case 0: {
    freq_t st = gen_steps[gen_step];
    if (dir < 0 && gen_freq < GEN_MIN + st) return;
    gen_freq = dir > 0 ? gen_freq + st : gen_freq - st;
    break;
  }
  case 1: gen_level_x10 += dir * 10; break;
  case 2: gen_mod = (gen_mod + GEN_MODS + dir) % GEN_MODS; break;
  }
  gen_apply();
}

static void model_gen(void)
{
  char b[EZ_LINE], *e;
  M.screen = EZL_SCR_GEN;
  M.title = "SIGNAL GENERATOR";
  {
    uint32_t khz = (gen_freq + 500) / 1000;      // MHz with 3 decimals, digits only
    e = ezl_fmt_uint(b, khz / 1000);
    *e++ = '.';
    uint32_t r = khz % 1000;
    *e++ = '0' + r / 100; *e++ = '0' + r / 10 % 10; *e++ = '0' + r % 10;
    *e = 0;
  }
  M.gen_freq = keep(b);
  ezl_fmt_fixed(b, gen_level_x10 / 10.0f, 1);
  M.gen_level = keep(b);
  M.gen_mod = gen_mods[gen_mod].name;
  M.gen_field = gen_field;
  M.gen_on = gen_on;
  M.gen_port = setting.mode == M_GENHIGH ? "HIGH OUT" : "LOW OUT";
  ezl_fmt_freq(b, gen_steps[gen_step], 0);
  M.gen_step = keep(b);
  e = cat_str(b, "Level ");
  e = ezl_fmt_fixed(e, level_min(), 0);
  e = cat_str(e, " to ");
  e = ezl_fmt_fixed(e, level_max(), 0);
  cat_str(e, " dBm. Tap OUTPUT to switch it on or off.");
  M.note = keep(b);
  // no ON / OFF key: a tap on the OUTPUT box switches the output
  M.keys[0] = "FIELD"; M.keys[1] = "STEP"; M.keys[2] = "FREQ"; M.keys[3] = "MENU";
  M.main_key = -1;
}

//------------------------------------------------------------------------------
// Keypad: a frequency for Signal Check or the generator
//------------------------------------------------------------------------------
static char kp_text[12];
static uint8_t kp_len, kp_sel, kp_return;

static void kp_open(void)
{
  kp_len = 0;
  kp_text[0] = 0;
  kp_sel = 0;
  kp_return = ez_screen;
  ez_screen = EZL_SCR_KEYPAD;
}

// "433.92" in units of unit Hz
static freq_t kp_parse(freq_t unit)
{
  uint32_t whole = 0, frac = 0, div = 1;
  bool dot = false;
  for (const char *p = kp_text; *p; p++) {
    if (*p == '.') { dot = true; continue; }
    if (!dot) whole = whole * 10 + (*p - '0');
    else if (div < 1000000) { frac = frac * 10 + (*p - '0'); div *= 10; }
  }
  return whole * unit + (freq_t)((uint64_t)frac * unit / div);
}

static void kp_key(int k)
{
  if (k <= EZL_KP_9 || k == EZL_KP_DOT) {
    if (kp_len >= sizeof kp_text - 1) return;
    if (k == EZL_KP_DOT && strchr(kp_text, '.')) return;
    kp_text[kp_len++] = k == EZL_KP_DOT ? '.' : '0' + k;
    kp_text[kp_len] = 0;
  } else if (k == EZL_KP_BACK) {
    if (kp_len) kp_text[--kp_len] = 0;
  } else if (k == EZL_KP_CANCEL) {
    ez_screen = kp_return;
  } else if (k == EZL_KP_MHZ || k == EZL_KP_KHZ) {
    freq_t f = kp_parse(k == EZL_KP_MHZ ? 1000000 : 1000);
    ez_screen = kp_return;
    if (!kp_len || !f) return;
    if (kp_return == EZL_SCR_GEN) { gen_freq = f; gen_apply(); }
    else { sc_target = f; sc_apply(); }
  }
}

static void model_keypad(void)
{
  M.screen = EZL_SCR_KEYPAD;
  M.title = kp_return == EZL_SCR_GEN ? "GENERATOR: FREQUENCY" : "SIGNAL CHECK: FREQUENCY";
  M.kp_value = kp_text;
  M.kp_sel = kp_sel;
}

//------------------------------------------------------------------------------
// Lists: settings, band groups, bands
//------------------------------------------------------------------------------
enum { LIST_SETTINGS, LIST_GROUPS, LIST_BANDS };
enum { SET_REGION, SET_THEME, SET_TOUCH_CAL, SET_DFU, SET_ABOUT, SET_COUNT };
static const char *const theme_name[EZL_THEMES] = {"Orange", "Black / white", "White / black"};
static uint8_t list_kind, list_sel, list_group, list_owner;

static int list_count(void)
{
  if (list_kind == LIST_SETTINGS) return SET_COUNT;
  if (list_kind == LIST_GROUPS) return GROUP_COUNT;
  return group_count(list_group);
}

static void list_open(uint8_t kind, uint8_t sel)
{
  list_kind = kind;
  list_sel = sel;
  ez_screen = EZL_SCR_LIST;
}

static void model_list(void)
{
  char b[EZ_LINE];
  M.screen = EZL_SCR_LIST;
  int n = list_count();
  if (n > EZL_LIST_MAX) n = EZL_LIST_MAX;
  M.n_items = n;
  M.sel = list_sel;
  M.keys[0] = "UP"; M.keys[1] = "DOWN"; M.keys[2] = "SELECT"; M.keys[3] = "BACK"; M.main_key = 2;
  if (list_kind == LIST_SETTINGS) {
    M.title = "SETTINGS";
    M.items[SET_REGION] = (ezl_item_t){"Region (band plan)", region_name[ez_region], 0, 0};
    M.items[SET_THEME] = (ezl_item_t){"Theme", theme_name[ez_theme], 0, 0};
    M.items[SET_TOUCH_CAL] = (ezl_item_t){"Touch calibration", NULL, 0, 0};
    M.items[SET_DFU] = (ezl_item_t){"Firmware update (DFU)", dfu_armed ? "press again" : "press twice", 0, dfu_armed};
    M.items[SET_ABOUT] = (ezl_item_t){"EasySA Lite " EZL_VERSION, VERSION, 0, 0};
    return;
  }
  int in_use = list_owner == EZL_SCR_TX ? tx_band : bs_band;
  if (list_kind == LIST_GROUPS) {
    M.title = list_owner == EZL_SCR_TX ? "TX CHECK: BANDS" : "BAND SCAN: BANDS";
    for (int g = 0; g < GROUP_COUNT; g++)
      M.items[g] = (ezl_item_t){group_name[g], bands[in_use].group == g ? bands[in_use].name : NULL, 0, 0};
    return;
  }
  M.title = group_name[list_group];
  for (int i = 0; i < n; i++) {
    int bd = group_band(list_group, i);
    fmt_range(b, bd);
    M.items[i] = (ezl_item_t){bands[bd].name, keep(b), bd == in_use, 0};
  }
}

//------------------------------------------------------------------------------
// Main menu
//------------------------------------------------------------------------------
enum { MENU_SIGNAL, MENU_SCAN, MENU_TX, MENU_GEN, MENU_SETTINGS, MENU_COUNT };
static const char *const menu_label[MENU_COUNT] = { "Signal Check", "Band Scan", "TX Check", "Generator", "Settings" };
static const char *const menu_note[MENU_COUNT] = {
  "How strong is a signal, and is it on the right frequency? Pick a frequency, read the level. Up to 350 MHz on LOW, above on HIGH.",
  "Which signals are in a band? The strongest ones in a list. Pick one to check it.",
  "A transmitter's power and its harmonics, through an attenuator. Clean or not, against a limit.",
  "A test signal: frequency, level, AM or FM. Up to 350 MHz from LOW, above from HIGH. It starts switched off.",
  "Band plan region, touch calibration, firmware update.",
};

static void model_menu(void)
{
  char b[EZ_LINE];
  M.screen = EZL_SCR_MENU;
  M.title = "MAIN MENU";
  for (int i = 0; i < MENU_COUNT; i++) M.items[i].label = menu_label[i];
  ezl_fmt_freq(b, sc_target, 3);
  M.items[MENU_SIGNAL].value = keep(b);
  M.items[MENU_SCAN].value = bands[bs_band].name;
  M.items[MENU_TX].value = bands[tx_band].name;
  M.items[MENU_GEN].value = gen_on ? "ON" : "off";
  M.n_items = MENU_COUNT;
  M.sel = menu_sel;
  M.note = menu_note[menu_sel];
  M.keys[0] = "UP"; M.keys[1] = "DOWN"; M.keys[2] = "OPEN"; M.main_key = 2;
}

//------------------------------------------------------------------------------
// Navigation
//------------------------------------------------------------------------------
static void go(uint8_t screen)
{
  if (MODE_OUTPUT(setting.mode) && screen != EZL_SCR_GEN && screen != EZL_SCR_KEYPAD)
    gen_stop();
  ez_screen = screen;
  dfu_armed = 0;
  if (screen == EZL_SCR_SIGNAL) sc_apply();
  else if (screen == EZL_SCR_SCAN) bs_apply();
  else if (screen == EZL_SCR_TX) tx_apply();
  else if (screen == EZL_SCR_GEN) gen_apply();
  else if (screen != EZL_SCR_KEYPAD) { sweep_off(); no_external_gain(); }
  ez_dirty = true;
}

static void menu_open(int i)
{
  if (i == MENU_SIGNAL) go(EZL_SCR_SIGNAL);
  else if (i == MENU_SCAN) go(EZL_SCR_SCAN);
  else if (i == MENU_TX) go(EZL_SCR_TX);
  else if (i == MENU_GEN) { gen_on = false; go(EZL_SCR_GEN); }
  else { go(EZL_SCR_LIST); list_open(LIST_SETTINGS, 0); }
}

static void bs_check(void)
{
  if (!bs_n) return;
  sc_target = getFrequency(bs_idx[bs_sel]);
  go(EZL_SCR_SIGNAL);
}

static void band_list(uint8_t owner, uint8_t band)
{
  list_group = bands[band].group;
  list_owner = owner;
  sweep_off();
  no_external_gain();
  list_open(LIST_GROUPS, list_group);
}

static void list_choose(int i)
{
  switch (list_kind) {
  case LIST_SETTINGS:
    if (i == SET_REGION) { ez_region = (ez_region + 1) % 3; bands_check(); ez_store(); }
    else if (i == SET_THEME) { ez_theme = (ez_theme + 1) % EZL_THEMES; ezl_set_theme(ez_theme); ez_store(); }
    else if (i == SET_TOUCH_CAL) touch_cal_exec();
    else if (i == SET_DFU) { if (dfu_armed) enter_dfu(); dfu_armed = 1; }
    break;
  case LIST_GROUPS: {
    list_group = i;
    int in_use = list_owner == EZL_SCR_TX ? tx_band : bs_band;
    list_open(LIST_BANDS, bands[in_use].group == i && band_pos(in_use) >= 0 ? band_pos(in_use) : 0);
    break;
  }
  case LIST_BANDS:
    if (list_owner == EZL_SCR_TX) tx_band = group_band(list_group, i);
    else bs_band = group_band(list_group, i);
    go(list_owner);
    break;
  }
  ez_dirty = true;
}

static void list_back(void)
{
  if (list_kind == LIST_BANDS) list_open(LIST_GROUPS, list_group);
  else if (list_kind == LIST_GROUPS) go(list_owner);
  else go(EZL_SCR_MENU);
}

// Jog: up / down move, a press is the main action, a long press goes back
static void on_jog_move(int dir)
{
  switch (ez_screen) {
  case EZL_SCR_MENU:   menu_sel = (menu_sel + MENU_COUNT + dir) % MENU_COUNT; break;
  case EZL_SCR_LIST: {
    int n = list_count();
    list_sel = (list_sel + n + dir) % n;
    dfu_armed = 0;
    break;
  }
  case EZL_SCR_SIGNAL: sc_step(dir); break;
  case EZL_SCR_SCAN:   if (bs_n) bs_sel = (bs_sel + bs_n + dir) % bs_n; break;
  case EZL_SCR_TX:     tx_att_step(dir); break;
  case EZL_SCR_GEN:    gen_change(dir); break;
  case EZL_SCR_KEYPAD:
    do kp_sel = (kp_sel + 16 + dir) % 16; while (ezl_kp_order[kp_sel] == EZL_KP_NONE);
    break;
  }
  ez_dirty = true;
}

static void on_jog_press(void)
{
  switch (ez_screen) {
  case EZL_SCR_MENU:   menu_open(menu_sel); break;
  case EZL_SCR_LIST:   list_choose(list_sel); break;
  case EZL_SCR_SIGNAL: sc_span = (sc_span + 1) % SC_SPANS; sc_apply(); break;
  case EZL_SCR_SCAN:   bs_check(); break;
  case EZL_SCR_TX:     tx_apply(); break;
  case EZL_SCR_GEN:    gen_field = (gen_field + 1) % 3; break;
  case EZL_SCR_KEYPAD: kp_key(ezl_kp_order[kp_sel]); break;
  }
  ez_dirty = true;
}


// The jog push still held for ms more (true), or let go before (false)
static bool jog_held(int ms)
{
  systime_t t0 = chVTGetSystemTimeX();
  while (READ_PORT() & (1<<BIT_PUSH)) {
#ifdef __WATCHDOG__
    wdgReset(&WDGD1);
#endif
    if (chVTGetSystemTimeX() - t0 >= MS2ST(ms)) return true;
    chThdSleepMilliseconds(5);
  }
  return false;
}

// Wait until the jog push is let go, so the long press gives no click after it
static void jog_release(void)
{
  while (READ_PORT() & (1<<BIT_PUSH)) {
#ifdef __WATCHDOG__
    wdgReset(&WDGD1);
#endif
    chThdSleepMilliseconds(5);
  }
  last_button = READ_PORT() & BUTTON_MASK;
}

static void ez_redraw(void);

static void on_jog_long(void)
{
  // main menu: the jog held for 3 s (0.5 s are gone) switches to the next theme
  if (ez_screen == EZL_SCR_MENU) {
    if (jog_held(2500)) {
      ez_theme = (ez_theme + 1) % EZL_THEMES;
      ezl_set_theme(ez_theme);
      ez_store();
      ez_redraw();
      jog_release();
    }
    ez_dirty = true;
    return;
  }
  if (ez_screen == EZL_SCR_KEYPAD) ez_screen = kp_return;
  else if (ez_screen == EZL_SCR_LIST) list_back();
  else go(EZL_SCR_MENU);
  ez_dirty = true;
}

static void on_key(int k)
{
  switch (ez_screen) {
  case EZL_SCR_MENU:
    if (k == 0) on_jog_move(-1);
    else if (k == 1) on_jog_move(1);
    else menu_open(menu_sel);
    break;
  case EZL_SCR_LIST:
    if (k == 0) on_jog_move(-1);
    else if (k == 1) on_jog_move(1);
    else if (k == 2) list_choose(list_sel);
    else list_back();
    break;
  case EZL_SCR_SIGNAL:
    if (k == 0) sc_step(-1);
    else if (k == 1) kp_open();
    else if (k == 2) sc_step(1);
    else if (k == 3) { sc_span = (sc_span + 1) % SC_SPANS; sc_apply(); }
    else go(EZL_SCR_MENU);
    break;
  case EZL_SCR_SCAN:
    if (k == 0) band_list(EZL_SCR_SCAN, bs_band);
    else if (k == 1) { bs_hold = !bs_hold; bs_apply(); }
    else if (k == 2) bs_check();
	else if (k == 3) { bs_wf = !bs_wf; wf_blank = true; }
    else go(EZL_SCR_MENU);
    break;
  case EZL_SCR_TX:
    if (k == 0) { tx_att = tx_att >= TX_ATT_MAX ? 0 : tx_att + 10; tx_apply(); }
    else if (k == 1) { tx_limit = (tx_limit + 1) % TX_LIMITS; ez_store(); }
    else if (k == 2) band_list(EZL_SCR_TX, tx_band);
    else if (k == 3) tx_apply();
    else go(EZL_SCR_MENU);
    break;
  case EZL_SCR_GEN:
    if (k == 0) gen_field = (gen_field + 1) % 3;
    else if (k == 1) { gen_step = (gen_step + 1) % GEN_STEPS; ez_store(); }
    else if (k == 2) kp_open();
    else go(EZL_SCR_MENU);
    break;
  }
  ez_dirty = true;
}

static void on_touch(int x, int y)
{
  if (ez_screen == EZL_SCR_KEYPAD) {
    int i = ezl_keypad_at(x, y);
    if (i >= 0) { kp_sel = i; kp_key(ezl_kp_order[i]); }
    ez_dirty = true;
    return;
  }
  if (y >= EZL_KEYS_Y) {
    int k = ezl_key_at(&M, x);
    if (k >= 0) on_key(k);
    return;
  }
  if (y < EZL_STATUS_H) return;
  int ry = y - EZL_STATUS_H;
  if (ez_screen == EZL_SCR_MENU && x < EZL_MENU_W) {
    int i = ry / EZL_MENU_ROW_H;
    if (i < MENU_COUNT) { if (i == menu_sel) menu_open(i); else menu_sel = i; }
  } else if (ez_screen == EZL_SCR_LIST) {
    int vis = (EZL_KEYS_Y - EZL_STATUS_H) / EZL_LIST_ROW_H, first = list_sel >= vis ? list_sel - vis + 1 : 0;
    int i = first + ry / EZL_LIST_ROW_H;
    if (i < list_count()) { if (i == list_sel) list_choose(i); else { list_sel = i; dfu_armed = 0; } }
  } else if (ez_screen == EZL_SCR_SIGNAL && x < EZL_LEFT_W) {
    kp_open();                                    // tap the readout to type a frequency
  } else if (ez_screen == EZL_SCR_GEN && x < EZL_GEN_W) {
    int f = ry < 76 ? 0 : ry < 136 ? 1 : 2;
    if (f == 0 && gen_field == 0) kp_open();      // tap the frequency again to type it
    gen_field = f;
  } else if (ez_screen == EZL_SCR_GEN && ry < 70) {
    gen_on = !gen_on;                             // the OUTPUT box
    gen_apply();
  } else if (ez_screen == EZL_SCR_SCAN && !bs_wf && y >= EZL_SCAN_LIST_Y) {
    int i = (y - EZL_SCAN_LIST_Y) / EZL_SCAN_ROW_H;
    if (i < bs_n) { if (i == bs_sel) bs_check(); else bs_sel = i; }
  }
  ez_dirty = true;
}

//------------------------------------------------------------------------------
// Drawing
//------------------------------------------------------------------------------
static int8_t battery_percent(void)
{
  int16_t v = adc_vbat_read();
  if (v <= 0) return -1;
  int p = (v - 3300) * 100 / (4200 - 3300);
  return p < 0 ? 0 : p > 100 ? 100 : p;
}

/* Scroll LCD GRAM down by 1 row in safe chunks, then write new top row */
static void wf_scroll_line(float lo)
{
	int rows = ezl_wf_chunk_rows(EZL_WF_W, (int)(SPI_BUFFER_SIZE * sizeof(pixel_t)),
	                             EZL_WF_READ_BPP);
	if (rows <= 0) return;
	for (int y = EZL_WF_BOT - 1; y > EZL_WF_Y;) {
		int n = y - EZL_WF_Y < rows ? y - EZL_WF_Y : rows;
		ili9341_read_memory(EZL_WF_X, y - n, EZL_WF_W, n, spi_buffer);
		ili9341_bulk(EZL_WF_X, y - n + 1, EZL_WF_W, n);
		y -= n;
	}
	if (ezl_wf_row(spi_buffer, EZL_WF_W, actual_t, sweep_points, lo) > 0)
		ili9341_bulk(EZL_WF_X, EZL_WF_Y, EZL_WF_W, 1);
}

static void ez_redraw(void)
{
  memset(&M, 0, sizeof M);
  txt_n = 0;
  M.battery = battery_percent();
  M.marker = M.target = -1;
  M.main_key = -1;
  switch (ez_screen) {
  case EZL_SCR_MENU:   model_menu(); break;
  case EZL_SCR_LIST:   model_list(); break;
  case EZL_SCR_SIGNAL: model_signal(); break;
  case EZL_SCR_SCAN:   model_scan(); break;
  case EZL_SCR_TX:     model_tx(); break;
  case EZL_SCR_GEN:    model_gen(); break;
  case EZL_SCR_KEYPAD: model_keypad(); break;
  }
	bool wf = (ez_screen == EZL_SCR_SCAN) && M.wf && !M.banner && !M.msg &&
	          sweep_points > 1;
	if (wf) {
		uint32_t span = band_lo(bs_band) ^ (band_hi(bs_band) << 8);
		if (span != wf_span) {
			wf_span = span;
			wf_blank = true;
		}
		M.wf_clear = wf_blank ? 1 : 0;
	}
  ezl_draw(&M);
	if (wf) {
		wf_blank = false;
		if (wf_new && bs_valid && !bs_hold)
			wf_scroll_line(M.wf_lo);
	} else {
		wf_blank = true;
	}
	wf_new = false;
}

#ifdef __UI_OFF__
// "ui off" from a program on the computer (the EasySA Web App, the EasySA App): Lite
// steps aside and says so; a touch, the jog or "ui on" brings it back, in the main
// menu (the program may have changed the mode, the RBW, ...)
bool ui_off = false;
volatile bool ui_on_notice = false;
static bool ui_back;

void set_ui(bool on)
{
  if (on == !ui_off)
    return;
  if (on) {
    ui_off = false;
    ui_on_notice = true;
    ui_back = true;
    ez_dirty = true;
    return;
  }
  memset(&M, 0, sizeof M);
  txt_n = 0;
  M.battery = battery_percent();
  M.marker = M.target = -1;
  M.main_key = -1;
  M.screen = EZL_SCR_REMOTE;
  M.title = "REMOTE";
  ezl_draw(&M);
	wf_blank = true;
  ui_off = true;
}

void set_ui_text(char *text)
{
  (void)text;
  ui_off = false;
  set_ui(false);
}
#endif

void ui_init(void)
{
  extStart(&EXTD1, &extcfg);
  touch_init();
  uint32_t size;
  ezl_mem = plot_borrow_memory(&size);           // the classic graph never draws in EasySA
  if (size < EZL_MEM_SIZE) {                     // a build error: say so instead of a broken screen
    ili9341_drawstring_7x13("EasySA Lite: plot memory too small", 5, 5);
    while (true) ;
  }
  ez_recall();
  bands_check();
  // The last session may have ended in an output mode: the generator must not stay on
  if (MODE_OUTPUT(setting.mode)) {
    setting.mute = true;
    set_mode(M_LOW);
    resume_once(1);
  }
  sweep_off();
  ez_dirty = true;
}

void ui_process(void)
{
  // a finished sweep: new numbers for the screen
  if (completed && (sweep_mode & SWEEP_ENABLE)) {
    if (ez_screen == EZL_SCR_SIGNAL) { sc_analyze(); ez_dirty = true; }
    else if (ez_screen == EZL_SCR_SCAN) { bs_analyze(); wf_new = true; ez_dirty = true; }
    else if (ez_screen == EZL_SCR_TX) { tx_analyze(); ez_dirty = true; }
  }
#ifdef __UI_OFF__
  bool wake = false;
  if (ui_back) {                                  // back from "ui off": start clean in the main menu
    ui_back = false;
    go(EZL_SCR_MENU);
  }
#endif
  static uint16_t previous_button_state = 0;
  int button_state = READ_PORT() & BUTTON_MASK;
  if ((operation_requested&OP_LEVER) || previous_button_state != button_state) {
    int status = btn_check();
#ifdef __UI_OFF__
    if (ui_off) wake = status != 0;
    else
#endif
    if (status & EVT_BUTTON_SINGLE_CLICK) {
      if (btn_wait_release() == EVT_BUTTON_DOWN_LONG) on_jog_long();
      else on_jog_press();
    } else if (status & (EVT_UP | EVT_DOWN)) {
      do {
        on_jog_move(status & EVT_UP ? 1 : -1);
        ez_redraw();
        ez_dirty = false;
      } while ((status = btn_wait_release()) & (EVT_UP | EVT_DOWN));
    }
    previous_button_state = READ_PORT() & BUTTON_MASK;
    chSysLock();
    operation_requested &= ~OP_LEVER;
    chSysUnlock();
  }
  if (operation_requested&OP_TOUCH) {
    int status = touch_check();
#ifdef __UI_OFF__
    if (ui_off) {
      if (status != EVT_TOUCH_NONE) { touch_wait_release(); wake = true; }
    } else
#endif
    if (status == EVT_TOUCH_PRESSED || status == EVT_TOUCH_DOWN) {
      int x, y;
      touch_position(&x, &y);
      touch_wait_release();
      on_touch(x, y);
    }
    chSysLock();
    operation_requested &= ~OP_TOUCH;
    chSysUnlock();
  }
#ifdef __UI_OFF__
  if (wake)
    set_ui(true);
#endif
  touch_start_watchdog();
  if (ez_dirty && !UI_OFF) {
    ez_dirty = false;
    ez_redraw();
  }
}

#pragma GCC pop_options
