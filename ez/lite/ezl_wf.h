/*
 * EasySA Lite (tinySA Basic, 320 x 240): Band Scan waterfall shared module.
 * Handles color mapping, row/bar generation, and LCD read chunk calculation.
 * GPL v3 or later, same as the tinySA firmware.
 */
#pragma once
#include "ezl_gfx.h"

/* Layout and scale constants (Band Scan lower area y=114..199) */
#define EZL_WF_X			4
#define EZL_WF_W			(EZL_W - 8)
#define EZL_WF_HEAD_Y		114
#define EZL_WF_HEAD_H		14
#define EZL_WF_Y			128
#define EZL_WF_BOT			200
#define EZL_WF_H			(EZL_WF_BOT - EZL_WF_Y)

#define EZL_WF_BAR_X		186
#define EZL_WF_BAR_Y		117
#define EZL_WF_BAR_W		80
#define EZL_WF_BAR_H		8

#define EZL_WF_RANGE_DB		70
#define EZL_WF_RANGE_X10	(EZL_WF_RANGE_DB * 10)
#define EZL_WF_DEF_FLOOR	(-110.0f)

/* ILI9341 read_memory() receives RGB888 (3 bytes/px) via DMA before conversion */
#define EZL_WF_READ_BPP		3

ezl_color_t ezl_wf_color(int db_x10, int lo_x10);
int ezl_wf_row(uint16_t *out, int w, const float *trace, int n, float lo);
int ezl_wf_bar(uint16_t *out, int w, int h, float lo);
int ezl_wf_chunk_rows(int width, int buf_bytes, int bpp);
float ezl_wf_floor(float noise_db);
