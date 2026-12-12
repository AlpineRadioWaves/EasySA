/*
 * EasySA: replaces ui.c in the EasySA build (make EASY=1).
 *
 * The jog, touch, touch calibration, DFU and the small helpers the rest of the
 * firmware calls are taken from ui.c (Copyright (c) 2014-2015 TAKAHASHI Tomohiro,
 * 2020-2022 Erik Kaashoek). The menu functions the console and sa_core.c call
 * do nothing here: EasySA draws its own screens (ez_screens.c).
 *
 * GPL v3 or later, same as the tinySA firmware.
 */
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include "nanovna.h"
#include <string.h>
#include <math.h>
#include "ez_screens.h"

#pragma GCC push_options
#pragma GCC optimize ("Os")

#define EZ_VERSION "0.1"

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
char kp_buf[64];
char range_text[20];
char low_level_help_text[12] = "-76..-6";
float nf_gain;
bool sd_repeat;
#ifdef __SD_FILE_BROWSER__
char sd_preset_path[FF_LFN_BUF] = {0};
#endif
const char * const averageText[] = { "OFF", "MINH", "MAXH", "MAXD", " AVER4", "A16", "AVER", "QUASI", "TABLE", "DECONV"};
const char * const unit_string[MAX_UNIT_TYPE*2] = { "dBm", "dBmV", "dB"S_MICRO"V", "RAW", "Vrms", "Vpp", "W", "dBV",
                                                    "dB",  "dB",   "dB",           "RAW", "Vrms", "Vpp", "W", "dB" };
// main.c pushes these when it starts in an output mode; EasySA has no menus
const menuitem_t menu_mode[1];
const menuitem_t menu_lowoutputmode[1];
const menuitem_t menu_highoutputmode[1];

extern bool dirty;
static void ez_redraw(void);
static volatile bool ez_dirty = true;   // the screen must be drawn again

void menu_invoke(int item)                       { (void)item; }
void menu_move_top(void)                         { }
void menu_push_lowoutput(void)                   { }
void menu_push_submenu(const menuitem_t *s)      { (void)s; }
void set_numeric_value(void)                     { }
void refresh_sweep_menu(int i)                   { (void)i; }
int  current_menu_is_form(void)                  { return false; }
void draw_menu(void)                             { ez_dirty = true; }
void draw_menu_mask(uint32_t mask)               { (void)mask; ez_dirty = true; }
void draw_cal_status(void)                       { }
void ui_mode_menu(void)                          { ez_dirty = true; }
void ui_mode_normal(void)                        { ez_dirty = true; }
// The classic graph never draws: EasySA owns the whole screen
bool isFullScreenMode(void)                      { return true; }

void ui_set_keypad_text(const char *text)
{
  plot_printf(kp_buf, sizeof(kp_buf), "%s", text);
}

void ui_measure(int m, int argc, char *argv[])
{
  (void)m; (void)argc; (void)argv;
  shell_printf("measure: not in EasySA, use the original tinySA firmware\r\n");
}

void save_csv(uint8_t mask) { (void)mask; }

#ifdef __USE_USB_MSC__
void usb_disk_mode(void)
{
  shell_printf("usbdisk: not in EasySA, use the original tinySA firmware\r\n");
}
#endif

// Called by the self test: back to the mode's defaults
void menu_autosettings_cb(int item, uint16_t data)
{
  (void)item; (void)data;
  reset_settings(setting.mode);
  markers_reset();
  dirty = true;
  ez_dirty = true;
}

#ifdef __UI_OFF__
bool ui_off = false;
volatile bool ui_on_notice = false;

static void ui_off_line(const char *s, int line)
{
  int w = 0;
  for (const char *p = s; *p; p++)
    w += wFONT_GET_WIDTH(*p);
  ili9341_drawstring_10x14(s, (LCD_WIDTH - w)/2, (LCD_HEIGHT - wFONT_GET_HEIGHT)/2 + line*2*wFONT_STR_HEIGHT);
}

