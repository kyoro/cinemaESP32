// Water surface seen from above. See surface.h.
#include "cinema/surface.h"
#include "cinema/simd.h"

namespace cinema {
void wave_step(int16_t *next, const int16_t *cur, int n); // SIMD on the S3, C elsewhere
static int16_t *s_w[2];
static int s_c;
static uint16_t *s_ub;
static uint16_t (*s_can)[128];
static float s_sx, s_sy, s_T;

void surface_init(
    const uint16_t
        *canopy) { // half size so that the scattered reflection lookups stay in the data cache; transposed because the screen is drawn in columns
  if (!s_can) {
    for (auto &w : s_w) w = (int16_t *)plat_big((GW + 2) * GH * 2);
    s_can = (uint16_t (*)[128])plat_big(32768);
  }
  for (int v = 0; v < 128; v++)
    for (int u = 0; u < 128; u++) {
      int r = 2, g = 2, b = 2;
      for (int k = 0; k < 4; k++) {
        uint16_t c = canopy[(v * 2 + (k >> 1)) << 8 | (u * 2 + (k & 1))];
        r += c >> 11;
        g += c >> 5 & 63;
        b += c & 31;
      }
      s_can[u][v] = (r >> 2) << 11 | (g >> 2) << 5 | b >> 2;
    }
  s_ub = (uint16_t *)g_arena;
}
void surface_reset() {
  s_c = 0;
  for (auto &w : s_w) memset(w, 0, (GW + 2) * GH * 2);
}
void surface_begin(float sx, float sy, float t) {
  s_sx = sx;
  s_sy = sy;
  s_T = t;
}
uint16_t *surface_under() { return s_ub; }
static inline int16_t &W(int b, int x, int y) { return s_w[b][(((x % GW) + GW) % GW + 1) * GH + (y & (GH - 1))]; }
void surface_drop(float wx, float wy, float r, int amp) { // world px -> toroidal grid (2 px cells)
  int cx = (int)floorf(wx * .5f), cy = (int)floorf(wy * .5f), R = (int)r + 1;
  for (int y = -R; y <= R; y++)
    for (int x = -R; x <= R; x++) {
      float d = sqrtf(x * x + y * y) / r;
      if (d < 1) {
        int16_t &q = W(s_c, cx + x, cy + y);
        q = clampi(q + (int)(amp * (.5f + .5f * cosf(d * 3.14159f))), -9000, 9000);
      }
    }
}
int surface_height(int cx, int cy) { return W(s_c, cx, cy); }
void surface_step() {
  auto wrap = [](int16_t *a) {
    memcpy(a, a + GW * GH, GH * 2);
    memcpy(a + (GW + 1) * GH, a + GH, GH * 2);
  };
  for (int it = 0; it < 2; it++) {
    int16_t *a = s_w[s_c], *b = s_w[s_c ^ 1];
    wrap(a);
    wave_step(b + GH, a + GH, GW * GH);
    s_c ^= 1;
    wrap(b);
  }
}
// ---- water surface: slopes -> refracted / reflected lookups -> colour (8 pixels at a time)
struct alignas(16) Surf {
  int16_t nx[SH], ny[SH], ca[SH];
  uint16_t c[SH], q[SH];
}; // one column: slopes, caustic gain, refracted bed, reflected canopy
PRAM static void surf_slope(Surf &S, const int16_t *const C[4], int fx, int py0, int igy0, int lwx, int lwy0, int a1, int a2) {
  const int16_t *Cm = C[0], *C0 = C[1], *C1 = C[2], *C2 = C[3];
  const int gx = 16 - fx;
  const int fy = (8 + py0) & 15, gy = 16 - fy;
  int cy = igy0 + ((8 + py0) >> 4); // one grid cell per two rows
  const int8_t *const wx1 = g_com.wave + ((lwx + a2 >> 1 & 63) << 1), *const wx2 = g_com.wave + (((lwx * 3 >> 3) + a1 & 63) << 1);
  int pnx = 0, pny = 0, pca = 0, lwy = lwy0 + 1;
  int16_t *N = S.nx, *M = S.ny, *A = S.ca;
  int m = C0[(cy - 1) & (GH - 1)], o = C0[cy & (GH - 1)], p = C0[(cy + 1) & (GH - 1)], m1 = C1[(cy - 1) & (GH - 1)], o1 = C1[cy & (GH - 1)],
      p1 = C1[(cy + 1) & (GH - 1)];
  for (int j = 0; j < SH / 2; j++, lwy += 2) {
    const int c = cy++ & (GH - 1), n = (c + 2) & (GH - 1), l = Cm[c], p2 = C0[n], p12 = C1[n];
    const int dx = ((o1 - l) * gx + (C2[c] - o) * fx) >> 4;
    int dy = ((p - m) * gx + (p1 - m1) * fx) >> 4;
    dy = (dy * gy + (p2 - o) * fy) >> 4;
    const int lap = o1 + l + p + m - 4 * o;
    m = o;
    o = p;
    p = p2;
    m1 = o1;
    o1 = p1;
    p1 = p12;
    const int8_t *n1 = wx1 + ((lwy + a1 >> 1 & 63) << 7), *n2 = wx2 + (((lwy * 3 >> 3) - a2 & 63) << 7);
    const int ax = n1[0], ay = n1[1], bx = n2[0], by = n2[1];
    const int nx = dx + (ax + bx) * 2, ny = dy + (ay + by) * 2;
    int e = ax + bx;
    e = 44 - (e < 0 ? -e : e);
    if (e < 0) e = 0;
    const int ca = clampi(236 - (lap >> 3) + ((ax * by - ay * bx) >> 7) + (e * 5 >> 1), 150, 460);
    if (!j) {
      pnx = nx;
      pny = ny;
      pca = ca;
    }
    N[0] = (nx + pnx) >> 1;
    N[1] = nx;
    M[0] = (ny + pny) >> 1;
    M[1] = ny;
    A[0] = (ca + pca) >> 1;
    A[1] = ca;
    N += 2;
    M += 2;
    A += 2;
    pnx = nx;
    pny = ny;
    pca = ca;
  }
}
PRAM static void surf_fetch(Surf &S, int x, int rx, int ry) {
  const uint16_t *const ub = s_ub, *const can = s_can[0];
  const int par = g_c0, keep = g_cs == 2 ? ~1 : ~0, set = g_cs == 2 ? par : 0;
  const int bx = (rx >> 5) + (x * 3 >> 3), by = ry >> 5;
  for (int y = 0; y < SH; y++) {
    const int nx = S.nx[y], ny = S.ny[y];
    int ux = x + (nx >> 7), uy = y + (ny >> 7);
    ux = (clampi(ux, 0, SW - 1) & keep) | set;
    uy = clampi(uy, 0, SH - 1);
    S.c[y] = ub[ux * SH + uy];
    S.q[y] = can[(bx + (nx >> 6) & 127) << 7 | (by + (y * 3 >> 3) + (ny >> 6) & 127)];
  }
}
#define R8_(x)                                                                                                                                       \
  {                                                                                                                                                  \
    { x, x, x, x, x, x, x, x }                                                                                                                       \
  }
static const V8 K_SURF[] = {R8_(4),
                            R8_(48),
                            R8_(150),
                            R8_(14),
                            R8_(-640),
                            R8_(416),
                            R8_(160), // reflection strength, sparkle
                            R8_((int16_t)0xF800),
                            R8_(1),
                            R8_(8),
                            R8_(255),
                            R8_(0xF8), // red
                            R8_(0x07E0),
                            R8_(32),
                            R8_(4),
                            R8_(255),
                            R8_(8),
                            R8_(0xE0),
                            R8_(0x1C),
                            R8_(2048), // green
                            R8_(0x1F),
                            R8_(2048),
                            R8_(224),
                            R8_(8),
                            R8_(255),
                            R8_(0xF8),
                            R8_(32)};                                                                              // blue
PRAM static void surf_shade(uint16_t *dst, const Surf &S, int y0, const uint8_t *N, const uint8_t *flip, int n8) { // writes byte-swapped 565
#if PIE
  const int16_t *nx = S.nx + y0, *ny = S.ny + y0, *ca = S.ca + y0;
  const uint16_t *c = S.c + y0, *q = S.q + y0;
  const V8 *k = K_SURF;
  dst += y0;
#define LK(r) "ee.vld.128.ip " #r ", %[k], 16\n"
#define MIX                                                                                                                                          \
  "ee.vmul.s16 q5, q5, q1\n ee.vsubs.s16 q6, q6, q5\n ee.vmul.s16 q6, q6, q3\n ee.vadds.s16 q5, q5, q6\n" /* bed * gain, then towards the canopy by F */
#define DITH                                                                                                                                         \
  "ee.vld.l.64.ip q6, %[N], 0\n ee.vldbc.8 q7, %[f]\n ee.xorq q6, q6, q7\n ee.zero.q q7\n ee.vzip.8 q6, q7\n" LK(                                    \
      q7) "ee.vmul.s16 q6, q6, q7\n ee.vadds.s16 q5, q5, q6\n" LK(q7) "ee.vmin.s16 q5, q5, q7\n"
  asm volatile(
      "ssai 8\n 1:\n ee.vld.128.ip q0, %[nx], 16\n ee.vld.128.ip q1, %[ny], 16\n ee.vadds.s16 q0, q0, q1\n ee.vld.128.ip q1, %[ca], 16\n "
      "ee.vld.128.ip q2, %[c], 16\n" LK(q7) "ee.vmul.s16 q3, q0, q7\n" LK(q7) "ee.vadds.s16 q3, q3, q7\n" LK(q7) "ee.vmin.s16 q3, q3, q7\n" LK(
          q7) "ee.vmax.s16 q3, q3, q7\n" LK(q7) "ee.vsubs.s16 q4, q7, q0\n" LK(q7) "ee.vmin.s16 q4, q4, q7\n ee.zero.q q7\n ee.vmax.s16 q4, q4, "
                                                                                   "q7\n" LK(
                                                                                       q7) "ee.vmul.s16 q4, q4, q7\n ee.vld.128.ip q0, %[q], "
                                                                                           "16\n" LK(
                                                                                               q7) "ee.andq q5, q2, q7\n ee.andq q6, q0, "
                                                                                                   "q7\n" LK(
                                                                                                       q7) "ee.vmul.u16 q5, q5, "
                                                                                                           "q7\n ee.vmul.u16 q6, "
                                                                                                           "q6, q7\n" MIX "ee.vadds.s16 q5, q5, "
                                                                                                           "q4\n" DITH LK(
                                                                                                               q7) "ee.andq q5, "
                                                                                                                   "q5, q7\n "
                                                                                                                   "ee.vst.128."
                                                                                                                   "ip q5, "
                                                                                                                   "%[o], "
                                                                                                                   "0\n" LK(q7) "ee.andq q5, q2, "
                                                                                                                                "q7\n ee.andq q6, "
                                                                                                                                "q0, q7\n" LK(
                                                                                                                                    q7) "ee."
                                                                                                                                        "vmul"
                                                                                                                                        ".u16"
                                                                                                                                        " q5,"
                                                                                                                                        " q5,"
                                                                                                                                        " q7"
                                                                                                                                        "\n "
                                                                                                                                        "ee."
                                                                                                                                        "vmul"
                                                                                                                                        ".u16"
                                                                                                                                        " q6,"
                                                                                                                                        " q6,"
                                                                                                                                        " q7"
                                                                                                                                        "\n" MIX "ee."
                                                                                                                                        "vadd"
                                                                                                                                        "s."
                                                                                                                                        "s16 "
                                                                                                                                        "q5, "
                                                                                                                                        "q5, "
                                                                                                                                        "q4"
                                                                                                                                        "\n" DITH LK(q6) LK(q7) "ee.andq q7, q5, q7\n ee.vmul.u16 q6, q7, q6\n" LK(q7) "ee.andq q5, q5, q7\n" LK(
                                                                                                                                            q7) "ssai"
                                                                                                                                                " 0\n"
                                                                                                                                                " ee."
                                                                                                                                                "vmul"
                                                                                                                                                ".u16"
                                                                                                                                                " q5,"
                                                                                                                                                " q5,"
                                                                                                                                                " q7"
                                                                                                                                                "\n "
                                                                                                                                                "ssai"
                                                                                                                                                " 8\n"
                                                                                                                                                " ee."
                                                                                                                                                "orq "
                                                                                                                                                "q5, "
                                                                                                                                                "q5, "
                                                                                                                                                "q6\n"
                                                                                                                                                " ee."
                                                                                                                                                "vld."
                                                                                                                                                "128."
                                                                                                                                                "ip "
                                                                                                                                                "q6, "
                                                                                                                                                "%[o]"
                                                                                                                                                ", "
                                                                                                                                                "0\n "
                                                                                                                                                "ee."
                                                                                                                                                "orq "
                                                                                                                                                "q5, "
                                                                                                                                                "q5, "
                                                                                                                                                "q6\n"
                                                                                                                                                " ee."
                                                                                                                                                "vst."
                                                                                                                                                "128."
                                                                                                                                                "ip "
                                                                                                                                                "q5, "
                                                                                                                                                "%[o]"
                                                                                                                                                ", "
                                                                                                                                                "0"
                                                                                                                                                "\n" LK(q7) "ee.andq q5, q2, q7\n ee.andq q6, q0, q7\n" LK(q7) "ee.vmul.u16 q5, q5, q7\n ee.vmul.u16 q6, q6, q7\n" MIX
                                                                                                                                                    LK(q7) "ee.vmul.s16 q4, q4, q7\n ee.vadds.s16 q5, q5, q4\n" DITH
                                                                                                                                                        LK(q7) "ee.andq q5, q5, q7\n ee.vld.128.ip q7, %[k], %[back]\n ssai 0\n ee.vmul.u16 q5, q5, q7\n ssai 8\n ee.vld.128.ip q6, %[o], 0\n ee.orq q5, q5, q6\n ee.vst.128.ip q5, %[o], 16\n"
                                                                                                                                                               "addi %[N], %[N], 8\n addi %[n], %[n], -1\n bnez %[n], 1b\n"
      : [nx] "+r"(nx), [ny] "+r"(ny), [ca] "+r"(ca), [c] "+r"(c), [q] "+r"(q), [k] "+r"(k), [o] "+r"(dst), [N] "+r"(N), [n] "+r"(n8)
      : [f] "r"(flip), [back] "i"(-16 * (int)(sizeof K_SURF / 16 - 1))
      : "memory");
#else
  for (int i = 0; i < n8 * 8; i++) {
    const int y = y0 + i, s = S.nx[y] + S.ny[y], F = clampi((s * 4 >> 8) + 48, 14, 150), ca = S.ca[y], c = S.c[y], q = S.q[y];
    int sp = -640 - s;
    sp = clampi(sp, 0, 416) * 160 >> 8;
    const int n = N[i] ^ *flip;
    auto mix = [&](int a, int b) {
      a = a * ca >> 8;
      return a + ((b - a) * F >> 8);
    };
    auto lim = [](int v) { return v > 255 ? 255 : v; };
    const int r = lim(mix(c >> 8 & 0xF8, q >> 8 & 0xF8) + sp + (n >> 5)), g = lim(mix(c >> 3 & 0xFC, q >> 3 & 0xFC) + sp + (n >> 6)),
              b = lim(mix(c << 3 & 0xF8, q << 3 & 0xF8) + (sp * 224 >> 8) + (n >> 5));
    dst[y] = (r & 0xF8) | (g & 0xE0) >> 5 | (g & 0x1C) << 11 | (b & 0xF8) << 5;
  }
#endif
}
void surface_column(uint16_t *dst, int x, int core) {
  const int16_t *h = s_w[s_c];
  float gx = s_sx * .5f, gy = s_sy * .5f;
  int igx = (int)floorf(gx), igy = (int)floorf(gy);
  static_assert(GH == 128);
  int fgx = (int)((gx - igx) * 16), fgy = (int)((gy - igy) * 16);
  static_assert(SW * SH * 2 + 2 * sizeof(Surf) <= ARENA);
  Surf &S = ((Surf *)(g_arena + SW * SH * 2))[core];
  const uint8_t flip = (g_cs == 2 ? g_frame >> 1 : g_frame) & 1 ? 255 : 0;
  int rx = (int)(s_sx * .35f * 16), ry = (int)(s_sy * .35f * 16 + s_T * 12);
  int a1 = (int)(s_T * 11), a2 = (int)(s_T * 7);
  const uint8_t *N = g_com.noise + ((x & 63) << 6);
  int px16 = x * 8 + fgx;
  int cx = (igx + (px16 >> 4)) % GW;
  if (cx < 0) cx += GW;
  auto col = [&](int d) {
    int q = cx + d;
    if (q < 0) q += GW;
    if (q >= GW) q -= GW;
    return h + (q + 1) * GH;
  }; // the water grid is column-major too
  const int16_t *const C[4] = {col(-1), col(0), col(1), col(2)};
  surf_slope(S, C, px16 & 15, fgy, igy & (GH - 1), x + (int)s_sx, (int)s_sy, a1, a2);
  surf_fetch(S, x, rx, ry);
  for (int y = 0; y < SH; y += 64) surf_shade(dst, S, y, N, &flip, SH - y >= 64 ? 8 : (SH - y) / 8);
}
#ifndef ESP_PLATFORM
void wave_step(int16_t *nx, const int16_t *c, int n) {
  for (int i = 0; i < n; i++) {
    int v = ((c[i - 1] + c[i + 1] + c[i - GH] + c[i + GH]) >> 1) - nx[i];
    nx[i] = clampi(v - (v >> 6), -32768, 32767);
  }
}
#endif
#ifdef ESP_PLATFORM
void wave_step(int16_t *nx, const int16_t *c, int n) { // 8 cells per iteration; halving before the sums keeps everything inside 16 bits
  alignas(16) static const int16_t K[16] = {2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1};
  const int16_t *l = c - 1, *r = c + 1, *u = c - GH, *d = c + GH, *ld = nx, *k = K;
  int m = n >> 3;
  asm volatile("ee.vld.128.ip q6, %[k], 16\n ee.vld.128.ip q7, %[k], 0\n"
               "1:\n ee.ld.128.usar.ip q0, %[l], 16\n ee.vld.128.ip q1, %[l], 0\n ee.src.q q0, q0, q1\n ee.ld.128.usar.ip q1, %[r], 16\n "
               "ee.vld.128.ip q2, %[r], 0\n ee.src.q q1, q1, q2\n"
               "ee.vld.128.ip q2, %[u], 16\n ee.vld.128.ip q3, %[d], 16\n ssai 2\n ee.vmul.s16 q0, q0, q6\n ee.vmul.s16 q1, q1, q6\n ee.vmul.s16 q2, "
               "q2, q6\n ee.vmul.s16 q3, q3, q6\n"
               "ee.vadds.s16 q0, q0, q1\n ee.vadds.s16 q2, q2, q3\n ee.vadds.s16 q0, q0, q2\n ee.vld.128.ip q4, %[n], 16\n ee.vsubs.s16 q0, q0, q4\n "
               "ssai 6\n ee.vmul.s16 q5, q0, q7\n ee.vsubs.s16 q0, q0, q5\n ee.vst.128.ip q0, %[o], 16\n addi %[m], %[m], -1\n bnez %[m], 1b\n"
               : [l] "+r"(l), [r] "+r"(r), [u] "+r"(u), [d] "+r"(d), [n] "+r"(ld), [o] "+r"(nx), [k] "+r"(k), [m] "+r"(m)
               :
               : "memory");
}
#endif

} // namespace cinema
