/*
 * EasySA Lite: Band Scan waterfall color mapping and row/bar generation.
 * Uses 0.1 dB integer arithmetic for STM32F072 (Cortex-M0 without FPU).
 * GPL v3 or later, same as the tinySA firmware.
 */
#include <math.h>
#include <stddef.h>
#include "ezl_wf.h"

static int wf_clamp(int v, int lo, int hi)
{
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

/* Apply the same nonlinear gamma curve as Ultra EasySA (ez_screens.c) */
static int wf_gamma(int v)
{
	int out;

	if (v < 64) out = v * 2;
	else if (v < 128) out = 128 + (v - 64);
	else if (v < 192) out = 192 + (v - 128) / 2;
	else out = 225 + (v - 192) / 4;

	return out > 255 ? 255 : out;
}

static int db_to_x10(float db)
{
	if (isnan(db)) return -1500;
	if (db > 1000.0f) return 10000;
	if (db < -1000.0f) return -10000;
	return db >= 0.0f ? (int)(db * 10.0f + 0.5f) : (int)(db * 10.0f - 0.5f);
}

/* Convert dBm (x10) to RGB565: blue (weak) -> green -> yellow -> red (strong) */
ezl_color_t ezl_wf_color(int db_x10, int lo_x10)
{
	int diff = db_x10 - lo_x10;
	int ratio = wf_clamp((diff * 510) / EZL_WF_RANGE_X10, 0, 510);
	int b = wf_clamp(255 - ratio, 0, 255);
	int r = wf_clamp(ratio - 255, 0, 255);
	int g = 255 - b - r;

	return EZL_RGB(wf_gamma(r), wf_gamma(g), wf_gamma(b));
}

/* Generate one waterfall row by taking the max value per pixel column */
int ezl_wf_row(uint16_t *out, int w, const float *trace, int n, float lo)
{
	if (!out || !trace || w <= 0 || n <= 0) return 0;
	int lo_x10 = db_to_x10(isnan(lo) ? EZL_WF_DEF_FLOOR : lo);

	for (int x = 0; x < w; x++) {
		int i0 = (int)((int32_t)x * n / w);
		int i1 = (int)((int32_t)(x + 1) * n / w);
		if (i1 <= i0) i1 = i0 + 1;
		if (i1 > n) i1 = n;

		float best = 0.0f;
		int found = 0;
		for (int i = i0; i < i1; i++) {
			float v = trace[i];
			if (!isnan(v) && (!found || v > best)) {
				best = v;
				found = 1;
			}
		}
		int db_x10 = found ? db_to_x10(best) : lo_x10;
		out[x] = ezl_native(ezl_wf_color(db_x10, lo_x10));
	}
	return w;
}

/* Generate a w x h color scale bar for the waterfall header */
int ezl_wf_bar(uint16_t *out, int w, int h, float lo)
{
	if (!out || w <= 0 || h <= 0) return 0;
	int lo_x10 = db_to_x10(isnan(lo) ? EZL_WF_DEF_FLOOR : lo);
	int denom = w > 1 ? w - 1 : 1;

	for (int x = 0; x < w; x++) {
		int db_x10 = lo_x10 + (int)((int32_t)x * EZL_WF_RANGE_X10 / denom);
		uint16_t px = ezl_native(ezl_wf_color(db_x10, lo_x10));
		for (int y = 0; y < h; y++) {
			out[y * w + x] = px;
		}
	}
	return w * h;
}

/* Return max safe rows per read from buffer size and bytes per pixel */
int ezl_wf_chunk_rows(int width, int buf_bytes, int bpp)
{
	if (width <= 0 || buf_bytes <= 0 || bpp <= 0) return 0;
	int row_bytes = width * bpp;
	if (row_bytes > buf_bytes) return 0;
	return buf_bytes / row_bytes;
}

/* Compute 10 dB-step waterfall floor dBm from the noise floor */
float ezl_wf_floor(float noise_db)
{
	if (isnan(noise_db)) return EZL_WF_DEF_FLOOR;
	return floorf((noise_db - 2.0f) / 10.0f) * 10.0f;
}