void set_ui(bool on)
{
  if (on == !ui_off)
    return;
  if (on) {
    ui_off = false;
    ui_on_notice = true;
    ez_dirty = true;
    return;
  }
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  ui_off_line("Remote only mode. Touch screen to enable UI", 0);
  ui_off = true;
}

void set_ui_text(char *text)
{
  int w = 0;
  for (char *p = text; *p; p++) {
    if ((uint8_t)*p > '~')
      *p = '?';
    w += wFONT_GET_WIDTH(*p);
    if (w > LCD_WIDTH) {
      *p = 0;
      break;
    }
  }
  ui_off = false;
  set_ui(false);
  ui_off_line(text, 1);
}
#endif

void drawMessageBox(const char *header, char *text, uint32_t delay)
{
#ifdef __UI_OFF__
  if (ui_off) {
    shell_printf("%s: %s\r\n", header, text);
    return;
  }
#endif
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
#define NO_EVENT                    0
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
  if (cur_button & (1<<BIT_UP1) || cur_button & (1<<BIT_DOWN1))
    return true;
  return false;
}

static int btn_check(void)
{
  systime_t ticks;
  shell_run_pending(true);
#ifdef __WATCHDOG__
  wdgReset(&WDGD1);
#endif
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
#ifdef __WATCHDOG__
    wdgReset(&WDGD1);
#endif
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
#ifdef __WATCHDOG__
  wdgReset(&WDGD1);
#endif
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
#ifdef TINYSA4
  gptStart(&GPTD1, &gpt3cfg);
  gptStartContinuous(&GPTD1, 10);
#else
  gptStart(&GPTD3, &gpt3cfg);
  gptStartContinuous(&GPTD3, 10);
#endif
  touch_start_watchdog();
}

