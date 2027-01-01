/*
 * EasySA Lite waterfall unit tests
 * Run:
 *   gcc -O1 -Wall -Wextra -Werror -Iez/lite -o tools/sim/build-lite/ezl_wf_test \
 *       tools/sim/ezl_wf_test.c ez/lite/ezl_wf.c -lm && ./tools/sim/build-lite/ezl_wf_test
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ezl_wf.h"

/* PC test stub for ezl_native: keep host byte order */
uint16_t ezl_native(ezl_color_t c)
{
	return c;
}

static int fails;

static void check(int cond, const char *name)
{
	if (!cond) {
		printf("FAIL: %s\n", name);
		fails++;
	} else {
		printf("PASS: %s\n", name);
	}
}

static int rgb_r(ezl_color_t c) { return ((c >> 11) & 31) * 255 / 31; }
static int rgb_g(ezl_color_t c) { return ((c >> 5) & 63) * 255 / 63; }
static int rgb_b(ezl_color_t c) { return (c & 31) * 255 / 31; }

static void test_color(void)
{
	ezl_color_t c_under = ezl_wf_color(-1200, -1100);
	ezl_color_t c_lo = ezl_wf_color(-1100, -1100);
	ezl_color_t c_mid = ezl_wf_color(-750, -1100);
	ezl_color_t c_hi = ezl_wf_color(-400, -1100);
	ezl_color_t c_over = ezl_wf_color(-200, -1100);

	/* Under/at floor is blue, mid is green, at/over top is red */
	check(c_under == c_lo, "color: clamp below floor");
	check(rgb_r(c_lo) == 0 && rgb_g(c_lo) == 0 && rgb_b(c_lo) >= 240, "color: floor is blue");
	check(rgb_r(c_mid) == 0 && rgb_g(c_mid) >= 240 && rgb_b(c_mid) == 0, "color: mid is green");
	check(rgb_r(c_hi) >= 240 && rgb_g(c_hi) == 0 && rgb_b(c_hi) == 0, "color: top is red");
	check(c_over == c_hi, "color: clamp above top");

	/* Check blue decreases and green increases monotonically from low to mid */
	ezl_color_t q1 = ezl_wf_color(-925, -1100);
	check(rgb_b(c_lo) >= rgb_b(q1) && rgb_b(q1) >= rgb_b(c_mid), "color: blue monotonic down");
	check(rgb_g(c_lo) <= rgb_g(q1) && rgb_g(q1) <= rgb_g(c_mid), "color: green monotonic up");
}

static void test_row(void)
{
	float tr[290];
	for (int i = 0; i < 290; i++) {
		tr[i] = -110.0f;
	}
	/* Place one narrow peak inside a downsampled bin */
	tr[145] = -40.0f;
	uint16_t out[312];

	check(ezl_wf_row(NULL, 10, tr, 290, -110.0f) == 0, "row: NULL guard");
	check(ezl_wf_row(out, 0, tr, 290, -110.0f) == 0, "row: w<=0 guard");
	check(ezl_wf_row(out, 10, tr, 0, -110.0f) == 0, "row: n<=0 guard");

	int written = ezl_wf_row(out, 10, tr, 290, -110.0f);
	check(written == 10, "row: downsample return count");
	check(rgb_r(out[5]) >= 240 && rgb_b(out[5]) == 0, "row: preserve narrow peak");
	check(rgb_b(out[0]) >= 240 && rgb_r(out[0]) == 0, "row: noise bin is blue");

	/* Verify endpoints and NaN safety on upsampling */
	tr[0] = -40.0f;
	tr[289] = NAN;
	written = ezl_wf_row(out, EZL_WF_W, tr, 290, -110.0f);
	check(written == EZL_WF_W, "row: upsample return count");
	check(rgb_r(out[0]) >= 240 && rgb_b(out[0]) == 0, "row: first column peak");
	check(rgb_b(out[EZL_WF_W - 1]) >= 240 && rgb_r(out[EZL_WF_W - 1]) == 0,
	      "row: NaN falls back to blue");
}

static void test_bar(void)
{
	uint16_t bar[EZL_WF_BAR_W * EZL_WF_BAR_H];

	check(ezl_wf_bar(NULL, EZL_WF_BAR_W, EZL_WF_BAR_H, -110.0f) == 0, "bar: NULL guard");
	check(ezl_wf_bar(bar, 0, EZL_WF_BAR_H, -110.0f) == 0, "bar: w<=0 guard");
	check(ezl_wf_bar(bar, EZL_WF_BAR_W, 0, -110.0f) == 0, "bar: h<=0 guard");

	int n = ezl_wf_bar(bar, EZL_WF_BAR_W, EZL_WF_BAR_H, -110.0f);
	check(n == EZL_WF_BAR_W * EZL_WF_BAR_H, "bar: 80x8 pixel count");
	check(rgb_b(bar[0]) >= 240 && rgb_r(bar[0]) == 0, "bar: left end is blue");
	check(rgb_r(bar[EZL_WF_BAR_W - 1]) >= 240 && rgb_b(bar[EZL_WF_BAR_W - 1]) == 0,
	      "bar: right end is red");

	int mid_g = rgb_g(bar[EZL_WF_BAR_W / 2]);
	check(mid_g >= 240, "bar: center is green");

	int rows_match = 1;
	for (int y = 1; y < EZL_WF_BAR_H; y++) {
		if (memcmp(&bar[0], &bar[y * EZL_WF_BAR_W], EZL_WF_BAR_W * sizeof(uint16_t)) != 0) {
			rows_match = 0;
			break;
		}
	}
	check(rows_match, "bar: all rows match");
}

