/*
 * EasySA: touch calibration from several points.
 *
 * The firmware keeps the touch calibration as four raw values (config.touch_cal):
 * the raw x and y of two points, CALIBRATION_OFFSET pixels in from the upper left
 * and the lower right corner, and maps every touch linearly between them, each axis
 * on its own (touch_position). That format stays, so the flash config stays valid.
 *
 * With more points than two, each axis gets a least squares line raw -> pixel, and
 * the four values are where that line puts the two reference points. Touches that
 * miss a little average out; one that misses a lot shows in the largest error.
 *
 * Pure C, no firmware headers: tests in tools/sim/ez_touchcal_test.c.
 * GPL v3 or later.
 */
#include <math.h>
#include "ez_touchcal.h"

// Least squares line target = a * raw + b; 0 if the raws do not spread
static int fit_line(int n, const int16_t *raw, const int16_t *target, int stride, float *a, float *b)
{
  float mr = 0, mt = 0;
  for (int i = 0; i < n; i++) { mr += raw[i * stride]; mt += target[i * stride]; }
  mr /= n; mt /= n;
  float sxx = 0, sxy = 0;
  for (int i = 0; i < n; i++) {
    float dr = raw[i * stride] - mr;
    sxx += dr * dr;
    sxy += dr * (target[i * stride] - mt);
  }
  if (sxx < 1.0f || sxy == 0.0f) return 0;
  *a = sxy / sxx;
  *b = mt - *a * mr;
  return 1;
}

float ez_touchcal_fit(int n, const int16_t raw[][2], const int16_t target[][2],
                      int w, int h, int offset, int16_t cal[4])
{
  float ax, bx, ay, by;
  if (n < 2) return -1;
  if (!fit_line(n, &raw[0][0], &target[0][0], 2, &ax, &bx)) return -1;
  if (!fit_line(n, &raw[0][1], &target[0][1], 2, &ay, &by)) return -1;
  // the raw values that land on the two reference points
  float c0 = (offset - bx) / ax, c2 = (w - 1 - offset - bx) / ax;
  float c1 = (offset - by) / ay, c3 = (h - 1 - offset - by) / ay;
  // a 12 bit ADC: anything far outside it, or two points too close, is no calibration
  float lim = 8000;
  if (fabsf(c0) > lim || fabsf(c1) > lim || fabsf(c2) > lim || fabsf(c3) > lim) return -1;
  if (fabsf(c2 - c0) < 200 || fabsf(c3 - c1) < 200) return -1;
  // the largest distance between a touch, mapped with the result, and its mark
  float worst = 0;
  for (int i = 0; i < n; i++) {
    float ex = ax * raw[i][0] + bx - target[i][0];
    float ey = ay * raw[i][1] + by - target[i][1];
    float e = sqrtf(ex * ex + ey * ey);
    if (e > worst) worst = e;
  }
  cal[0] = (int16_t)lroundf(c0);
  cal[1] = (int16_t)lroundf(c1);
  cal[2] = (int16_t)lroundf(c2);
  cal[3] = (int16_t)lroundf(c3);
  return worst;
}
