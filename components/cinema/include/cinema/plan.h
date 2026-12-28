// The camera of a scene.json. The firmware flies it; the baker follows it to drop everything that is never seen.
#pragma once
#include "cinema.h"
#include <math.h>

namespace cinema {
static inline float spline(float a, float b, float c, float d, float t) { // Catmull-Rom
  return b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}
static inline float near_angle(float a, float ref) { return a - 6.2831853f * floorf((a - ref) / 6.2831853f + .5f); }

static inline Camera plan_camera(const CameraPlan &m, float t) {
  Camera c;
  const CameraKey &a = m.at, &s = m.sway;
  // unrelated periods: the picture never repeats, so nothing can burn in
  const float dx = s.x * sinf(t * .085f), dy = s.y * sinf(t * .10f), dz = s.z * sinf(t * .061f + 1);
  const float dyaw = -s.yaw * sinf(t * .085f + .5f), tilt = a.tilt + s.tilt * sinf(t * .073f);
  if (m.kind == CAM_ORBIT) {
    const float q = m.angle + t * m.speed, r = m.radius + dx;
    c = {a.x + r * sinf(q), a.y + dy, a.z + r * cosf(q), q + 3.14159f + a.yaw + dyaw, tilt};
  } else if (m.kind == CAM_PATH && m.nkeys > 1) {
    const float u = t / m.loop * m.nkeys, f = u - floorf(u);
    const int n = m.nkeys, i = (int)fmodf(floorf(u), n);
    const CameraKey &A = m.key[(i + n - 1) % n], &B = m.key[i], &C = m.key[(i + 1) % n], &D = m.key[(i + 2) % n];
    const float yb = near_angle(B.yaw, A.yaw), yc = near_angle(C.yaw, yb), yd = near_angle(D.yaw, yc);
    c = {spline(A.x, B.x, C.x, D.x, f), spline(A.y, B.y, C.y, D.y, f), spline(A.z, B.z, C.z, D.z, f), spline(A.yaw, yb, yc, yd, f),
         spline(A.tilt, B.tilt, C.tilt, D.tilt, f)};
  } else c = {a.x + dx, a.y + dy, a.z + dz, a.yaw + dyaw, tilt};
  return c;
}
} // namespace cinema