static int touch_check(void)
{
  shell_run_pending(true);
#ifdef TINYSA4
  if (setting.lock_display)
    return EVT_TOUCH_NONE;
#endif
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

static void getTouchPoint(uint16_t x, uint16_t y, const char *name, int16_t *data) {
  ili9341_set_foreground(LCD_FG_COLOR);
  ili9341_set_background(LCD_BG_COLOR);
  ili9341_clear_screen();
  ili9341_blitBitmap(x, y, TOUCH_MARK_W, TOUCH_MARK_H, touch_bitmap);
  lcd_printf((LCD_WIDTH-18*FONT_WIDTH)/2, (LCD_HEIGHT-FONT_GET_HEIGHT)/2, "TOUCH %s *", name);
  touch_wait_released();
  data[0] = last_touch_x;
  data[1] = last_touch_y;
}

void touch_cal_exec(void)
{
  const uint16_t x1 = CALIBRATION_OFFSET - TOUCH_MARK_X;
  const uint16_t y1 = CALIBRATION_OFFSET - TOUCH_MARK_Y;
  const uint16_t x2 = LCD_WIDTH  - 1 - CALIBRATION_OFFSET - TOUCH_MARK_X;
  const uint16_t y2 = LCD_HEIGHT - 1 - CALIBRATION_OFFSET - TOUCH_MARK_Y;
  uint16_t p1 = 0, p2 = 2;
  if (config.flip) {p1 = 2, p2 = 0;}
  getTouchPoint(x1, y1, "UPPER LEFT", &config.touch_cal[p1]);
  getTouchPoint(x2, y2, "LOWER RIGHT", &config.touch_cal[p2]);
  config_save();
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
#ifdef  __USE_SD_CARD__
  if (channel == 12)
    SD_PowerOff();
#endif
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
#ifdef __WAIT_CTS_WHILE_SLEEPING__
    {EXT_CH_MODE_RISING_EDGE | EXT_CH_MODE_AUTOSTART | EXT_MODE_GPIOB, extcb1},
#else
    {EXT_CH_MODE_DISABLED, NULL},
#endif
    {EXT_CH_MODE_DISABLED, NULL},
    {EXT_CH_MODE_DISABLED, NULL},
#ifdef  __USE_SD_CARD__
    {EXT_CH_MODE_RISING_EDGE | EXT_CH_MODE_AUTOSTART | EXT_MODE_GPIOB, extcb1},
#else
    {EXT_CH_MODE_DISABLED, NULL},
#endif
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
// EasySA
//==============================================================================
static ez_model_t M;
static uint8_t ez_screen = EZ_SCR_MENU;
static uint8_t ez_theme = 0;
static uint8_t menu_sel, list_sel;
static uint8_t dfu_armed;            // Settings: the first press on Firmware update arms it

// Text for the current frame (model strings point in here)
static char txt[320];
static int txt_n;
static const char *keep(const char *s)
{
  int len = strlen(s) + 1;
  if (txt_n + len > (int)sizeof txt) return "";
  char *d = &txt[txt_n];
  memcpy(d, s, len);
  txt_n += len;
  return d;
}

static char *cat_str(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }

static void sweep_on(void)  { sweep_mode |= SWEEP_ENABLE; }
static void sweep_off(void) { sweep_mode &= ~SWEEP_ENABLE; }

//------------------------------------------------------------------------------
// Signal Check
//------------------------------------------------------------------------------
static const uint32_t sc_spans[] = {50000, 200000, 1000000, 5000000, 20000000};
#define SC_SPANS (sizeof sc_spans / sizeof sc_spans[0])
static freq_t sc_target = 433920000;
static uint8_t sc_span = 2;
static bool sc_valid;                // a full sweep since the settings changed
static int16_t sc_peak;              // index of the strongest point
static float sc_level, sc_floor;

static void sc_apply(void)
{
  if (setting.mode != M_LOW)
    set_mode(M_LOW);
  set_sweep_frequency(ST_CENTER, sc_target);
  set_sweep_frequency(ST_SPAN, sc_spans[sc_span]);
  set_sweep_frequency(ST_CENTER, sc_target);
  sc_valid = false;
  sweep_on();
}

static void sc_analyze(void)
{
  int n = sweep_points;
  if (n < 2) return;
  int best = 0;
  float sum = 0;
  for (int i = 0; i < n; i++) {
    if (actual_t[i] > actual_t[best]) best = i;
    sum += actual_t[i];
  }
  // noise floor: the mean of the points below the mean
  float mean = sum / n, low = 0;
  int nl = 0;
  for (int i = 0; i < n; i++)
    if (actual_t[i] <= mean) { low += actual_t[i]; nl++; }
  sc_floor = nl ? low / nl : mean;
  sc_peak = best;
  sc_level = actual_t[best];
  sc_valid = true;
}

// "4.6 uW" from dBm
static char *fmt_power(char *p, float dbm)
{
  static const char *const unit[] = {"W", "mW", "uW", "nW", "pW", "fW"};
  float w = powf(10.0f, dbm / 10.0f) / 1000.0f;   // watts
  int u = 0;
  while (w < 1.0f && u < 5) { w *= 1000.0f; u++; }
  p = ez_fmt_fixed(p, w, w < 10 ? 2 : w < 100 ? 1 : 0);
  *p++ = ' ';
  return strcpy(p, unit[u]) + strlen(unit[u]);
}

// "S9+50", HF S9 = -73 dBm, above 30 MHz S9 = -93 dBm
static char *fmt_smeter(char *p, float dbm, freq_t f)
{
  float s9 = f < 30000000 ? -73.0f : -93.0f;
  *p++ = 'S';
  if (dbm >= s9) {
    *p++ = '9';
    int over = (int)(dbm - s9 + 0.5f);
    if (over >= 1) { *p++ = '+'; p = ez_fmt_uint(p, over); }
    *p = 0;
    return p;
  }
  int s = 9 - (int)((s9 - dbm) / 6.0f + 0.999f);
  if (s < 0) s = 0;
  return ez_fmt_uint(p, s);
}

static void model_signal(void)
{
  char b[48], *e;
  M.screen = EZ_SCR_SIGNAL;
  M.title = "SIGNAL CHECK";
  M.big_label = "LEVEL AT PEAK";
  M.big_unit = "dBm";
  if (actual_rbw_x10) {
    e = cat_str(b, "RBW ");
    e = ez_fmt_freq(e, (freq_t)actual_rbw_x10 * 100, 1);
    M.chip[0] = keep(b);
  }
  M.keys[0] = EZ_KEY_LEFT; M.keys[1] = "FREQ"; M.keys[2] = EZ_KEY_RIGHT; M.keys[3] = "SPAN"; M.keys[4] = "MENU";
  M.main_key = 1;
  // rows
  ez_fmt_freq(b, sc_target, 4);
  M.rows[0] = (ez_item_t){"TARGET", keep(b), 0, 0};
  ez_fmt_freq(b, sc_spans[sc_span], 0);
  M.rows[3] = (ez_item_t){"SPAN  (PRESS JOG)", keep(b), 0, 0};
  M.n_rows = 4;
  if (!sc_valid) {
    M.verdict = "MEASURING";
    M.rows[1] = (ez_item_t){"PEAK AT", NULL, 0, 0};
    M.rows[2] = (ez_item_t){"OFFSET", NULL, 0, 0};
    return;
  }
  freq_t fp = getFrequency(sc_peak);
  float snr = sc_level - sc_floor;
  ez_fmt_fixed(b, sc_level, 1);
  M.big = keep(b);
  if (snr < 6.0f) {
    M.verdict = "NO SIGNAL"; M.verdict_warn = 1; M.rating = 0;
  } else {
    M.verdict_good = 1;
    M.rating = sc_level >= -30 ? 5 : sc_level >= -50 ? 4 : sc_level >= -70 ? 3 : sc_level >= -90 ? 2 : 1;
    static const char *const word[] = {"", "VERY WEAK", "WEAK", "MEDIUM", "GOOD", "STRONG"};
    M.verdict = word[M.rating];
  }
  e = fmt_smeter(b, sc_level, fp);
  e = cat_str(e, "  " EZ_MINUS "  ");
  fmt_power(e, sc_level);
  M.sub = keep(b);
  if (snr >= 6.0f) {
    ez_fmt_freq(b, fp, 4);
    M.rows[1] = (ez_item_t){"PEAK AT", keep(b), 0, 0};
    int64_t off = (int64_t)fp - (int64_t)sc_target;
    e = b;
    *e++ = off < 0 ? '-' : '+';
    ez_fmt_freq(e, (freq_t)(off < 0 ? -off : off), 1);
    M.rows[2] = (ez_item_t){"OFFSET", keep(b), 0, 0};
  } else {
    M.rows[1] = (ez_item_t){"PEAK AT", "-", 0, 0};
    M.rows[2] = (ez_item_t){"OFFSET", "-", 0, 0};
  }
  // chart
  M.trace = actual_t;
  M.n_trace = sweep_points;
  M.f_start = getFrequency(0);
  M.f_stop = getFrequency(sweep_points - 1);
  M.target = sc_target;
  M.marker = snr >= 6.0f ? sc_peak : -1;
  float ref = ceilf((sc_level + 10.0f) / 10.0f) * 10.0f;
  M.ref = ref < -20 ? -20 : ref;
  M.range = 100;
  if (sc_level > -10.0f)
    M.banner = "Very strong signal: put an attenuator before the RF input";
}

static void sc_step(int dir)
{
  freq_t step = sc_spans[sc_span] / 10;
  if (dir < 0 && sc_target <= step) return;
  sc_target = dir > 0 ? sc_target + step : sc_target - step;
  if (sc_target > maxFreq) sc_target = maxFreq;
  sc_apply();
}

//------------------------------------------------------------------------------
// Keypad
//------------------------------------------------------------------------------
static uint8_t kp_sel, kp_return;
static char kp_text[16];

// "433.92" and a unit to Hz, without floats; 0 if it does not parse
static freq_t kp_parse(const char *s, freq_t unit)
{
  freq_t v = 0, frac_unit = unit;
  bool dot = false, digits = false;
  for (; *s; s++) {
    if (*s == '.') { if (dot) return 0; dot = true; continue; }
    if (*s < '0' || *s > '9') return 0;
    digits = true;
    if (!dot) v = v * 10 + (freq_t)(*s - '0') * unit;
    else if (frac_unit >= 10) { frac_unit /= 10; v += (freq_t)(*s - '0') * frac_unit; }
    if (v > 100000000000ULL) return 0;          // nonsense, and no overflow further on
  }
  return digits ? v : 0;
}

static void kp_open(void)
{
  kp_return = ez_screen;
  kp_text[0] = 0;
  kp_sel = 11;                 // MHz
  ez_screen = EZ_SCR_KEYPAD;
}

static void kp_key(int k)
{
  int n = strlen(kp_text);
  if (k <= EZ_KP_9 || k == EZ_KP_DOT) {
    if (n < (int)sizeof kp_text - 1) { kp_text[n] = k == EZ_KP_DOT ? '.' : '0' + k; kp_text[n + 1] = 0; }
    return;
  }
  if (k == EZ_KP_BACK) { if (n) kp_text[n - 1] = 0; return; }
  if (k == EZ_KP_CANCEL) { ez_screen = kp_return; return; }
  freq_t unit = k == EZ_KP_GHZ ? 1000000000u : k == EZ_KP_MHZ ? 1000000u : 1000u;
  freq_t f = kp_parse(kp_text, unit);
  ez_screen = kp_return;
  if (f && kp_return == EZ_SCR_SIGNAL) {
    if (f < minFreq) f = minFreq;                 // the limits of the current mode
    if (f > maxFreq) f = maxFreq;
    sc_target = f;
    sc_apply();
  }
}

static void model_keypad(void)
{
  M.screen = EZ_SCR_KEYPAD;
  M.title = "FREQUENCY";
  M.kp_value = kp_text;
  M.kp_sel = kp_sel;
}

//------------------------------------------------------------------------------
// Main menu and Settings
//------------------------------------------------------------------------------
enum { MENU_SIGNAL, MENU_SCAN, MENU_TX, MENU_GEN, MENU_FILTER, MENU_SETTINGS, MENU_COUNT };
static const char *const menu_label[MENU_COUNT] = {
  "Signal Check", "Band Scan", "Transmitter Check", "Signal Generator", "Filter Test", "Settings" };
static const char *const menu_note[MENU_COUNT] = {
  "How strong is a signal, and is it on the right frequency? Pick a frequency, read the level.",
  "The strongest signals in a band, in a list. Coming in a later version.",
  "A transmitter's power and harmonics, through an attenuator. Coming in a later version.",
  "A test signal from the OUT port. Coming in a later version.",
  "The response of a filter, from OUT through the filter to RF. Coming in a later version.",
  "Theme, touch calibration, firmware update.",
};
static uint8_t soon_title;

static void model_menu(void)
{
  M.screen = EZ_SCR_MENU;
  M.title = "MAIN MENU";
  for (int i = 0; i < MENU_COUNT; i++) {
    M.items[i].label = menu_label[i];
    M.items[i].value = i == MENU_SIGNAL ? NULL : (i >= MENU_SCAN && i <= MENU_FILTER) ? "soon" : NULL;
  }
  if (sc_target) {
    char b[24];
    ez_fmt_freq(b, sc_target, 3);
    M.items[MENU_SIGNAL].value = keep(b);
  }
  M.n_items = MENU_COUNT;
  M.sel = menu_sel;
  M.note = menu_note[menu_sel];
  M.keys[0] = "UP"; M.keys[1] = "DOWN"; M.keys[2] = "OPEN"; M.main_key = 2;
}

enum { SET_THEME, SET_TOUCH_CAL, SET_TOUCH_TEST, SET_DFU, SET_ABOUT, SET_COUNT };

static void model_settings(void)
{
  M.screen = EZ_SCR_LIST;
  M.title = "SETTINGS";
  M.items[SET_THEME]      = (ez_item_t){"Theme", ez_themes[ez_theme].name, 0, 0};
  M.items[SET_TOUCH_CAL]  = (ez_item_t){"Touch calibration", NULL, 0, 0};
  M.items[SET_TOUCH_TEST] = (ez_item_t){"Touch test", NULL, 0, 0};
  M.items[SET_DFU]        = (ez_item_t){"Firmware update (DFU)", dfu_armed ? "press again" : NULL, 0, dfu_armed};
  M.items[SET_ABOUT]      = (ez_item_t){"EasySA " EZ_VERSION, VERSION, 0, 0};
  M.n_items = SET_COUNT;
  M.sel = list_sel;
  M.keys[0] = "UP"; M.keys[1] = "DOWN"; M.keys[2] = "CHANGE"; M.keys[3] = "BACK"; M.main_key = 2;
}

static void model_soon(void)
{
  M.screen = EZ_SCR_SOON;
  M.title = menu_label[soon_title];
  M.keys[0] = "MENU"; M.main_key = 0;
}

//------------------------------------------------------------------------------
// Navigation
//------------------------------------------------------------------------------
static void go(uint8_t screen)
{
  ez_screen = screen;
  dfu_armed = 0;
  if (screen == EZ_SCR_SIGNAL) sc_apply();
  else if (screen != EZ_SCR_KEYPAD) sweep_off();      // nothing to measure on the other screens yet
  ez_dirty = true;
}

static void menu_open(int i)
{
  if (i == MENU_SIGNAL) go(EZ_SCR_SIGNAL);
  else if (i == MENU_SETTINGS) { list_sel = 0; go(EZ_SCR_LIST); }
  else { soon_title = i; go(EZ_SCR_SOON); }
}

static void settings_change(int i)
{
  switch (i) {
  case SET_THEME:      ez_theme = (ez_theme + 1) % EZ_THEME_COUNT; break;
  case SET_TOUCH_CAL:  touch_cal_exec(); break;
  case SET_TOUCH_TEST: touch_draw_test(); break;
  case SET_DFU:
    if (dfu_armed) enter_dfu();
    dfu_armed = 1;
    break;
  }
  ez_dirty = true;
}

// Jog: up / down move, a press is the main action, a long press goes back
static void on_jog_move(int dir)
{
  switch (ez_screen) {
  case EZ_SCR_MENU:   menu_sel = (menu_sel + MENU_COUNT + dir) % MENU_COUNT; break;
  case EZ_SCR_LIST:   list_sel = (list_sel + SET_COUNT + dir) % SET_COUNT; dfu_armed = 0; break;
  case EZ_SCR_SIGNAL: sc_step(dir); break;
  case EZ_SCR_KEYPAD: kp_sel = (kp_sel + 16 + dir) % 16; break;
  }
  ez_dirty = true;
}

static void on_jog_press(void)
{
  switch (ez_screen) {
  case EZ_SCR_MENU:   menu_open(menu_sel); break;
  case EZ_SCR_LIST:   settings_change(list_sel); break;
  case EZ_SCR_SIGNAL: sc_span = (sc_span + 1) % SC_SPANS; sc_apply(); break;
  case EZ_SCR_KEYPAD: kp_key(ez_kp_order[kp_sel]); break;
  case EZ_SCR_SOON:   go(EZ_SCR_MENU); break;
  }
  ez_dirty = true;
}

static void on_jog_long(void)
{
  if (ez_screen == EZ_SCR_KEYPAD) ez_screen = kp_return;
  else go(EZ_SCR_MENU);
  ez_dirty = true;
}

static void on_key(int k)
{
  switch (ez_screen) {
  case EZ_SCR_MENU:
    if (k == 0) on_jog_move(-1);
    else if (k == 1) on_jog_move(1);
    else if (k == 2) menu_open(menu_sel);
    break;
  case EZ_SCR_LIST:
    if (k == 0) on_jog_move(-1);
    else if (k == 1) on_jog_move(1);
    else if (k == 2) settings_change(list_sel);
    else if (k == 3) go(EZ_SCR_MENU);
    break;
  case EZ_SCR_SIGNAL:
    if (k == 0) sc_step(-1);
    else if (k == 1) kp_open();
    else if (k == 2) sc_step(1);
    else if (k == 3) { sc_span = (sc_span + 1) % SC_SPANS; sc_apply(); }
    else if (k == 4) go(EZ_SCR_MENU);
    break;
  case EZ_SCR_SOON:
    go(EZ_SCR_MENU);
    break;
  }
  ez_dirty = true;
}

static void on_touch(int x, int y)
{
  if (ez_screen == EZ_SCR_KEYPAD) {
    int i = ez_keypad_at(x, y);
    if (i >= 0) { kp_sel = i; kp_key(ez_kp_order[i]); }
    ez_dirty = true;
    return;
  }
  if (y >= EZ_KEYS_Y) {
    int k = ez_key_at(&M, x);
    if (k >= 0) on_key(k);
    return;
  }
  // rows of the lists: same geometry as ez_screens.c
  if (ez_screen == EZ_SCR_MENU && x < 300 && y >= EZ_STATUS_H) {
    int rh = (EZ_KEYS_Y - EZ_STATUS_H) / MENU_COUNT; if (rh > 44) rh = 44;
    int i = (y - EZ_STATUS_H) / rh;
    if (i < MENU_COUNT) { if (i == menu_sel) menu_open(i); else menu_sel = i; }
  } else if (ez_screen == EZ_SCR_LIST && y >= EZ_STATUS_H) {
    int rh = (EZ_KEYS_Y - EZ_STATUS_H) / SET_COUNT; if (rh > 34) rh = 34;
    int i = (y - EZ_STATUS_H) / rh;
    if (i < SET_COUNT) { if (i == list_sel) settings_change(i); else { list_sel = i; dfu_armed = 0; } }
  } else if (ez_screen == EZ_SCR_SIGNAL && y >= EZ_STATUS_H && y < EZ_STATUS_H + 142 && x < 250) {
    kp_open();                                    // tap the readout to type a frequency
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

static void flush(int y, int h, const uint16_t *buf)
{
  (void)buf;                                      // it is spi_buffer
  ili9341_bulk(0, y, DT_DW, h);
}

static void ez_redraw(void)
{
  memset(&M, 0, sizeof M);
  txt_n = 0;
  M.theme = ez_theme;
  M.battery = battery_percent();
  M.marker = -1;
  M.limit = NAN;
  M.span_lo = M.span_hi = -1;
  M.main_key = -1;
  switch (ez_screen) {
  case EZ_SCR_MENU:   model_menu(); break;
  case EZ_SCR_LIST:   model_settings(); break;
  case EZ_SCR_SIGNAL: model_signal(); break;
  case EZ_SCR_KEYPAD: model_keypad(); break;
  default:            model_soon(); break;
  }
  ez_build(&M);
  if (dt_gfx_overflow())                          // part of the screen is missing
    shell_printf("EasySA: screen %d too big for the display list\r\n", ez_screen);
  dt_gfx_render(0, DT_H, spi_buffer, SPI_BUFFER_SIZE, flush);
}

void ui_init(void)
{
  extStart(&EXTD1, &extcfg);
  touch_init();
  uint32_t size;
  void *mem = plot_borrow_memory(&size);       // the classic graph's buffers: it never draws in EasySA
  if (!dt_gfx_set_memory(mem, size)) {          // a build error: say so instead of a black screen
    ili9341_set_foreground(LCD_FG_COLOR);
    ili9341_set_background(LCD_BG_COLOR);
    ili9341_clear_screen();
    ili9341_drawstring_7x13("EasySA: display list memory too small (DT_MAX_PRIMS / DT_MAX_POINTS)", 5, 5);
  }
  // The last session may have ended in an output mode: the generator must not stay on
  // behind the main menu
  if (MODE_OUTPUT(setting.mode))
    set_mode(M_LOW);
  sweep_off();
  ez_dirty = true;
}

void ui_process(void)
{
  // a finished sweep: new numbers for the screen
  if (completed && (sweep_mode & SWEEP_ENABLE) && ez_screen == EZ_SCR_SIGNAL) {
    sc_analyze();
    ez_dirty = true;
  }
#ifdef __UI_OFF__
  bool wake = false;
#endif
  static uint16_t previous_button_state = 0;
  int button_state = READ_PORT() & BUTTON_MASK;
  if ((operation_requested&OP_LEVER) || previous_button_state != button_state) {
#ifdef __UI_OFF__
    if (ui_off)
      wake = btn_check() != 0;
    else
#endif
    {
      int status = btn_check();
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
      if (status != EVT_TOUCH_NONE) {
        touch_wait_release();
        wake = true;
      }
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
