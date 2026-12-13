/*
 * Tests for ez_touchcal_fit: the result, put through the firmware's own mapping
 * (a copy of touch_position from ez_ui.c), must land on the marks.
 *
 *   gcc -O1 -Wall -I../../ez -o ez_touchcal_test ez_touchcal_test.c ../../ez/ez_touchcal.c -lm && ./ez_touchcal_test
 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "ez_touchcal.h"

#define W 480
#define H 320
#define C 16                       // CALIBRATION_OFFSET

// touch_position() of the firmware
static void position(const int16_t cal[4], int rx, int ry, int flip, int *x, int *y)
{
  int tx = ((W-1-C)*(rx - cal[0]) + C * (cal[2] - rx)) / (cal[2] - cal[0]);
  if (tx<0) tx = 0; else if (tx>=W) tx = W-1;
  int ty = ((H-1-C)*(ry - cal[1]) + C * (cal[3] - ry)) / (cal[3] - cal[1]);
  if (ty<0) ty = 0; else if (ty>=H) ty = H-1;
  if (flip) { tx = W-1-tx; ty = H-1-ty; }
  *x = tx; *y = ty;
}

static const int16_t marks[5][2] = {{C, C}, {W-1-C, C}, {W-1-C, H-1-C}, {C, H-1-C}, {W/2, H/2}};
static int fails;

// A panel: raw = gain * pixel + offset (+ noise), as seen without flip
static void run(const char *name, float gx, float ox, float gy, float oy, int flip, float noise, int outlier,
                int expect_ok)
{
  int16_t raw[5][2], target[5][2], cal[4] = {0, 0, 0, 0};
  for (int i = 0; i < 5; i++) {
    // what the mark is in the unflipped frame, and what the panel reports for it
    int ux = flip ? W-1-marks[i][0] : marks[i][0], uy = flip ? H-1-marks[i][1] : marks[i][1];
    target[i][0] = ux; target[i][1] = uy;
    float n1 = noise * ((rand() % 2001) / 1000.0f - 1), n2 = noise * ((rand() % 2001) / 1000.0f - 1);
    raw[i][0] = (int16_t)lroundf(gx * ux + ox + n1);
    raw[i][1] = (int16_t)lroundf(gy * uy + oy + n2);
  }
  if (outlier) raw[outlier][0] += (int16_t)(gx * 60);       // one touch 60 px off
  float err = ez_touchcal_fit(5, raw, target, W, H, C, cal);
  // the marks through the firmware mapping, as the user would touch them
  float worst = 0;
  for (int i = 0; i < 5 && err >= 0; i++) {
    int x, y;
    position(cal, raw[i][0], raw[i][1], flip, &x, &y);
    float e = hypotf(x - marks[i][0], y - marks[i][1]);
    if (e > worst) worst = e;
  }
  int ok = err >= 0 && err <= 12.0f;              // the firmware's acceptance
  int pass = ok == expect_ok && (!ok || worst <= err + 2.0f);
  printf("%-34s err %6.1f px  through firmware %5.1f px  cal %5d %5d %5d %5d  %s\n",
         name, err, worst, cal[0], cal[1], cal[2], cal[3], pass ? "PASS" : "FAIL");
  if (!pass) fails++;
}

int main(void)
{
  srand(3);
  // the 4" panel default {444, 715, 3552, 3499}: about 6.6 raw per px in x, 9.1 in y
  run("exact, like the default panel", 6.6f, 338, 9.1f, 570, 0, 0, 0, 1);
  run("noise +-15 raw", 6.6f, 338, 9.1f, 570, 0, 15, 0, 1);
  run("noise, flipped screen", 6.6f, 338, 9.1f, 570, 1, 15, 0, 1);
  run("axis reversed (negative gain)", -6.6f, 3500, -9.1f, 3400, 0, 10, 0, 1);
  run("one touch 60 px off: refused", 6.6f, 338, 9.1f, 570, 0, 5, 3, 0);
  // all five on the same spot: no calibration
  {
    int16_t raw[5][2], target[5][2], cal[4] = {1, 2, 3, 4};
    for (int i = 0; i < 5; i++) { raw[i][0] = 2000; raw[i][1] = 2000; target[i][0] = marks[i][0]; target[i][1] = marks[i][1]; }
    float e = ez_touchcal_fit(5, raw, target, W, H, C, cal);
    int pass = e < 0 && cal[0] == 1 && cal[3] == 4;
    printf("%-34s returns %.0f, cal untouched           %s\n", "same spot five times: refused", e, pass ? "PASS" : "FAIL");
    if (!pass) fails++;
  }
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