static void test_chunk_and_floor(void)
{
	/* ILI9341: 312px * 3B = 936B/row -> max 4 rows in 4096B buffer */
	int rows = ezl_wf_chunk_rows(EZL_WF_W, 4096, EZL_WF_READ_BPP);
	check(rows == 4, "chunk: 312px, 4096B, 3B/px -> 4 rows");
	check(rows * EZL_WF_W * EZL_WF_READ_BPP <= 4096, "chunk: within buffer limit");
	check((rows + 1) * EZL_WF_W * EZL_WF_READ_BPP > 4096, "chunk: max safe row count");
	check(ezl_wf_chunk_rows(EZL_WF_W, 500, EZL_WF_READ_BPP) == 0, "chunk: buffer too small -> 0");
	check(ezl_wf_chunk_rows(0, 4096, 3) == 0, "chunk: invalid width -> 0");

	check(ezl_wf_floor(-102.0f) == -110.0f, "floor: -102 -> -110");
	check(ezl_wf_floor(-98.0f) == -100.0f, "floor: -98 -> -100");
	check(ezl_wf_floor(NAN) == -110.0f, "floor: NaN -> -110");
}

static uint16_t fake_fb[EZL_H][EZL_W];

static void fb_scroll_step(const uint16_t *new_row)
{
	int rows = ezl_wf_chunk_rows(EZL_WF_W, 4096, EZL_WF_READ_BPP);
	uint16_t tmp[4 * EZL_WF_W];

	for (int y = EZL_WF_BOT - 1; y > EZL_WF_Y;) {
		int n = y - EZL_WF_Y < rows ? y - EZL_WF_Y : rows;
		for (int r = 0; r < n; r++) {
			memcpy(&tmp[r * EZL_WF_W], &fake_fb[y - n + r][EZL_WF_X],
			       EZL_WF_W * sizeof(uint16_t));
		}
		for (int r = 0; r < n; r++) {
			memcpy(&fake_fb[y - n + 1 + r][EZL_WF_X], &tmp[r * EZL_WF_W],
			       EZL_WF_W * sizeof(uint16_t));
		}
		y -= n;
	}
	memcpy(&fake_fb[EZL_WF_Y][EZL_WF_X], new_row, EZL_WF_W * sizeof(uint16_t));
}

static void test_fake_fb_scroll(void)
{
	/* Fill border pixels with sentinel pattern */
	for (int y = 0; y < EZL_H; y++) {
		for (int x = 0; x < EZL_W; x++) {
			fake_fb[y][x] = 0xA55A;
		}
	}
	for (int y = EZL_WF_Y; y < EZL_WF_BOT; y++) {
		for (int x = EZL_WF_X; x < EZL_WF_X + EZL_WF_W; x++) {
			fake_fb[y][x] = 0x0000;
		}
	}

	uint16_t row[EZL_WF_W];
	for (int step = 1; step <= 75; step++) {
		for (int x = 0; x < EZL_WF_W; x++) {
			row[x] = (uint16_t)(step * 100 + (x & 31));
		}
		fb_scroll_step(row);
	}

	/* After 75 scrolls: top row (y=128) is step 75, bottom (y=199) is step 4 */
	int order_ok = 1;
	for (int r = 0; r < EZL_WF_H; r++) {
		uint16_t expected_step = (uint16_t)(75 - r);
		if (fake_fb[EZL_WF_Y + r][EZL_WF_X + 7] != (uint16_t)(expected_step * 100 + 7)) {
			order_ok = 0;
			break;
		}
	}
	check(order_ok, "scroll: row order accurate after 75 chunked scrolls");

	/* Verify outside borders (y=127, y=200, x=3, x=316) remain untouched */
	int guard_ok = 1;
	for (int x = 0; x < EZL_W; x++) {
		if (fake_fb[EZL_WF_Y - 1][x] != 0xA55A || fake_fb[EZL_WF_BOT][x] != 0xA55A) {
			guard_ok = 0;
		}
	}
	for (int y = EZL_WF_Y; y < EZL_WF_BOT; y++) {
		if (fake_fb[y][EZL_WF_X - 1] != 0xA55A || fake_fb[y][EZL_WF_X + EZL_WF_W] != 0xA55A) {
			guard_ok = 0;
		}
	}
	check(guard_ok, "scroll: borders untouched");
}

int main(void)
{
	test_color();
	test_row();
	test_bar();
	test_chunk_and_floor();
	test_fake_fb_scroll();
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
