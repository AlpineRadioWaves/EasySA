/*
 * EasySA: touch calibration from several points, see ez_touchcal.c
 * GPL v3 or later.
 */
#pragma once
#include <stdint.h>

// n touches: raw[i] the raw ADC x / y, target[i] the pixel of its mark (before a
// flip of the screen). Writes the firmware's four calibration values to cal.
// Returns the largest error in pixels of a touch after the calibration, or -1 if
// the touches cannot make a calibration (cal is then not touched).
float ez_touchcal_fit(int n, const int16_t raw[][2], const int16_t target[][2],
                      int w, int h, int offset, int16_t cal[4]);
