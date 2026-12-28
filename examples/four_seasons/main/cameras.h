// The camera paths. The firmware flies them; the baker reads them to drop everything that is never seen.
#pragma once
#include "cinema/cinema.h"
#include <math.h>

static inline void orbit(cinema::Camera &c, float angle, float r, float y, float sway) {
  c.x = 128 + r * sinf(angle);
  c.z = 124 + r * cosf(angle);
  c.y = y;
  c.yaw = angle + 3.14159f + sway;
}

static inline void spring_camera(float t, cinema::Camera &c) {
  c = {130 + 12 * sinf(t * .085f), 4.9f + .9f * sinf(t * .10f), 41 + 3.5f * sinf(t * .061f + 1), .02f - .30f * sinf(t * .085f + .5f),
       14 + 5 * sinf(t * .073f)};
}
static inline void summer_camera(float t, cinema::Camera &c) {
  c = {129 + 11 * sinf(t * .079f + .6f), 4.4f + .9f * sinf(t * .09f), 42 + 3 * sinf(t * .057f), .06f - .24f * sinf(t * .079f + 1.0f),
       30 + 5 * sinf(t * .07f)};
}
static inline void autumn_camera(float t, cinema::Camera &c) {
  orbit(c, t * .062f + 3.5f, 46 + 1.5f * sinf(t * .13f), 10.5f + 3.2f * sinf(t * .11f), .16f * sinf(t * .09f));
  c.tilt = 8 + 9 * sinf(t * .067f);
}
static inline void winter_camera(float t, cinema::Camera &c) {
  orbit(c, -t * .055f + 3.6f, 44 + 1.5f * sinf(t * .11f), 11.0f + 2.6f * sinf(t * .10f), .20f * sinf(t * .083f));
  c.tilt = -14 + 9 * sinf(t * .061f);
}
