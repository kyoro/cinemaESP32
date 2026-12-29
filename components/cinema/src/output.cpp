// Output stage: tone curve, vignette, blue-noise dither, title and the ink-wash dissolve between shows.
#include "cinema/simd.h"

namespace cinema {
Overlay g_ov;
alignas(16) static int16_t s_vigy[SH], s_vigx[SW];
void resolve_column(const Px *p, int x, uint16_t *dst, const int16_t *add, int) {
  const uint8_t *N = g_com.noise + ((x & 63) << 6);
  const int flip = (g_cs == 2 ? g_frame >> 1 : g_frame) & 1 ? 0x7f : 0;
  alignas(16) int16_t d[64];
  for (int i = 0; i < 64; i += 2) {
    d[i] = (N[i] >> 1) ^ flip;
    d[i + 1] = (N[i + 1] >> 1) ^ flip;
  }
  for (int y = 0; y < SH; y += 64) resolve8(p + y, dst + y, add + y * 4, d, s_vigy + y, s_vigx[x], (SH - y > 64 ? 64 : SH - y) >> 3);
}
void overlay_column(uint16_t *dst, int x) {
  const Overlay &o = g_ov;
  if (o.ta > 0 && o.title) {
    static const uint8_t none[260] = {};
    const int u = x - (int)o.tx, al = (int)(o.ta * 256), y0 = (int)o.ty;
    auto col = [&](int k) { return (unsigned)k < (unsigned)o.tw ? o.title + k * o.th : none; };
    if (u >= 0 && u < o.tw + 2) {
      const uint8_t *c0 = col(u), *c1 = col(u - 1), *c2 = col(u - 2);
      int a1 = 0, b1 = 0, b2 = 0, d1 = 0; // drop shadow = blurred copy shifted by one pixel
      for (int v = 0; v < o.th; v++) {
        int a = c0[v], s = b1 + d1 + b2 + a1;
        a1 = a;
        b2 = b1;
        b1 = c1[v];
        d1 = c2[v];
        if (!(a | s)) continue;
        int y = v + y0;
        if ((unsigned)y >= SH) continue;
        s >>= 2;
        a = a * al >> 8;
        s = s * al >> 9;
        uint16_t c = dst[y] >> 8 | dst[y] << 8;
        int r = c >> 11, g = c >> 5 & 63, b = c & 31;
        r -= r * s >> 8;
        g -= g * s >> 8;
        b -= b * s >> 8;
        r += (31 - r) * a >> 8;
        g += (62 - g) * a >> 8;
        b += (30 - b) * a >> 8;
        c = r << 11 | g << 5 | b;
        dst[y] = c >> 8 | c << 8;
      }
    }
  }
  if (o.wipe > 0) { // ink-wash dissolve driven by the cloud texture
    const int t = ((int)(o.wipe * 460) - 40) * 16 - x * 2;
    const uint8_t *N = g_com.noise + ((x & 63) << 6);
    const uint32_t X = (x + (g_frame >> 1)) & 255, Y = g_frame >> 2;
    auto cl = [&](int y) { return (g_com.cloud[((y + Y) & 255) << 8 | X] >> 8) * 12; };
    const int wr = o.wr * 31 >> 8, wg = o.wg * 63 >> 8, wb = o.wb * 31 >> 8;
    const uint16_t *old = o.from ? o.from + x * SH : nullptr;
    int n0 = cl(0); // the cloud is sampled every 4 rows; everything here is in 1/16 of a blend step
    for (int y = 0; y < SH; y += 4) {
      const int n1 = cl(y + 4);
      int a0 = t - n0 - (y * 4 / 3), da = (n0 - n1 - 5) >> 2;
      n0 = n1;
      const int a3 = a0 + da * 3;
      if (a0 < 16 && a3 < 16) continue;
      if (a0 >= 2048 && a3 >= 2048) {
        if (old) {
          memcpy(dst + y, old + y, 8);
          continue;
        }
        for (int q = y; q < y + 4; q++) {
          const int d = N[q & 63] >> 1;
          const int c = (wr * 128 + d) >> 7 << 11 | (wg * 128 + d) >> 7 << 5 | (wb * 128 + d) >> 7;
          dst[q] = c >> 8 | c << 8;
        }
        continue;
      }
      for (int q = y; q < y + 4; q++, a0 += da) {
        int a = a0 >> 4;
        if (a <= 0) continue;
        if (a > 128) a = 128;
        uint16_t c = dst[q] >> 8 | dst[q] << 8;
        const int k = 128 - a, d = N[q & 63] >> 1;
        int tr = wr, tg = wg, tb = wb;
        if (old) {
          const uint16_t e = old[q] >> 8 | old[q] << 8;
          tr = e >> 11, tg = e >> 5 & 63, tb = e & 31;
        }
        const int r = ((c >> 11) * k + tr * a + d) >> 7, g = ((c >> 5 & 63) * k + tg * a + d) >> 7, b = ((c & 31) * k + tb * a + d) >> 7;
        c = r << 11 | g << 5 | b;
        dst[q] = c >> 8 | c << 8;
      }
    }
  }
}
void output_init() {
  for (int x = 0; x < SW; x++) {
    int q = abs(x - SW / 2) * 170 / (SW / 2);
    s_vigx[x] = 256 - (q * q >> 9);
  }
  for (int y = 0; y < SH; y++) {
    int q = abs(y - SH / 2) * 120 / (SH / 2);
    s_vigy[y] = q * q >> 9;
  }
}
void output_title(const uint8_t *alpha, int w, int h) {
  g_ov.title = alpha;
  g_ov.tw = w;
  g_ov.th = h;
}

} // namespace cinema
