// Procedural sprite shapes (leaf clusters, needles, petals, ...)
#pragma once
#include "geometry.h"

namespace cinema::bake {
static void sprite(int id, float u, float v, float &a, float &l) { // u,v in -1..1 (v down)
  float r = hypotf(u, v);
  a = 0;
  l = .75f;
  Random R(id * 991 + 7);
  auto blob = [&](float x, float y, float s, float lum, float hard) {
    float d = hypotf(u - x, v - y) / s;
    float k = 1 - sstep(1 - hard, 1.f, d);
    if (k > 0) {
      l = mix(l, lum - .18f * d + .10f * (y - v) / s, k);
      a = max(a, k);
    }
  };
  switch (id) {
  case 0:
    a = powf(clamp(1 - r), 2);
    l = 1;
    break;
  case 1:
    l = .7f;
    for (int i = 0; i < 46; i++) {
      float an = R.r(0, 6.283f), q = .82f * sqrtf(R.f());
      blob(cosf(an) * q, sinf(an) * q, R.r(.13f, .21f), R.r(.70f, 1.05f), .55f);
    }
    break;
  case 2:
    l = .7f;
    for (int i = 0; i < 40; i++) {
      float an = R.r(0, 6.283f), q = .80f * sqrtf(R.f()), x = u - cosf(an) * q, y = v - sinf(an) * q;
      float t = atan2f(y, x) + R.r(0, 6.28f), d = hypotf(x, y) / (.20f * (.55f + .45f * fabsf(cosf(t * 2.5f))));
      float k = 1 - sstep(.7f, 1.f, d);
      float lm = R.r(.58f, 1.1f);
      if (k > 0) {
        l = mix(l, lm, k);
        a = max(a, k);
      }
    }
    break;
  case 3:
    l = .6f;
    for (int i = 0; i < 70; i++) {
      float x0 = R.r(-.75f, .75f), y0 = R.r(-.55f, .55f) * (1 - fabsf(x0) * .5f), an = R.r(-.9f, .9f) + (x0 > 0 ? .35f : -.35f), le = R.r(.2f, .42f);
      float dx = cosf(an), dy = sinf(an), t = clamp((u - x0) * dx + (v - y0) * dy, -le, le);
      float d = hypotf(u - x0 - dx * t, v - y0 - dy * t) / .055f;
      float k = 1 - sstep(.5f, 1.f, d);
      float lm = R.r(.5f, 1.1f);
      if (k > 0) {
        l = mix(l, lm, k);
        a = max(a, k);
      }
    }
    a *= sstep(1.f, .85f, r);
    break;
  case 4:
    for (int i = 0; i < 13; i++) {
      float x0 = R.r(-.35f, .35f), b = R.r(-.7f, .7f), h = R.r(1.f, 1.9f), t = (1 - v) / h;
      if (t > 1 || t < 0) continue;
      float x = x0 + b * t * t, w = .075f * (1 - t) + .012f;
      float d = fabsf(u - x) / w, k = 1 - sstep(.6f, 1.3f, d);
      if (k > 0) {
        l = mix(l, .45f + .7f * t, k);
        a = max(a, k);
      }
    }
    break;
  case 5: {
    a = 1 - sstep(.86f, 1.f, r);
    l = .72f + .35f * sstep(.55f, .9f, r);
    break;
  }
  case 6: {
    float c = expf(-r * r * 22);
    float s = expf(-fabsf(u) * 26) * sstep(1, .1f, fabsf(v)) + expf(-fabsf(v) * 26) * sstep(1, .1f, fabsf(u));
    a = clamp(c + s * .55f + .25f * powf(clamp(1 - r), 3));
    l = 1;
    break;
  }
  case 7:
    l = .65f;
    for (int i = 0; i < 34; i++) {
      float an = R.r(0, 6.283f), q = .80f * sqrtf(R.f());
      float t = R.r(0, 3.14f), x = u - cosf(an) * q, y = v - sinf(an) * q, p = x * cosf(t) + y * sinf(t), s = -x * sinf(t) + y * cosf(t);
      float d = hypotf(p / .24f, s / .13f);
      float k = 1 - sstep(.7f, 1.f, d);
      float lm = R.r(.55f, 1.08f);
      if (k > 0) {
        l = mix(l, lm, k);
        a = max(a, k);
      }
    }
    break;
  case 19:
    a = 1 - sstep(.93f, 1.f, r);
    l = .90f - .10f * r * r;
    break;
  default:
    if (id < 16) {
      int k = id - 8;
      float t = k * PI / 4 + .3f, sq = .35f + .65f * fabsf(cosf(k * 1.1f));
      float x = u * cosf(t) + v * sinf(t), y = (-u * sinf(t) + v * cosf(t)) / sq;
      float w = .62f * powf(clamp(1 - powf(fabsf(y + .0f), 2.4f)), .6f) * (.72f - .28f * y);
      float notch = y < -.7f ? max(0.f, (-.7f - y)) * 1.1f : 0;
      float d = fabsf(x);
      a = (d < notch * .6f || fabsf(y) > .98f) ? 0 : sstep(w, w - .14f, d);
      l = .78f + .24f * (-y) * .6f + .08f * cosf(x * 9);
      if (sq < .7f) l -= .08f;
    } else {
      int k = id - 16;
      float t = k * .75f, sq = 1 - .18f * k;
      float x = u * cosf(t) + v * sinf(t), y = (-u * sinf(t) + v * cosf(t)) / sq;
      float an = atan2f(x, -y), q = hypotf(x, y);
      float best = 0;
      const float la[7] = {0, .72f, -.72f, 1.42f, -1.42f, 2.15f, -2.15f}, ll[7] = {.98f, .92f, .92f, .78f, .78f, .45f, .45f};
      for (int i = 0; i < 7; i++) {
        float da = an - la[i];
        float R0 = ll[i] * (1 - powf(min(1.f, fabsf(da) / .36f), .8f));
        best = max(best, R0);
      }
      best = max(best, .24f);
      a = sstep(best + .05f, best - .05f, q);
      if (fabsf(x) < .035f && y > 0 && y < .95f) a = max(a, .9f);
      l = .72f + .3f * q;
    }
  }
  a = clamp(a);
  l = clamp(l, 0, 1);
}

} // namespace cinema::bake
