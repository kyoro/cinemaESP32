// Inner loops with an ESP32-S3 PIE (128-bit vector) version and a bit-compatible-in-spirit C version for the simulator.
#pragma once
#include "core.h"

namespace cinema {
struct Knot {
  int16_t r, g, b, gl;
};
struct alignas(16) V8 {
  int16_t v[8];
};
#ifdef ESP_PLATFORM
#define PIE 1
#else
#define PIE 0
#endif
// tone curve: y = t - max(0, t - 2032)^2 / 8192 with t = min(x, 6128): linear shadows, soft shoulder that reaches white at 1.5x
extern const V8 K_RES[7];
static inline void resolve8(const Px *src, uint16_t *dst, const int16_t *add, const int16_t *dith, const int16_t *vig, int cv, int n8) {
#if PIE
  int16_t c[1] __attribute__((aligned(2))) = {(int16_t)cv};
  const V8 *k = K_RES;
  const int16_t *cp = c;
  int t;
  asm volatile(
      "1:\n"
      "ee.vld.128.ip q0, %[s], 16\n ee.vld.128.ip q4, %[a], 16\n ee.vld.128.ip q1, %[s], 16\n ee.vld.128.ip q5, %[a], 16\n"
      "ee.vadds.s16 q0, q0, q4\n ee.vadds.s16 q1, q1, q5\n"
      "ee.vld.128.ip q2, %[s], 16\n ee.vld.128.ip q4, %[a], 16\n ee.vld.128.ip q3, %[s], 16\n ee.vld.128.ip q5, %[a], 16\n"
      "ee.vadds.s16 q2, q2, q4\n ee.vadds.s16 q3, q3, q5\n"
      "ee.vunzip.16 q0, q1\n ee.vunzip.16 q2, q3\n ee.vunzip.16 q0, q2\n ee.vunzip.16 q1, q3\n" // q0=r q1=g q2=b
      "ee.vldbc.16 q4, %[c]\n ee.vld.128.ip q5, %[v], 16\n ee.vsubs.s16 q4, q4, q5\n ssai 8\n"  // vignette gain
      "ee.vmul.s16 q0, q0, q4\n ee.vmul.s16 q1, q1, q4\n ee.vmul.s16 q2, q2, q4\n"
      "ee.vld.128.ip q6, %[k], 16\n ee.vld.128.ip q7, %[k], 16\n ee.zero.q q3\n ssai 13\n" // 6128, 2032
      "ee.vmin.s16 q0, q0, q6\n ee.vmin.s16 q1, q1, q6\n ee.vmin.s16 q2, q2, q6\n"
      "ee.vsubs.s16 q4, q0, q7\n ee.vmax.s16 q4, q4, q3\n ee.vmul.s16 q4, q4, q4\n ee.vsubs.s16 q0, q0, q4\n"
      "ee.vsubs.s16 q4, q1, q7\n ee.vmax.s16 q4, q4, q3\n ee.vmul.s16 q4, q4, q4\n ee.vsubs.s16 q1, q1, q4\n"
      "ee.vsubs.s16 q4, q2, q7\n ee.vmax.s16 q4, q4, q3\n ee.vmul.s16 q4, q4, q4\n ee.vsubs.s16 q2, q2, q4\n"
      "ee.vld.128.ip q3, %[d], 16\n ee.vld.128.ip q6, %[k], 16\n ee.vld.128.ip q7, %[k], 16\n" // dither 0..127; 7936 (31/32), 8064 (63/64) in 2.13
      "ee.vmul.s16 q0, q0, q6\n ee.vmul.s16 q2, q2, q6\n ee.vmul.s16 q1, q1, q7\n"
      "ee.vadds.s16 q0, q0, q3\n ee.vadds.s16 q2, q2, q3\n ee.vld.128.ip q6, %[k], 16\n ssai 1\n ee.vmul.s16 q3, q3, q6\n ee.vadds.s16 q1, q1, q3\n" // q6 = 1
      "ssai 4\n ee.vmul.s16 q0, q0, q6\n ssai 9\n ee.vmul.s16 q4, q1, q6\n ssai 0\n ee.vld.128.ip q7, %[k], 16\n ee.vmul.s16 q1, q1, q7\n" // r>>4, g>>9, g<<7
      "ee.vadds.s16 q2, q2, q2\n ee.vld.128.ip q5, %[k], -96\n" // masks: lanes packed as F8/1F00/E000 below
      "ee.vldbc.16 q3, %[m0]\n ee.andq q0, q0, q3\n ee.vldbc.16 q3, %[m1]\n ee.andq q2, q2, q3\n ee.vldbc.16 q3, %[m2]\n ee.andq q1, q1, q3\n"
      "ee.orq q0, q0, q2\n ee.orq q1, q1, q4\n ee.orq q0, q0, q1\n ee.vst.128.ip q0, %[o], 16\n"
      "addi %[n], %[n], -1\n bnez %[n], 1b\n"
      : [s] "+r"(src), [o] "+r"(dst), [a] "+r"(add), [d] "+r"(dith), [v] "+r"(vig), [k] "+r"(k), [n] "+r"(n8), "=&r"(t)
      : [c] "r"(cp), [m0] "r"(&K_RES[6].v[0]), [m1] "r"(&K_RES[6].v[1]), [m2] "r"(&K_RES[6].v[2])
      : "memory");
#else
  for (int i = 0; i < n8 * 8; i++) {
    int v = cv - vig[i], y[3];
    for (int j = 0; j < 3; j++) {
      int x = ((&src[i].r)[j] + add[i * 4 + j]) * v >> 8;
      if (x > 6128) x = 6128;
      int d = x > 2032 ? x - 2032 : 0;
      y[j] = x - (d * d >> 13);
    }
    int d = dith[i];
    int r = (y[0] - (y[0] >> 5) + d) >> 7, g = (y[1] - (y[1] >> 6) + (d >> 1)) >> 6, b = (y[2] - (y[2] >> 5) + d) >> 7;
    uint16_t c = r << 11 | g << 5 | b;
    dst[i] = c >> 8 | c << 8;
  }
#endif
}
// blend two knot columns: out = a*(4-f) + b*f   (values keep 2 fractional bits)
static inline void knots_mix(Knot *out, const Knot *a, const Knot *b, int f, int n) {
#if PIE
  static const V8 W[5] = {
      {{0, 0, 0, 0, 0, 0, 0, 0}}, {{1, 1, 1, 1, 1, 1, 1, 1}}, {{2, 2, 2, 2, 2, 2, 2, 2}}, {{3, 3, 3, 3, 3, 3, 3, 3}}, {{4, 4, 4, 4, 4, 4, 4, 4}}};
  int m = (n + 1) >> 1;
  const V8 *w0 = &W[4 - f], *w1 = &W[f];
  asm volatile(
      "ssai 0\n ee.vld.128.ip q6, %[x], 0\n ee.vld.128.ip q7, %[y], 0\n 1:\n ee.vld.128.ip q0, %[a], 16\n ee.vld.128.ip q1, %[b], 16\n ee.vmul.s16 "
      "q0, q0, q6\n ee.vmul.s16 q1, q1, q7\n ee.vadds.s16 q0, q0, q1\n ee.vst.128.ip q0, %[o], 16\n addi %[m], %[m], -1\n bnez %[m], 1b\n"
      : [o] "+r"(out), [a] "+r"(a), [b] "+r"(b), [m] "+r"(m), [x] "+r"(w0), [y] "+r"(w1)
      :
      : "memory");
#else
  for (int i = 0; i < n; i++) {
    out[i].r = a[i].r * (4 - f) + b[i].r * f;
    out[i].g = a[i].g * (4 - f) + b[i].g * f;
    out[i].b = a[i].b * (4 - f) + b[i].b * f;
    out[i].gl = a[i].gl * (4 - f) + b[i].gl * f;
  }
#endif
}
// expand x4-scaled knots to 4 pixels each; w[] holds the per-pixel weights (0..16), kn segments
static inline void knots_expand(Px *o, const Knot *k, const V8 *w, int kn) {
#if PIE
  extern const V8 K_MASK;
  const V8 *m = &K_MASK, *one = &K_RES[4];
  asm volatile(
      "ee.vld.128.ip q4, %[w], 16\n ee.vld.128.ip q5, %[w], -16\n ee.vld.128.ip q6, %[m], 0\n ee.vld.128.ip q7, %[u], 0\n ee.vld.l.64.ip q0, %[k], "
      "0\n ee.vld.h.64.ip q0, %[k], 8\n"
      "1:\n ee.vld.l.64.ip q1, %[k], 0\n ee.vld.h.64.ip q1, %[k], 8\n ee.vsubs.s16 q2, q1, q0\n ssai 4\n ee.vmul.s16 q3, q2, q4\n ee.vmul.s16 q2, "
      "q2, q5\n ee.vadds.s16 q3, q3, q0\n ee.vadds.s16 q2, q2, q0\n ssai 2\n ee.vmul.s16 q3, q3, q7\n ee.vmul.s16 q2, q2, q7\n ee.andq q3, q3, q6\n "
      "ee.andq q2, q2, q6\n ee.vst.128.ip q3, %[o], 16\n ee.vst.128.ip q2, %[o], 16\n ee.orq q0, q1, q1\n addi %[n], %[n], -1\n bnez %[n], 1b\n"
      : [o] "+r"(o), [k] "+r"(k), [w] "+r"(w), [n] "+r"(kn), [m] "+r"(m), [u] "+r"(one)
      :
      : "memory");
#else
  for (int i = 0; i < kn; i++, k++)
    for (int j = 0; j < 4; j++, o++) {
      int f = w[j >> 1].v[(j & 1) * 4];
      o->r = (k[0].r + ((k[1].r - k[0].r) * f >> 4)) >> 2;
      o->g = (k[0].g + ((k[1].g - k[0].g) * f >> 4)) >> 2;
      o->b = (k[0].b + ((k[1].b - k[0].b) * f >> 4)) >> 2;
      o->w = 0;
    }
#endif
}
// bloom row expansion: p + (q-p)*j/8 for 8 pixels
static inline void bloom_expand(int16_t *o, const Knot *k, int n) {
  extern const V8 K_J8[4];
#if PIE
  const V8 *w = K_J8;
  asm volatile("ssai 3\n ee.vld.l.64.ip q0, %[k], 0\n ee.vld.h.64.ip q0, %[k], 8\n ee.vld.128.ip q4, %[w], 16\n ee.vld.128.ip q5, %[w], 16\n "
               "ee.vld.128.ip q6, %[w], 16\n ee.vld.128.ip q7, %[w], 16\n"
               "1:\n ee.vld.l.64.ip q1, %[k], 0\n ee.vld.h.64.ip q1, %[k], 8\n ee.vsubs.s16 q2, q1, q0\n ee.vmul.s16 q3, q2, q4\n ee.vadds.s16 q3, "
               "q3, q0\n ee.vst.128.ip q3, %[o], 16\n ee.vmul.s16 q3, q2, q5\n ee.vadds.s16 q3, q3, q0\n ee.vst.128.ip q3, %[o], 16\n ee.vmul.s16 "
               "q3, q2, q6\n ee.vadds.s16 q3, q3, q0\n ee.vst.128.ip q3, %[o], 16\n ee.vmul.s16 q3, q2, q7\n ee.vadds.s16 q3, q3, q0\n ee.vst.128.ip "
               "q3, %[o], 16\n ee.orq q0, q1, q1\n addi %[n], %[n], -1\n bnez %[n], 1b\n"
               : [o] "+r"(o), [k] "+r"(k), [w] "+r"(w), [n] "+r"(n)
               :
               : "memory");
#else
  for (int i = 0; i < n; i++, k++)
    for (int j = 0; j < 8; j++, o += 4) {
      o[0] = k[0].r + ((k[1].r - k[0].r) * j >> 3);
      o[1] = k[0].g + ((k[1].g - k[0].g) * j >> 3);
      o[2] = k[0].b + ((k[1].b - k[0].b) * j >> 3);
      o[3] = 0;
    }
#endif
}

// De-interlace one column that was not drawn this frame: keep last frame's pixel, but clamp every channel into the range spanned by the
// two freshly drawn neighbours (+- 1 level).  Still areas keep full detail, moving edges can never comb.  Pixels are byte-swapped 565.
static inline void deint_col(uint16_t *o, const uint16_t *l, const uint16_t *r, const uint16_t *p, int n8) {
#if PIE
  extern const V8 K_DEI[6];
  const V8 *k = K_DEI;
  asm volatile("1:\n ee.vld.128.ip q0, %[l], 16\n ee.vld.128.ip q1, %[r], 16\n ee.vld.128.ip q2, %[p], 16\n"
#define CH                                                                                                                                           \
  "ee.vld.128.ip q3, %[k], 16\n ee.andq q4, q0, q3\n ee.andq q5, q1, q3\n ee.vmax.s16 q6, q4, q5\n ee.vmin.s16 q4, q4, q5\n ee.vld.128.ip q5, "      \
  "%[k], 16\n ee.vadds.s16 q6, q6, q5\n ee.vsubs.s16 q4, q4, q5\n ee.andq q5, q2, q3\n ee.vmax.s16 q5, q5, q4\n ee.vmin.s16 q5, q5, q6\n "           \
  "ee.vmin.s16 q5, q5, q3\n"
               CH "ee.orq q7, q5, q5\n" CH "ee.orq q7, q7, q5\n"
               "ee.vunzip.8 q0, q1\n ee.vzip.8 q1, q0\n ee.vunzip.8 q2, q3\n ee.vzip.8 q3, q2\n ee.orq q2, q3, q3\n" CH
               "addi %[k], %[k], -96\n ee.vunzip.8 q5, q6\n ee.vzip.8 q6, q5\n ee.orq q7, q7, q6\n ee.vst.128.ip q7, %[o], 16\n addi %[n], %[n], "
               "-1\n bnez %[n], 1b\n"
#undef CH
               : [o] "+r"(o), [l] "+r"(l), [r] "+r"(r), [p] "+r"(p), [k] "+r"(k), [n] "+r"(n8)
               :
               : "memory");
#else
  auto sw = [](uint16_t v) { return (uint16_t)(v >> 8 | v << 8); };
  for (int i = 0; i < n8 * 8; i++) {
    int a = sw(l[i]), b = sw(r[i]), c = sw(p[i]), q = 0;
    static const int M[3] = {0xF800, 0x07E0, 0x001F}, T[3] = {0x0800, 0x0020, 0x0001};
    for (int j = 0; j < 3; j++) {
      int x = a & M[j], y = b & M[j], z = c & M[j], lo = (x < y ? x : y) - T[j], hi = (x > y ? x : y) + T[j];
      if (z < lo) z = lo;
      if (z > hi) z = hi;
      if (z > M[j]) z = M[j];
      q |= z;
    }
    o[i] = sw(q);
  }
#endif
}

} // namespace cinema
