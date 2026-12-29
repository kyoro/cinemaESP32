// Column-major tiled 3D renderer. Every 8-pixel strip is rendered start to finish in internal SRAM:
//   heightfield ray march + mirrored march -> sky/clouds/panorama -> reflections -> water shading
//   -> 2x2 supersampled meshes -> depth-tested, depth-sorted splats -> bloom, tone curve, blue-noise dither.
#include "cinema/simd.h"
#include <algorithm>

namespace cinema {
#define R8(x)                                                                                                                                        \
  {                                                                                                                                                  \
    { x, x, x, x, x, x, x, x }                                                                                                                       \
  }
const V8 K_RES[7] = {R8(6128), R8(2032), R8(7936), R8(8064), R8(1), R8(128), {{0x00F8, 0x1F00, (int16_t)0xE000, 0, 0, 0, 0, 0}}};
const V8 K_DEI[6] = {R8(0x00F8), R8(0x0008), R8(0x1F00), R8(0x0100), R8(0x07E0), R8(0x0020)};
const V8 K_MASK = {{-1, -1, -1, 0, -1, -1, -1, 0}};
const V8 K_J8[4] = {{{0, 0, 0, 0, 1, 1, 1, 0}}, {{2, 2, 2, 0, 3, 3, 3, 0}}, {{4, 4, 4, 0, 5, 5, 5, 0}}, {{6, 6, 6, 0, 7, 7, 7, 0}}};
static uint8_t s_shadow[64 * 64]; // coarse copy of the cloud deck for ground shadows (kept in SRAM)

View view;
Prim prims;
Env env;
uint32_t g_prof[2][NPROF];
static float s_z[NSTEP], s_fz[NSTEP];
static uint16_t s_w[NSTEP];
static uint8_t s_m[NSTEP];
static int s_nstep;

const uint8_t *g_imp[48];
static float s_sin[256];
struct Ext {
  uint8_t lo, hi;
};
static Ext s_ext[NSPR][56];
static const uint8_t EXT0[3] = {0, 32, 48}; // first / last visible texel of every sprite column
void render_tables() {
  for (int i = 0; i < 256; i++) s_sin[i] = sinf(i * 6.2831853f / 256);
  for (int k = 0; k < NSPR; k++)
    for (int m = 0; m < 3; m++) {
      int n = 32 >> m;
      for (int x = 0; x < n; x++) {
        const uint16_t *t = g_com.spr[m] + (k * n + x) * n;
        int lo = 255, hi = 0;
        for (int y = 0; y < n; y++)
          if (t[y] >> 8 >= 4) {
            if (lo == 255) lo = y;
            hi = y;
          }
        s_ext[k][EXT0[m] + x] = {(uint8_t)lo, (uint8_t)hi};
      }
    }
  for (int v = 0; v < 64; v++)
    for (int u = 0; u < 64; u++) {
      int a = 0;
      for (int k = 0; k < 16; k++) a += g_com.cloud[(v * 4 + (k >> 2)) << 8 | (u * 4 + (k & 3))] >> 8;
      s_shadow[v << 6 | u] = a >> 4;
    }
  float z = 1.2f;
  for (int i = 0; i < NSTEP; i++) {
    s_z[i] = z;
    s_fz[i] = FOCAL / z;
    s_w[i] = (uint16_t)clampf(WK / z, 3, 65535);
    float dz = z * (z < 50 ? .029f : z < 120 ? .029f + (z - 50) * .00035f : .0535f);
    if (dz < .12f) dz = .12f; // beyond ~50 m a step is well below a pixel on flat ground
    int m = 0;
    while (m < MAP_MIPS - 1 && (.5f * (1 << m)) < dz * .60f && z < 430) m++;
    s_m[i] = m;
    if (z < 430) s_nstep = i + 1;
    z += dz;
  }
}

struct Cov {
  uint8_t d[SH];
}; // water depth code per row, 0 = not water
struct Lay {
  uint16_t r, g, b, t;
}; // premultiplied splat layer, t = transmittance (256 = clear)
struct alignas(16) Ctx {
  Px main[STW][SH];
  Px refl[STW][SH];
  Cov wat[STW];
  union {
    struct {
      uint32_t ssc[STW * 2][SH * 2];
      uint16_t ssw[STW * 2][SH * 2];
    };
    Lay lay[STW][SH];
  };
  alignas(16) Px line[SH + 8];
  Px fog;
  alignas(16) int16_t add[SH * 4];
  uint32_t order[MAXSTRIPSPL];
  int sya, syb;
};
static inline Ctx &ctx(int core) {
  static_assert(sizeof(Ctx) * 2 <= ARENA);
  return ((Ctx *)g_arena)[core];
}

static inline uint32_t spread(uint16_t c) { return (c | (uint32_t)c << 16) & 0x07E0F81F; }
static inline const Texel *tx(const Texel *m, int n2, int u, int v) { // n2 = log2 size
  int mask = (1 << n2) - 1;
  u &= mask;
  v &= mask;
  return m + ((((v >> 2) << (n2 - 2) | (u >> 2)) << 4) | (v & 3) << 2 | (u & 3));
}

struct ColDir {
  float dx, dz, len;
};

// ---------------------------------------------------------------- sky
struct SkyCol {
  float sx2;
  const uint32_t *p0, *p1;
  int pf;
  float ilen;
  float cu, cv;
};
static void sky_setup(SkyCol &s, const ColDir &d, int x) {
  float ex = x - view.sunx;
  s.sx2 = ex * ex;
  s.ilen = 1.f / d.len;
  float a = atan2f(d.dx, d.dz) * (PANO_W / 6.2831853f);
  if (a < 0) a += PANO_W;
  int i = (int)a;
  s.pf = (int)((a - i) * 256);
  i &= PANO_W - 1;
  s.p0 = env.pano + i * PANO_H;
  s.p1 = env.pano + ((i + 1) & (PANO_W - 1)) * PANO_H;
  s.cu = d.dx;
  s.cv = d.dz;
}
static inline uint32_t lerp8(uint32_t a, uint32_t b, uint32_t f) {
  uint32_t g = 256 - f;
  return (((a & 0xff00ff) * g + (b & 0xff00ff) * f) >> 8 & 0xff00ff) | (((a >> 8 & 0xff00ff) * g + (b >> 8 & 0xff00ff) * f) & 0xff00ff00);
}
static inline uint32_t cloud_at(const SkyCol &s, float inv) { // -> density<<16 | light
  int u = (int)((s.cu * inv + env.cloudU) * 65536.f), v = (int)((s.cv * inv + env.cloudV) * 65536.f);
  int fu = u >> 11 & 31, fv = v >> 11 & 31;
  u >>= 16;
  v >>= 16;
  const uint16_t *c = g_com.cloud;
  int r0 = (v & 255) << 8, r1 = ((v + 1) & 255) << 8;
  auto e = [](uint16_t q) { return (uint32_t)(q & 0xff00) << 8 | (q & 0xff); };
  uint32_t a = e(c[r0 | (u & 255)]) * (32 - fu) + e(c[r0 | ((u + 1) & 255)]) * fu,
           b = e(c[r1 | (u & 255)]) * (32 - fu) + e(c[r1 | ((u + 1) & 255)]) * fu;
  a = a >> 5 & 0xff00ff;
  b = b >> 5 & 0xff00ff;
  return (a * (32 - fv) + b * fv) >> 5 & 0xff00ff;
}
// The sky is smooth: evaluate gradient + glow + clouds on a 4x4 pixel lattice (in "pixels above horizon" space, shared by
// the mirror image) and expand it linearly; only the mountain panorama is sampled at full resolution.
static inline float cloud_inv(float up, int &amt) { // project onto the cloud deck; fades out towards the horizon
  if (up < 9) {
    amt = 0;
    return 0;
  }
  float inv = FOCAL * 30.f / (up + 22.f);
  float a = (up - 9) * .025f;
  amt = (int)(env.cloudAmt * 256 * (a > 1 ? 1 : a));
  return inv;
}
constexpr int KN = SH / 4 + 2;
constexpr int KNR = (KN + 3) & ~1; // row stride: PIE loads silently drop the low 4 address bits, so every row must start on 16 bytes
static_assert(sizeof(Knot) * KNR % 16 == 0 && sizeof(Px) * SH % 16 == 0 && SH * 2 % 16 == 0 && SH % 8 == 0);
static float s_cinv[SH / 4 + 4];
static int s_camt[SH / 4 + 4];
static void sky_rows() {
  for (int i = 0; i < SH / 4 + 4; i++) s_cinv[i] = cloud_inv(i * 4, s_camt[i]);
}
STAGE static void sky_knots(Knot *k, int n, float x) {
  float sx = (x - SW * .5f) * (1.f / FOCAL);
  SkyCol s;
  s.cu = view.fx + view.rx * sx;
  s.cv = view.fz + view.rz * sx;
  float ex = x - view.sunx;
  s.sx2 = ex * ex;
  for (int i = 0; i < n; i++) {
    float up = i * 4;
    const Px &a = env.sky[i < SKYN ? i : SKYN - 1];
    int r = a.r, g = a.g, bl = a.b;
    float dy = up - view.suny;
    int gi = (int)(env.glowAmp * 256.f * rcp(1.f + (s.sx2 + dy * dy) * env.glowK));
    const int am = s_camt[i];
    const float inv = s_cinv[i];
    if (am) {
      uint32_t cl = cloud_at(s, inv);
      int d = (int)(cl >> 16) * am >> 8, l = cl & 255;
      int lit = l + (gi >> 1);
      if (lit > 330) lit = 330;
      r += (env.cd.r + ((env.cl.r - env.cd.r) * lit >> 8) - r) * d >> 8;
      g += (env.cd.g + ((env.cl.g - env.cd.g) * lit >> 8) - g) * d >> 8;
      bl += (env.cd.b + ((env.cl.b - env.cd.b) * lit >> 8) - bl) * d >> 8;
      gi -= gi * d >> 10;
    }
    k[i].r = r + (env.glow.r * gi >> 8);
    k[i].g = g + (env.glow.g * gi >> 8);
    k[i].b = bl + (env.glow.b * gi >> 8);
    k[i].gl = gi;
  }
}
STAGE static void sky_line(Px *o, int n, const Knot *a, const Knot *b, int fx, const SkyCol &s, float frac, const V8 *w,
                           int i0) { // o[i] = sky at up = i + frac; nothing below i0 is visible
  alignas(16) Knot k[KNR];
  int kn = (n >> 2) + 1;
  knots_mix(k, a, b, fx, kn + 1);
  knots_expand(o, k, w, kn);
  int top = (int)(PANO_H * (1.f / s.ilen)) - 1;
  if (top > n) top = n;
  int row = (int)((PANO_H - .5f - frac * s.ilen) * 256), st = (int)(s.ilen * 256);
  const uint32_t *p0 = s.p0, *p1 = s.p1;
  const uint32_t pf = s.pf;
  const int gr = env.glow.r, gg = env.glow.g, gb = env.glow.b;
  int h4 = -1, hr = 0, hg = 0, hb = 0, vl = -9;
  uint32_t lo = 0, hi = 0;
  row -= i0 * st;
  for (int i = i0; i < top; i++, row -= st) {
    int v = row >> 8, fv = row & 255;
    if (v > PANO_H - 2) {
      v = PANO_H - 2;
      fv = 255;
    }
    if (v < 0) break;
    if (v != vl) {
      hi = v == vl - 1 ? lo : lerp8(p0[v + 1], p1[v + 1], pf);
      lo = lerp8(p0[v], p1[v], pf);
      vl = v;
    }
    const uint32_t p = lerp8(lo, hi, fv);
    int al = p >> 24;
    if (!al) {
      if (i > 3) break;
      continue;
    } // nothing floats above a ridge line
    if (h4 != i >> 2) {
      h4 = i >> 2;
      int g = k[h4].gl >> 2;
      hr = gr * g >> 10;
      hg = gg * g >> 10;
      hb = gb * g >> 10;
    }
    Px &d = o[i];
    if (al >= 254) {
      ((uint32_t *)&d)[0] = ((p & 255) * 16 + hr) | ((p >> 8 & 255) * 16 + hg) << 16;
      ((uint32_t *)&d)[1] = ((p >> 16 & 255) * 16 + hb) | 2u << 16;
      continue;
    }
    int q = 256 - al - (al >> 7);
    d.r = (d.r * q >> 8) + (p & 255) * 16 + (hr * al >> 8);
    d.g = (d.g * q >> 8) + (p >> 8 & 255) * 16 + (hg * al >> 8);
    d.b = (d.b * q >> 8) + (p >> 16 & 255) * 16 + (hb * al >> 8);
    if (al > 128) d.w = 2;
  }
}
// ---------------------------------------------------------------- terrain
struct Acc {
  int r, g, b;
};
static inline int fog_amt(int zi, float h) {
  if (zi > 511) zi = 511;
  int f = env.fogT[zi];
  if (h < env.mistTop) f += (int)(env.mistT[zi] * (1.f - (h > 0 ? h : 0) * env.mistInv));
  return f > 256 ? 256 : f;
}

struct TOut {
  float ytop;
  float acc[3];
  int wy0, wy1;
};
struct TSt {
  float ytop, a0, a1, a2, pr, pg, pb, ph;
  int pw, rlim, rbot, wy0, wy1;
  bool have, seen, prevWater, done;
  int k, hold;
  bool hop;
};
static void terrain_begin(TSt &s) { s = {(float)SH, 0, 0, 0, 0, 0, 0, 1, 0, -1, -1, SH, -1, false, false, false, false}; }
STAGE static void terrain_run(Ctx &c, Px *mp, Px *rp, uint8_t *wat, const ColDir &d, TSt &st, int k0, int k1) {
  int wy0 = st.wy0, wy1 = st.wy1;
  const float hor = view.hor, camy = view.y;
  float ytop = st.ytop;
  float acc[3] = {st.a0, st.a1, st.a2};
  float pr = st.pr, pg = st.pg, pb = st.pb, ph = st.ph;
  bool have = st.have;
  int pw = st.pw;
  bool seen = st.seen, prevWater = st.prevWater;
  int rlim = st.rlim, rbot = st.rbot;
  float X0 = view.x * (65536.f / env.cell), Z0 = view.z * (65536.f / env.cell), DX = d.dx * (65536.f / env.cell), DZ = d.dz * (65536.f / env.cell);
  const float hmaxd = camy - env.hmax;
  if (st.k > k0) k0 = st.k;
  int chk = k0;
  for (int k = k0; k < k1; k++) {
    float z = s_z[k], fz = s_fz[k];
    if (k >= chk) {
      chk = k + 8;
      float lim = hor + hmaxd * fz;
      if (lim >= ytop && (!seen || hor + (camy + env.hmax) * fz <= rbot)) {
        st.done = true;
        break;
      }
    }
    int U = (int)(X0 + DX * z), W = (int)(Z0 + DZ * z);
    int m = s_m[k];
    int u = ((U + 32768) >> m) - 32768, v = ((W + 32768) >> m) - 32768;
    int fu = u >> 11 & 31, fv = v >> 11 & 31;
    u >>= 16;
    v >>= 16;
    const Texel *M = env.map[m];
    int n2 = MAP_SHIFT - m;
    WORK(0, 1);
    const Texel *t00, *t10, *t01, *t11;
    if ((u & 3) != 3 && (v & 3) != 3) {
      t00 = tx(M, n2, u, v);
      t10 = t00 + 1;
      t01 = t00 + 4;
      t11 = t00 + 5;
    } else {
      t00 = tx(M, n2, u, v);
      t10 = tx(M, n2, u + 1, v);
      t01 = tx(M, n2, u, v + 1);
      t11 = tx(M, n2, u + 1, v + 1);
    }
    int h0 = t00->h * (32 - fu) + t10->h * fu, h1 = t01->h * (32 - fu) + t11->h * fu;
    float h = (h0 * (32 - fv) + h1 * fv) * (H_SCALE / 1024.f);
    int det = 0;
    if (z < 45 && h > 0) {
      det = g_com.detail[((W >> 14) & 63) << 6 | ((U >> 14) & 63)];
      det += g_com.detail[((W >> 16) & 63) << 6 | ((U >> 16) & 63)];
      float q = det * (1.f - z * (1.f / 45));
      det = (int)(q * env.detail);
      h += q * .0006f;
    }
    if (st.hop && h >= env.deepH) {
      st.hop = false;
      st.hold = 2;
      k -= 3;
      continue;
    } // the last long step reached the shore: go back and take the short ones
    st.hop = false;
    bool water = h < 0;
    float hs = water ? 0 : h;
    float y = hor + (camy - hs) * fz;
    bool vis = y < ytop, rvis = false;
    int ry = 0;
    if (water) {
      if (!prevWater) {
        rlim = (int)(hor + camy * fz) + 1;
        if (rlim > SH - 1) rlim = SH - 1;
        rbot = (int)hor - 1;
        seen = true;
      }
    } else if (seen) {
      float q = hor + (camy + h) * fz;
      ry = q > rlim ? rlim : (int)q;
      if (prevWater) rbot = (int)(hor + camy * fz) - 1;
      rvis = ry > rbot;
    }
    prevWater = water;
    const int kk = k;
    const bool deep = h < env.deepH;
    if (deep) {
      if (st.hold) st.hold--;
      else {
        k += 2;
        st.hop = true;
      }
    }
    st.k = k + 1; // the bed is invisible under deep water: longer steps, no texture
    if (!vis && !rvis) {
      have = false;
      ph = h;
      continue;
    }
    int cr = env.deep.r, cg = env.deep.g, cb = env.deep.b;
    if (!deep) {
      int w00 = (32 - fu) * (32 - fv) >> 5, w10 = fu * (32 - fv) >> 5, w01 = (32 - fu) * fv >> 5, w11 = 32 - w00 - w10 - w01;
      uint32_t s = spread(t00->c) * w00 + spread(t10->c) * w10 + spread(t01->c) * w01 + spread(t11->c) * w11;
      cb = (s & 0x3ff) * 132 >> 5, cr = (s >> 11 & 0x3ff) * 132 >> 5, cg = (s >> 21) * 65 >> 5;
      // drifting cloud shadows + micro detail
      int sh = 256 + det - (s_shadow[(((W >> 14) + env.shV) >> 5 & 63) << 6 | (((U >> 14) + env.shU) >> 5 & 63)] * env.shAmt >> 8);
      cr = cr * sh >> 8;
      cg = cg * sh >> 8;
      cb = cb * sh >> 8;
    }
    if (!water) {
      int f = fog_amt((int)z, h);
      cr += (c.fog.r - cr) * f >> 8;
      cg += (c.fog.g - cg) * f >> 8;
      cb += (c.fog.b - cb) * f >> 8;
    }
    if (vis) {
      float r1 = cr, g1 = cg, b1 = cb;
      float r0 = have ? pr : r1, g0 = have ? pg : g1, b0 = have ? pb : b1;
      float hA = have ? ph : h;
      int yt = (int)ytop;
      if (ytop == yt) yt--; // row currently being filled
      float yc = y < 0 ? 0 : y;
      int ye = (int)yc;
      float inv = rcp(ytop - y);
      uint16_t w1 = s_w[kk];
      int w0 = have ? pw : w1;
      if (ye >= yt) {
        float cv = ytop - yc;
        acc[0] += r1 * cv;
        acc[1] += g1 * cv;
        acc[2] += b1 * cv;
      } else {
        float cv = ytop - yt;
        if (yt < SH) {
          Px &o = mp[yt];
          o.r = acc[0] + r0 * cv;
          o.g = acc[1] + g0 * cv;
          o.b = acc[2] + b0 * cv;
          o.w = w0;
          if (hA < 0 || (water && !have)) {
            int q = (int)(-hA * 40) + 1;
            wat[yt] = q > 255 ? 255 : q < 1 ? 1 : q;
            if (yt > wy1) wy1 = yt;
            wy0 = yt;
          }
        }
        int n = yt - 1 - ye;
        if (n > 0) {
          float t = (ytop - (yt - .5f)) * inv;
          int fr = (int)((r0 + (r1 - r0) * t) * 256), fg = (int)((g0 + (g1 - g0) * t) * 256), fb = (int)((b0 + (b1 - b0) * t) * 256);
          int sr = (int)((r1 - r0) * inv * 256), sg = (int)((g1 - g0) * inv * 256), sb = (int)((b1 - b0) * inv * 256);
          int fw = (int)((w0 + (w1 - w0) * t) * 256), sw = (int)((w1 - w0) * inv * 256);
          Px *o = mp + yt - 1;
          if (water || hA < 0) {
            int hh = (int)((hA + (h - hA) * t) * -40960), hsx = (int)((h - hA) * inv * -40960);
            for (int j = 0, yy = yt - 1; j < n; j++, o--, yy--) {
              o->r = fr >> 8;
              o->g = fg >> 8;
              o->b = fb >> 8;
              o->w = fw >> 8;
              fr += sr;
              fg += sg;
              fb += sb;
              fw += sw;
              if (hh > 0) {
                int q = (hh >> 10) + 1;
                wat[yy] = q > 255 ? 255 : q;
                if (yy > wy1) wy1 = yy;
                wy0 = yy;
              }
              hh += hsx;
            }
          } else
            for (int j = 0; j < n; j++, o--) {
              o->r = fr >> 8;
              o->g = fg >> 8;
              o->b = fb >> 8;
              o->w = fw >> 8;
              fr += sr;
              fg += sg;
              fb += sb;
              fw += sw;
            }
        }
        cv = ye + 1 - yc;
        acc[0] = r1 * cv;
        acc[1] = g1 * cv;
        acc[2] = b1 * cv;
        if (water) {
          int q = (int)(-h * 40) + 1;
          wat[ye] = q > 255 ? 255 : q;
          wy0 = ye;
          if (ye > wy1) wy1 = ye;
        }
        mp[ye].w = w1;
      }
      ytop = yc;
      if (ytop <= 0 && !seen) {
        st.done = true;
        break;
      }
    }
    if (rvis) {
      uint16_t w = s_w[kk];
      for (int yy = rbot + 1; yy <= ry; yy++)
        if (yy >= 0) {
          Px &o = rp[yy];
          o.r = cr;
          o.g = cg;
          o.b = cb;
          o.w = w;
        }
      rbot = ry;
    }
    pr = cr;
    pg = cg;
    pb = cb;
    ph = h;
    pw = s_w[kk];
    have = vis;
  }
  st.ytop = ytop;
  st.a0 = acc[0];
  st.a1 = acc[1];
  st.a2 = acc[2];
  st.pr = pr;
  st.pg = pg;
  st.pb = pb;
  st.ph = ph;
  st.pw = pw;
  st.rlim = rlim;
  st.rbot = rbot;
  st.wy0 = wy0;
  st.wy1 = wy1;
  st.have = have;
  st.seen = seen;
  st.prevWater = prevWater;
}
static inline uint32_t avg16(uint32_t a, uint32_t b) { return (a & b) + (((a ^ b) & 0xFFFEFFFE) >> 1); }
STAGE static void sky_above(Px *mp, const TOut &t, const Px *line, int ih) { // line[ih - y] = sky at row y
  int yt = (int)t.ytop;
  if (yt >= SH) yt = SH - 1;
  if (yt < 0) return;
  float rest = t.ytop - yt;
  if (rest > 1) rest = 1;
  if (rest < 0) rest = 0;
  const uint32_t *l = (const uint32_t *)(line + (ih - yt > 0 ? ih - yt : 0));
  {
    const Px &o = *(const Px *)l;
    Px &m = mp[yt];
    m.r = t.acc[0] + o.r * rest;
    m.g = t.acc[1] + o.g * rest;
    m.b = t.acc[2] + o.b * rest;
    if (rest > .5f) m.w = o.w;
  }
  uint32_t *d = (uint32_t *)(mp + yt - 1);
  int below = yt - 1 - ih;
  int y = yt - 1;
  for (; below > 0 && y >= 0; below--, y--, d -= 2) {
    d[0] = ((const uint32_t *)line)[0];
    d[1] = ((const uint32_t *)line)[1];
  }
  if (y >= 0) {
    l = (const uint32_t *)(line + (ih - y));
    for (; y >= 0; y--, d -= 2, l += 2) {
      uint32_t a = l[0], b = l[1];
      d[0] = a;
      d[1] = b;
    }
  }
}

// ---------------------------------------------------------------- water
struct WRow {
  float z, k1, k2;
  int fine, F, fog, coarse;
};
static WRow s_wr[SH];
static float s_wo[4];
static void water_rows() {
  auto fr = [](float v) {
    v *= 1.f / 64;
    return (v - floorf(v)) * 64 * 65536;
  };
  s_wo[0] = fr(view.x * 7.2f + env.t * 5.6f);
  s_wo[1] = fr(view.z * 7.2f - env.t * 3.5f);
  s_wo[2] = fr(view.x * 2.08f - env.t * 1.76f);
  s_wo[3] = fr(view.z * 2.08f + env.t * 2.56f);
  for (int y = 0; y < SH; y++) {
    float dy = y + .5f - view.hor;
    if (dy < .6f) dy = .6f;
    WRow &w = s_wr[y];
    w.z = view.y * FOCAL / dy;
    w.k1 = w.z * 7.2f * 65536;
    w.k2 = w.z * 2.08f * 65536;
    if (w.k1 > 5e8f) w.k1 = 5e8f;
    float l = w.z * .012f;
    w.fine = l > 1 ? 0 : (int)(256 * (1 - l));
    w.coarse = w.z > 220 ? (int)(256 * 220 / w.z) : 256;
    float cs = 1 - dy * (1.f / FOCAL);
    w.F = (int)(256 * (.07f + .93f * cs * cs));
    w.fog = fog_amt((int)w.z, 0);
  }
}
STAGE static void water_column(Ctx &c, int xi, int x, const ColDir &d, int wy0, int wy1) {
  Px *mp = c.main[xi];
  const Px *rp = c.refl[xi];
  const uint8_t *wat = c.wat[xi].d;
  const int8_t *wv = g_com.wave;
  const float ddx = d.dx, ddz = d.dz;
  const int o0 = (int)s_wo[0], o1 = (int)s_wo[1], o2 = (int)s_wo[2], o3 = (int)s_wo[3];
  float ex = (x - view.sunx) * .016f;
  const int sunk = (int)(256.f / (1.f + ex * ex));
  int hor0 = (int)view.hor + 1;
  if (hor0 < 0) hor0 = 0;
  const int wave = (int)(env.wave * (1.f / 127) * 2 * FOCAL * 256);
  const int gr = env.glow.r, gg = env.glow.g, gb = env.glow.b;
  const Px deep = env.deep, fog = c.fog;
  struct RC {
    float zc, d2, p2, hi2, lo2, R, amp;
  } rc[6];
  int nr = 0;
  const float dd = ddx * ddx + ddz * ddz; // rings this column can touch; along the ray, distance^2 = (z - zc)^2 * dd + p2
  for (int i = 0; i < view.nring; i++) {
    const Ring &q = view.ring[i];
    float X = q.x - view.x, Z = q.z - view.z, zc = (X * ddx + Z * ddz) / dd, px = X - ddx * zc, pz = Z - ddz * zc, R = q.t * 4.2f, hi = R + 1.2f,
          lo = R - 7;
    RC c = {zc, dd, px * px + pz * pz, hi * hi, lo > 0 ? lo * lo : 1e-3f, R, q.amp * 16384 / (1 + R * .12f)};
    if (c.p2 < c.hi2) rc[nr++] = c;
  }
  for (int y = wy0; y <= wy1; y++) {
    int dep = wat[y];
    if (!dep) continue;
    WORK(1, 1);
    const WRow &w = s_wr[y];
    int a = o0 + (int)(ddx * w.k1), b = o1 + (int)(ddz * w.k1), a2 = o2 + (int)(ddx * w.k2), b2 = o3 + (int)(ddz * w.k2);
    const int8_t *n1 = wv + ((b >> 10 & 0xFC0 | a >> 16 & 63) << 1), *n2 = wv + ((b2 >> 10 & 0xFC0 | a2 >> 16 & 63) << 1);
    int n10 = n1[0], ny = (n1[1] * w.fine + n2[1] * 333) * w.coarse >> 16, nx = (n10 * w.fine + n2[0] * 256) >> 8;
    if (nr && w.z < 90) {
      int ring = 0;
      for (int i = 0; i < nr; i++) {
        const RC &r = rc[i];
        const float dz = w.z - r.zc, q2 = dz * dz * r.d2 + r.p2;
        if (q2 > r.hi2 || q2 < r.lo2) continue;
        const float q = q2 * rsq(q2), ph = q - r.R, am = r.amp * (ph > 0 ? 1 - ph * .83f : 1 + ph * .142f);
        ring += (int)(am * s_sin[(int)(ph * (3.f * 256 / 6.2831853f) + 1024) & 255]);
      }
      ny += ring * 190 >> 14;
      nx += ring * 60 >> 14;
    }
    int off = ny * wave >> 8;
    if (off > 26) off = 26;
    if (off < -26) off = -26;
    int ry = y + off;
    if (ry < hor0) ry = hor0 + ((hor0 - ry) >> 1);
    if (ry > SH - 2) ry = SH - 2;
    const uint32_t *rf = (const uint32_t *)(rp + ry);
    uint32_t rg = avg16(rf[0], rf[2]);
    int rb = (int)((rf[1] & 0xffff) + (rf[3] & 0xffff)) >> 1;
    int F = w.F - (ny >> 2);
    if (F > 256) F = 256;
    if (F < 0) F = 0;
    int tr = env.trans[dep], it = 256 - tr;
    Px &o = mp[y];
    int r = o.r * tr + deep.r * it >> 8, g = o.g * tr + deep.g * it >> 8, bl = o.b * tr + deep.b * it >> 8;
    r += ((int)(rg & 0xffff) - r) * F >> 8;
    g += ((int)(rg >> 16) - g) * F >> 8;
    bl += (rb - bl) * F >> 8;
    int sp = (nx * 3 >> 2) + ny - 92;
    if (sp > 0) {
      sp = sp * sunk >> 4;
      r += gr * sp >> 8;
      g += gg * sp >> 8;
      bl += gb * sp >> 8;
    }
    if (dep < 12) {
      int f = (12 - dep) * (10 + (n10 >> 4)) >> 1;
      if (f > 0) {
        r += (env.foam.r - r) * f >> 8;
        g += (env.foam.g - g) * f >> 8;
        bl += (env.foam.b - bl) * f >> 8;
      }
    }
    int f = w.fog;
    r += (fog.r - r) * f >> 8;
    g += (fog.g - g) * f >> 8;
    bl += (fog.b - bl) * f >> 8;
    ((uint32_t *)&o)[0] = (uint32_t)r | (uint32_t)g << 16;
    o.b = bl;
  }
}

// ---------------------------------------------------------------- triangles
static inline int iceil(float v) { return (int)(v + 1023.9999f) - 1023; } // v > -1023
struct Grad {
  int w, r, g, l;
}; // steps per sample row
STAGE static void span(uint16_t *zp, uint32_t *cp, int n, int w, int r, int g, int l, const Grad &d) {
  for (; n > 0; n--, zp++, cp++, w += d.w, r += d.r, g += d.g, l += d.l) {
    const int ww = w >> 12;
    if (ww > *zp) *zp = ww, *cp = (uint32_t)(r >> 16) << 20 | (uint32_t)(g >> 16) << 10 | l >> 16;
  }
}
// Inside a large triangle all four samples of a pixel get the same colour and depth: half the work, and the resolve sees it at once.
// Red and luminance-blue share a word (10.6 bits each) so that everything the loop touches stays in registers.
struct Block {
  uint32_t *z, *c;
  int n, w;
  uint32_t rl;
  int g, dw;
  uint32_t drl;
  int dg;
};
STAGE static void blocks(const Block &b) {
  constexpr int ZS = SH * 2 / 2, CS = SH * 2; // to the next sample column, in words
  uint32_t *z = b.z, *c0 = b.c, *c1 = c0 + CS, *const e = z + b.n;
  uint32_t rl = b.rl;
  int w = b.w, g = b.g;
  const int dw = b.dw, dg = b.dg;
  const uint32_t drl = b.drl;
  for (; z < e; z++, c0 += 2, c1 += 2, w += dw, rl += drl, g += dg) {
    const uint32_t ww = (uint32_t)w >> 12, p = z[0], q = z[ZS];
    if (p == q && p >> 16 == (p & 0xffff)) { // the usual case: untouched, or inside another triangle
      if (ww <= p >> 16) continue;
      const uint32_t v = rl >> 22 << 20 | (uint32_t)(g >> 16) << 10 | (rl >> 6 & 1023);
      z[0] = z[ZS] = ww << 16 | ww;
      c0[0] = v, c0[1] = v, c1[0] = v, c1[1] = v;
      continue;
    }
    const uint32_t v = rl >> 22 << 20 | (uint32_t)(g >> 16) << 10 | (rl >> 6 & 1023);
    if (ww > (p & 0xffff)) ((uint16_t *)z)[0] = ww, c0[0] = v;
    if (ww > p >> 16) ((uint16_t *)z)[1] = ww, c0[1] = v;
    if (ww > (q & 0xffff)) ((uint16_t *)(z + ZS))[0] = ww, c1[0] = v;
    if (ww > q >> 16) ((uint16_t *)(z + ZS))[1] = ww, c1[1] = v;
  }
}
template <int S, bool R> STAGE static void tri(Ctx &c, const TRec &t, float ox, int cy0, int cy1) {
  WORK(2, 1);
  int iay = t.y[0], iby = t.y[1], icy = t.y[2];
  {
    int mn = iay < iby ? iay : iby, mx = iay > iby ? iay : iby;
    if (icy < mn) mn = icy;
    if (icy > mx) mx = icy;
    if (mx < cy0 * 16 || mn > cy1 * 16) return;
  }
  constexpr float Q = S / 16.f;
  const float o_ = ox * S;
  float ax = t.x[0] * Q - o_, bx = t.x[1] * Q - o_, cx = t.x[2] * Q - o_, ay = iay * Q, by = iby * Q, cy = icy * Q;
  float e1x = bx - ax, e1y = by - ay, e2x = cx - ax, e2y = cy - ay, det = e1x * e2y - e2x * e1y;
  if (det > -.02f && det < .02f) return;
  float X0 = ax, Y0 = ay, X1 = bx, Y1 = by, X2 = cx, Y2 = cy;
  auto sw = [](float &a, float &b) {
    float t = a;
    a = b;
    b = t;
  };
  if (X0 > X1) {
    sw(X0, X1);
    sw(Y0, Y1);
  }
  if (X1 > X2) {
    sw(X1, X2);
    sw(Y1, Y2);
  }
  if (X0 > X1) {
    sw(X0, X1);
    sw(Y0, Y1);
  }
  int xs = X0 <= .5f ? 0 : iceil(X0 - .5f), xe = X2 >= STW * S ? STW * S - 1 : iceil(X2 - .5f) - 1;
  if (g_cs == 2) {
    while (xs <= xe && ((xs >> (S - 1)) & 1) != g_c0) xs++;
  }
  if (xs > xe) return;
  const bool sx1 = xs + .5f < X1;
  const bool tiny = det < 16 && det > -16;
  const float id = tiny ? 0 : rcp(det), px = xs + .5f, sl = (Y2 - Y0) * rcp(X2 - X0), s1 = sx1 ? (Y1 - Y0) * rcp(X1 - X0) : 0,
              s2 = xe + .5f >= X1 && X2 > X1 ? (Y2 - Y1) * rcp(X2 - X1) : 0;
  const int lo = cy0 * S, hi_ = cy1 * S;
  const float gx1 = e2y * id, gx2 = -e1y * id, gy1 = -e2x * id, gy2 = e1x * id;
  const uint32_t ca = t.c[0], cb = t.c[1], cd = t.c[2];
  int ar = ca >> 20, ag = ca >> 10 & 1023, al = ca & 1023;
  if (tiny) {
    auto avg = [](uint32_t a, uint32_t b, uint32_t d) { return (a * 2 + b + d) >> 2; };
    ar = avg(ar, cb >> 20, cd >> 20);
    ag = avg(ag, cb >> 10 & 1023, cd >> 10 & 1023);
    al = avg(al, cb & 1023, cd & 1023);
  } // a few samples: one colour and depth
  // Everything below walks the columns with integer differences. Samples lie inside the triangle, so values stay in the range of its
  // vertices even where an intermediate product wraps; slivers with absurd gradients are drawn flat.
  const float dx = px - ax, dy = .5f + (int)ay - ay;
  const int yr = (int)ay;
  typedef uint32_t U;
  auto grad = [&](float a, float d1, float d2, float lim, float k, int &v, int &vx, int &vy) {
    float x = d1 * gx1 + d2 * gx2, y = d1 * gy1 + d2 * gy2;
    if (!(x < lim && x > -lim && y < lim && y > -lim)) {
      v = (int)((a + (d1 + d2) * .333f) * k);
      vx = vy = 0;
      return;
    }
    float q = (a + x * dx + y * dy) * k;
    v = (int)clampf(q, -2.1e9f, 2.1e9f);
    vx = (int)(x * k);
    vy = (int)(y * k);
  };
  int w_, wsx, wsy, r_ = ar << 16, g_ = ag << 16, l_ = al << 16, rsx = 0, gsx = 0, lsx = 0, rs = 0, gs = 0, ls = 0;
  if (tiny) {
    w_ = ((t.w[0] * 2 + t.w[1] + t.w[2]) >> 2) << 12;
    wsx = wsy = 0;
  } else grad(t.w[0], (int)t.w[1] - t.w[0], (int)t.w[2] - t.w[0], 4000, 4096, w_, wsx, wsy);
  const bool flat = tiny || (ca == cb && ca == cd);
  if (!flat) {
    grad(ar + .5f, (int)(cb >> 20) - ar, (int)(cd >> 20) - ar, 500, 65536, r_, rsx, rs);
    grad(ag + .5f, (int)(cb >> 10 & 1023) - ag, (int)(cd >> 10 & 1023) - ag, 500, 65536, g_, gsx, gs);
    grad(al + .5f, (int)(cb & 1023) - al, (int)(cd & 1023) - al, 500, 65536, l_, lsx, ls);
  }
  auto fx = [](float v) { return (int)(clampf(v, -8000, 8000) * 65536); };
  const int xm = X1 >= STW * S ? STW * S : iceil(X1 - .5f); // first column past the middle vertex
  int ea = fx(Y0 + (px - X0) * sl), eas = fx(sl), eb = fx(sx1 ? Y0 + (px - X0) * s1 : Y1 + (px - X1) * s2), ebs = fx(sx1 ? s1 : s2);
  bool second = !sx1;
  auto lim = [](float v) { return v < 1500 && v > -1500; };
  const bool safe = lim(X0) && lim(X2) && lim(ay) && lim(by) && lim(cy); // far off-screen corners lose float precision: check those per column
  for (int x = xs;;) {
    int y0 = ea < eb ? ea : eb, y1 = ea < eb ? eb : ea, ys = (y0 + 32768) >> 16, ye = (y1 + 32768) >> 16;
    if (ys < lo) ys = lo;
    if (ye > hi_) ye = hi_;
    int n = ye - ys;
    if (!R && n > 0) WORK(4, n);
    if (!R && safe && n >= 12 && !(x & 1) && x < xe && (second || x + 1 < xm)) {
      const int fa = (int)((U)ea + (U)eas), fb = (int)((U)eb + (U)ebs);
      int t0 = ((fa < fb ? fa : fb) + 32768) >> 16, t1 = ((fa < fb ? fb : fa) + 32768) >> 16;
      if (t0 < lo) t0 = lo;
      if (t1 > hi_) t1 = hi_;
      const int m0 = ((ys > t0 ? ys : t0) + 1) & ~1, m1 = (ye < t1 ? ye : t1) & ~1;
      if (m1 - m0 >= 8) {
        const Grad d = {wsy, rs, gs, ls};
        auto part = [&](int col, int a, int b) {
          const U q = a - yr, k = col - x;
          if (b > a)
            span(c.ssw[col] + a, c.ssc[col] + a, b - a, (int)((U)w_ + (U)wsx * k + (U)wsy * q), (int)((U)r_ + (U)rsx * k + (U)rs * q),
                 (int)((U)g_ + (U)gsx * k + (U)gs * q), (int)((U)l_ + (U)lsx * k + (U)ls * q), d);
        };
        part(x, ys, m0), part(x, m1, ye), part(x + 1, t0, m0), part(x + 1, m1, t1);
        const U q = m0 - yr;
        const int w = (int)((U)w_ + (U)(wsx >> 1) + (U)wsy * q), r = (int)((U)r_ + (U)(rsx >> 1) + (U)rs * q),
                  g = (int)((U)g_ + (U)(gsx >> 1) + (U)gs * q), l = (int)((U)l_ + (U)(lsx >> 1) + (U)ls * q);
        blocks({(uint32_t *)(c.ssw[x] + m0), c.ssc[x] + m0, (m1 - m0) >> 1, w, (U)(r >> 10) << 16 | (U)((l >> 10) & 0xffff), g, wsy * 2,
                ((U)(rs >> 9) << 16) + (U)(ls >> 9), gs * 2});
        n = 0, x++;
        ea = fa, eb = fb, w_ = (int)((U)w_ + (U)wsx);
        if (!flat) r_ = (int)((U)r_ + (U)rsx), g_ = (int)((U)g_ + (U)gsx), l_ = (int)((U)l_ + (U)lsx);
      }
    }
    if (n > 0) {
      const int q_ = ys - yr;
      int w = (int)((U)w_ + (U)wsy * (U)q_);
      if (!safe) {
        if (w < 4096) w = 4096;
        else if (w > 65000 << 12) w = 65000 << 12;
        if (n > 1) {
          const int e = (int)((U)w + (U)wsy * (U)(n - 1));
          if (e < 0 || e > 65400 << 12) n = 1;
        }
      }
      int r = r_, g = g_, l = l_, rt = rs, gt = gs, lt = ls;
      if (!flat) {
        r = (int)((U)r + (U)rs * (U)q_);
        g = (int)((U)g + (U)gs * (U)q_);
        l = (int)((U)l + (U)ls * (U)q_);
        if (!safe) {
          const U m = n - 1;
          if (((U)r | (U)g | (U)l | ((U)r + (U)rs * m) | ((U)g + (U)gs * m) | ((U)l + (U)ls * m)) >> 26) {
            r = ar << 16;
            g = ag << 16;
            l = al << 16;
            rt = gt = lt = 0;
          }
        }
      }
      if (R) {
        Px *o = c.refl[x] + ys;
        for (int i = 0; i < n; i++, o++) {
          int ww = w >> 12;
          if (ww > o->w) {
            o->w = ww;
            o->r = r >> 13;
            o->g = g >> 13;
            o->b = l >> 13;
          }
          w += wsy;
          r += rt;
          g += gt;
          l += lt;
        }
      } else { // colour and depth advance once per pair of vertical sub-samples; both are written with single 32-bit stores
        uint16_t *zp = c.ssw[x] + ys;
        uint32_t *cp = c.ssc[x] + ys;
        auto one = [&] {
          int ww = w >> 12;
          if (ww > *zp) {
            *zp = ww;
            *cp = (uint32_t)(r >> 16) << 20 | (uint32_t)(g >> 16) << 10 | l >> 16;
          }
          zp++;
          cp++;
          w += wsy;
          r += rt;
          g += gt;
          l += lt;
        };
        if (ys & 1) {
          one();
          n--;
        }
        int m = n >> 1;
        const int w2 = wsy * 2, r2 = rt * 2, g2 = gt * 2, l2 = lt * 2;
        uint32_t *z2 = (uint32_t *)zp;
        for (int i = 0; i < m; i++, z2++, cp += 2) {
          const uint32_t ww = (uint32_t)w >> 12, zz = *z2;
          const bool a = ww > (zz & 0xffff), b = ww > zz >> 16;
          if (a | b) {
            const uint32_t q = (uint32_t)(r >> 16) << 20 | (uint32_t)(g >> 16) << 10 | l >> 16;
            if (a & b) {
              *z2 = ww << 16 | ww;
              cp[0] = q;
              cp[1] = q;
            } else if (a) {
              *(uint16_t *)z2 = ww;
              cp[0] = q;
            } else {
              ((uint16_t *)z2)[1] = ww;
              cp[1] = q;
            }
          }
          w += w2;
          r += r2;
          g += g2;
          l += l2;
        }
        zp = (uint16_t *)z2;
        if (n & 1) one();
      }
    }
    const int k = g_cs == 1 || (S == 2 && !(x & 1)) ? 1 : S == 2 ? 3 : 2;
    x += k;
    if (x > xe) break;
    ea = (int)((U)ea + (U)eas * k);
    if (!second && x >= xm) {
      second = true;
      eb = fx(Y1 + (x + .5f - X1) * s2);
      ebs = fx(s2);
    } else eb = (int)((U)eb + (U)ebs * k);
    w_ = (int)((U)w_ + (U)wsx * k);
    if (!flat) {
      r_ = (int)((U)r_ + (U)rsx * k);
      g_ = (int)((U)g_ + (U)gsx * k);
      l_ = (int)((U)l_ + (U)lsx * k);
    }
  }
}

// ---------------------------------------------------------------- splats
// Sorted near to far and composited "under" what is already there, so hidden foliage costs only a test.
static int16_t s_lo[2][STW], s_hi[2][STW]; // per core and column: rows outside [lo, hi] are already opaque
template <bool R> STAGE static void splat(int core, Lay (*lay)[SH], const Px (*zb)[SH], const Splat &s, int x0, int ymin, int ymax) {
  float rr = s.rad * (1.f / 16), cx = s.x * (1.f / 8) - x0;
  float cy = R ? view.yr0 + view.yr1 * s.w - s.y * (1.f / 8) : s.y * (1.f / 8);
  if (cy + rr < ymin || cy - rr > ymax) return;
  int al = s.a;
  if (rr < .75f) {
    al = (int)(al * (rr * rr) * 1.78f);
    rr = .75f;
  }
  int xa = (int)(cx - rr + 64.5f) - 64, xb = (int)(cx + rr + 63.5f) - 64, ya = (int)(cy - rr + 256.5f) - 256, yb = (int)(cy + rr + 255.5f) - 256;
  if (xa < 0) xa = 0;
  if (xb > STW - 1) xb = STW - 1;
  if (ya < ymin) ya = ymin;
  if (yb > ymax) yb = ymax;
  if (g_cs == 2 && ((xa ^ g_c0) & 1)) xa++;
  if (xa > xb || ya > yb) return;
  int ls, n;
  const uint16_t *T;
  const Ext *X;
  if (s.sprite < NSPR) {
    int m = rr > 11 ? 0 : rr > 3 ? 1 : 2;
    ls = 5 - m;
    n = 32 >> m;
    T = g_com.spr[m] + (s.sprite << (2 * ls));
    X = s_ext[s.sprite] + EXT0[m];
  } else {
    const uint8_t *b = g_imp[s.sprite - NSPR];
    T = (const uint16_t *)(b + IMP_EXT * 2);
    X = (const Ext *)b;
    if (rr > 19) {
      ls = 6;
      n = 64;
    } else if (rr > 9) {
      ls = 5;
      n = 32;
      T += 4096;
      X += 64;
    } else {
      ls = 4;
      n = 16;
      T += 5120;
      X += 96;
    }
  }
  float st = n * 32768.f * rcp(rr);
  int us = (int)st, u = (int)((xa + .5f - cx + rr) * st), v0 = (int)((R ? (cy + rr - ya - .5f) : (ya + .5f - cy + rr)) * st);
  int vs = R ? -us : us;
  const unsigned lim = n << 16;
  if (u < 0) u = 0;
  {
    int cnt = yb - ya + 1;
    if (!R) {
      while (cnt > 0 && (unsigned)(v0 + vs * (cnt - 1)) >= lim) cnt--;
      if (v0 < 0) v0 = 0;
    } else {
      while (cnt > 0 && (unsigned)(v0 + vs * (cnt - 1)) >= lim) cnt--;
      if ((unsigned)v0 >= lim) v0 = lim - 1;
    }
    if (cnt <= 0) return;
    yb = ya + cnt - 1;
  }
  const int cr = s.r * s.gain, cg = s.g * s.gain, cb = s.b * s.gain, sw = s.w, add = s.add, bias = add ? 0 : 26;
  const int cnt = yb - ya + 1;
  const float ik = rcp(us);
  const int ux = us * g_cs;
  for (int x = xa; x <= xb; x += g_cs, u += ux) {
    if ((unsigned)u >= lim) break;
    const Ext e = X[u >> 16];
    if (e.lo > e.hi) continue;
    int i0 = (int)((R ? v0 - (e.hi + 1) * 65536 : e.lo * 65536 - v0) * ik), i1 = (int)((R ? v0 - e.lo * 65536 : (e.hi + 1) * 65536 - v0) * ik) + 1;
    if (i0 < 0) i0 = 0;
    if (i1 > cnt) i1 = cnt;
    Lay *const L = lay[x];
    int y0 = ya + i0, y1 = ya + i1;
    int16_t &lo = s_lo[core][x], &hi = s_hi[core][x]; // rows [y0, y1)
    if (y0 <= lo) {
      y0 = lo;
      while (y0 < y1 && !L[y0].t) y0++;
      lo = y0;
    }
    if (y1 > hi) {
      y1 = hi + 1;
      while (y1 > y0 && !L[y1 - 1].t) y1--;
      hi = y1 > y0 ? y1 - 1 : hi;
    }
    if (y0 >= y1) continue;
    const uint16_t *t = T + ((u >> 16) << ls);
    Lay *o = L + y0;
    const Px *z = zb[x] + y0;
    int v = v0 + vs * (y0 - ya);
    const int m = y1 - y0;
    WORK(3, m);
    for (int i = 0; i < m; i++, o++, z++, v += vs) {
      int tt = o->t;
      if (!tt) continue;
      if (sw <= z->w) continue;
      int q = t[v >> 16], a = (q >> 8) * al >> 8;
      if (a < 4) continue;
      int k = a * tt >> 8, kl = add ? k : k * ((q & 255) + bias) >> 8;
      o->r += cr * kl >> 8;
      o->g += cg * kl >> 8;
      o->b += cb * kl >> 8;
      if (!add) {
        tt -= k + (k >> 7);
        o->t = tt < 6 ? 0 : tt;
      }
    }
  }
}
STAGE static void lay_clear(Ctx &c, int core, int a, int b) {
  for (int i = 0; i < STW; i++) {
    s_lo[core][i] = a;
    s_hi[core][i] = b;
  }
  for (int i = g_c0; i < STW; i += g_cs) {
    uint32_t *p = (uint32_t *)(c.lay[i] + a);
    for (int y = a; y <= b; y++, p += 2) {
      p[0] = 0;
      p[1] = 256u << 16;
    }
  }
}
STAGE static void lay_over(Ctx &c, Px (*dst)[SH], int a, int b) {
  for (int i = g_c0; i < STW; i += g_cs) {
    const Lay *l = c.lay[i] + a;
    Px *d = dst[i] + a;
    for (int y = a; y <= b; y++, l++, d++) {
      int t = l->t;
      if (t == 256) {
        if (((const uint32_t *)l)[0] | l->b) {
          d->r += l->r;
          d->g += l->g;
          d->b += l->b;
        }
        continue;
      }
      if (!t) {
        ((uint32_t *)d)[0] = ((const uint32_t *)l)[0];
        d->b = l->b;
        continue;
      }
      d->r = (d->r * t >> 8) + l->r;
      d->g = (d->g * t >> 8) + l->g;
      d->b = (d->b * t >> 8) + l->b;
    }
  }
}

// ---------------------------------------------------------------- strip
static uint16_t *s_fb;
static inline const Splat &splat_at(uint32_t o) { return ((const Splat *)prims.pool[o >> 15 & 1].c)[o & 0x7fff]; }
STAGE static int gather_splats(Ctx &c, int job) { // collect this strip's splats and sort them near to far (w = K/z descending)
  int n = 0, a = SH, b = -1;
  for (int q = 0; q < 2; q++)
    bin_each<Splat>(prims.pool[q], prims.spl[q][job], [&](const Splat &s) {
      if (n >= MAXSTRIPSPL) {
        TOO_BIG("splats in a strip", n);
        return;
      }
      int r = (s.rad >> 4) + 1, y = s.y >> 3;
      if (y - r < a) a = y - r;
      if (y + r > b) b = y + r;
      c.order[n++] = (uint32_t)(65535 - s.w) << 16 | q << 15 | (uint32_t)(&s - (const Splat *)prims.pool[q].c);
    });
  c.sya = a;
  c.syb = b;
  std::sort(c.order, c.order + n);
  return n;
}
STAGE static void msaa_resolve(Ctx &c, int a, int b) {
  for (int i = g_c0; i < STW; i += g_cs) {
    const uint32_t *z0 = (const uint32_t *)c.ssw[i * 2] + a, *z1 = (const uint32_t *)c.ssw[i * 2 + 1] + a;
    for (int y = a; y <= b; y++, z0++, z1++) {
      if (!(*z0 | *z1)) continue;
      Px &o = c.main[i][y];
      const uint16_t *zs[2] = {(const uint16_t *)z0, (const uint16_t *)z1};
      const uint32_t *cs[2] = {c.ssc[i * 2] + y * 2, c.ssc[i * 2 + 1] + y * 2};
      if (*z0 == *z1 && zs[0][0] == zs[0][1] && cs[0][0] == cs[0][1] && cs[0][0] == cs[1][0] && cs[0][0] == cs[1][1]) { // inside a triangle
        const uint32_t q = cs[0][0];
        if (zs[0][0] > o.w) o = {(uint16_t)((q >> 20) * 8), (uint16_t)((q >> 10 & 1023) * 8), (uint16_t)((q & 1023) * 8), zs[0][0]};
        continue;
      }
      uint32_t rbs = 0, gg = 0, w = 0;
      int n = 0;
      for (int k = 0; k < 4; k++) {
        uint32_t zv = zs[k >> 1][k & 1];
        if (zv > o.w) {
          uint32_t q = cs[k >> 1][k & 1];
          rbs += (q >> 20) << 16 | (q & 1023);
          gg += q >> 10 & 1023;
          w = zv;
          n++;
        }
      }
      if (!n) continue;
      int k = 4 - n;
      o.r = (o.r * k + (rbs >> 16) * 8) >> 2;
      o.g = (o.g * k + gg * 8) >> 2;
      o.b = (o.b * k + (rbs & 0xffff) * 8) >> 2;
      if (n >= 2) o.w = w;
    }
  }
}
STAGE static void bright_pass(const Ctx &c, int job) {
  for (int j = 0; j < BH; j++) {
    int r = 0, g = 0, b = 0;
    for (int i = g_cs == 2 ? g_c0 : 0; i < STW; i += 2)
      for (int y = j * 8 + (i >> 1 & 1); y < j * 8 + 8; y += 2) {
        const Px &p = c.main[i][y];
        int m = p.r > p.g ? p.r : p.g;
        if (p.b > m) m = p.b;
        m -= 3000;
        if (m > 0) {
          if (m > 6000) m = 6000;
          r += (p.r > 16000 ? 16000 : p.r) * m >> 12;
          g += (p.g > 16000 ? 16000 : p.g) * m >> 12;
          b += (p.b > 16000 ? 16000 : p.b) * m >> 12;
        }
      }
    env.bright[job][j][0] = r >> 4;
    env.bright[job][j][1] = g >> 4;
    env.bright[job][j][2] = b >> 4;
  }
}
static void strip(int job, int core) {
  uint32_t lap_ = cyc();
  Ctx &c = ctx(core);
  int x0 = job * STW;
  float ex = x0 + 3.5f - view.sunx;
  float gl = env.glowAmp * .8f / (1 + ex * ex * env.glowK * .6f);
  c.fog = {(uint16_t)(env.fog.r + env.glow.r * gl), (uint16_t)(env.fog.g + env.glow.g * gl), (uint16_t)(env.fog.b + env.glow.b * gl), 0};
  ColDir cd[STW];
  TOut to[STW];
  int ay0 = SH, ay1 = -1;
  const int ih = (int)floorf(view.hor - .5f);
  const float frac = view.hor - .5f - ih;
  memset(c.wat, 0, sizeof c.wat);
  const int rh = clampi((int)view.hor - 1, 0, SH - 1);
  for (int i = g_c0; i < STW; i += g_cs) memset(c.refl[i] + rh, 0, (SH - rh) * sizeof(Px));
  auto dir = [&](int px) {
    float s = (px + .5f - SW * .5f) * (1.f / FOCAL);
    return ColDir{view.fx + view.rx * s, view.fz + view.rz * s, sqrtf(1 + s * s)};
  };
  for (int i = 0; i < STW; i++) cd[i] = dir(x0 + i);
  {
    TSt ts[STW];
    for (int i = g_c0; i < STW; i += g_cs) terrain_begin(ts[i]);
    for (int k = view.k0; k < s_nstep; k += 24) {
      bool any = false;
      int e = k + 24 < s_nstep ? k + 24 : s_nstep;
      for (int i = g_c0; i < STW; i += g_cs)
        if (!ts[i].done) {
          terrain_run(c, c.main[i], c.refl[i], c.wat[i].d, cd[i], ts[i], k, e);
          any = true;
        }
      if (!any) break;
    }
    for (int i = g_c0; i < STW; i += g_cs) {
      const TSt &t = ts[i];
      to[i] = {t.ytop, {t.a0, t.a1, t.a2}, t.wy0, t.wy1};
    }
  }
  for (int i = g_c0; i < STW; i += g_cs)
    if (to[i].wy1 >= 0) {
      if (to[i].wy0 < ay0) ay0 = to[i].wy0;
      if (to[i].wy1 > ay1) ay1 = to[i].wy1;
    }
  LAP(0);
  int ra = clampi(ay0 - 27, clampi(ih, 0, SH - 1), SH - 1), rb = clampi(ay1 + 28, 0, SH - 1);
  int nl = ih + 1;
  if (ay1 >= 0 && rb - ih + 1 > nl) nl = rb - ih + 1;
  if (nl > SH) nl = SH;
  if (nl > 0) {
    alignas(16) Knot kn[3][KNR];
    V8 wt[2];
    {
      int fr = (int)(frac * 4);
      for (int j = 0; j < 4; j++)
        for (int q = 0; q < 4; q++) wt[j >> 1].v[(j & 1) * 4 + q] = q == 3 ? 0 : j * 4 + fr;
    }
    int n = (nl >> 2) + 2;
    if (n > KN) n = KN;
    for (int i = 0; i < 3; i++) sky_knots(kn[i], n, x0 + i * 4);
    for (int i = g_c0; i < STW; i += g_cs) {
      SkyCol sk;
      sky_setup(sk, cd[i], x0 + i);
      sky_line(c.line, nl, kn[i >> 2], kn[(i >> 2) + 1], i & 3, sk, frac, wt, to[i].wy1 >= 0 || ih - to[i].ytop < 5 ? 0 : ih - to[i].ytop - 4);
      sky_above(c.main[i], to[i], c.line, ih);
      if (to[i].wy1 >= 0) {
        int k = ra - ih - 1;
        if (k < 0) k = 0;
        Px *rp = c.refl[i] + ra;
        for (int y = ra; y <= rb; y++, rp++) {
          if (!rp->w) *rp = c.line[k];
          if (k < nl - 1) k++;
        }
      }
    }
  } else
    for (int i = g_c0; i < STW; i += g_cs) {
      Px z = c.fog;
      c.line[0] = z;
      sky_above(c.main[i], to[i], c.line, ih);
    }
  LAP(1);
  const int nspl = gather_splats(c, job);
  if (ay1 >= 0) {
    for (int pr = 0; pr < 2; pr++) bin_each<TRec>(prims.pool[pr], prims.tri[pr][1][job], [&](const TRec &t) { tri<1, true>(c, t, x0, ra, rb + 1); });
    if (nspl) {
      lay_clear(c, core, ra, rb);
      for (int n = 0; n < nspl; n++) {
        const Splat &s = splat_at(c.order[n]);
        if (!s.norefl) splat<true>(core, c.lay, c.refl, s, x0, ra, rb);
      }
      lay_over(c, c.refl, ra, rb);
    }
    LAP(2);
    for (int i = g_c0; i < STW; i += g_cs)
      if (to[i].wy1 >= 0) water_column(c, i, x0 + i, cd[i], to[i].wy0, to[i].wy1);
  }
  LAP(3);
  if (prims.tri[0][0][job].head != NIL || prims.tri[1][0][job].head != NIL) {
    int a = clampi(prims.ty0[0][job] < prims.ty0[1][job] ? prims.ty0[0][job] : prims.ty0[1][job], 0, SH - 1),
        b = clampi(prims.ty1[0][job] > prims.ty1[1][job] ? prims.ty1[0][job] : prims.ty1[1][job], 0, SH - 1);
    if (a <= b) {
      for (int i = g_c0; i < STW; i += g_cs) {
        memset(c.ssw[i * 2] + a * 2, 0, (b - a + 1) * 4);
        memset(c.ssw[i * 2 + 1] + a * 2, 0, (b - a + 1) * 4);
      }
      for (int pr = 0; pr < 2; pr++) bin_each<TRec>(prims.pool[pr], prims.tri[pr][0][job], [&](const TRec &t) { tri<2, false>(c, t, x0, 0, SH); });
      LAP(7);
      msaa_resolve(c, a, b);
    }
  }
  LAP(4);
  if (nspl) {
    int a = clampi(c.sya, 0, SH - 1), b = clampi(c.syb, 0, SH - 1);
    if (a <= b) {
      lay_clear(c, core, a, b);
      for (int n = 0; n < nspl; n++) splat<false>(core, c.lay, c.main, splat_at(c.order[n]), x0, a, b);
      lay_over(c, c.main, a, b);
    }
  }
  LAP(5);
  // bright pass for next frame's bloom, then resolve
  bright_pass(c, job);
  for (int i = g_c0; i < STW; i += g_cs) {
    float bx = job + (i + .5f) * (1.f / 8) - .5f;
    int b0 = (int)floorf(bx);
    int f = (int)((bx - b0) * 256);
    int b1 = clampi(b0 + 1, 0, BW - 1);
    b0 = clampi(b0, 0, BW - 1);
    alignas(16) Knot bk[BH + 2];
    for (int j = 0; j < BH; j++) {
      const int16_t *A = env.bloom[b0][j], *B = env.bloom[b1][j];
      bk[j + 1] = {(int16_t)(A[0] + ((B[0] - A[0]) * f >> 8)), (int16_t)(A[1] + ((B[1] - A[1]) * f >> 8)), (int16_t)(A[2] + ((B[2] - A[2]) * f >> 8)),
                   0};
    }
    bk[0] = bk[1];
    bk[BH + 1] = bk[BH];
    bloom_expand(c.add - 0, bk, BH); // knots sit at cell edges here: half a cell of extra softness, no visible shift
    int16_t *ad = c.add;
    uint16_t *dst = s_fb + (x0 + i) * SH;
    resolve_column(c.main[i], x0 + i, dst, ad, 1);
    overlay_column(dst, x0 + i);
  }
  LAP(6);
}

static int16_t (*s_bt)[BH][3], (*s_bu)[BH][3]; // separable blur + radial light shafts on the 40x30 bright pass, one screen column per job
static void bloom_h(int x, int) {
  auto t = s_bt;
  for (int y = 0; y < BH; y++)
    for (int k = 0; k < 3; k++) {
      auto g = [&](int d) { return (int)env.bright[clampi(x + d, 0, BW - 1)][y][k]; };
      t[x][y][k] = (g(0) * 8 + (g(-1) + g(1)) * 6 + (g(-2) + g(2)) * 3 + (g(-3) + g(3)) + (g(-5) + g(5))) >> 5;
    }
}
static void bloom_v(int x, int) {
  auto t = s_bt;
  auto u = s_bu;
  for (int y = 0; y < BH; y++)
    for (int k = 0; k < 3; k++) {
      auto g = [&](int d) { return (int)t[x][clampi(y + d, 0, BH - 1)][k]; };
      u[x][y][k] = (g(0) * 8 + (g(-1) + g(1)) * 6 + (g(-2) + g(2)) * 3 + (g(-3) + g(3)) + (g(-5) + g(5))) >> 5;
    }
}
static void bloom_out(int x, int) {
  auto t = s_bt;
  auto u = s_bu;
  float sx = view.sunx / 8, sy = (view.hor - view.suny) / 8;
  bool rays = view.sunFront && env.rays > 0 && sx > -25 && sx < BW + 25 && sy > -25;
  int bs = (int)(env.bloomK * 256), rs = (int)(env.rays * 256);
  for (int y = 0; y < BH; y++) {
    int r = u[x][y][0] * bs >> 8, g = u[x][y][1] * bs >> 8, b = u[x][y][2] * bs >> 8;
    if (rays) {
      int px = x << 16, py = y << 16, dx = (int)((sx - x) * 65536 / 14), dy = (int)((sy - y) * 65536 / 14);
      int a0 = 0, a1 = 0, a2 = 0, wt = 256;
      for (int i = 0; i < 14; i++) {
        px += dx;
        py += dy;
        int X = px >> 16, Y = py >> 16;
        if ((unsigned)X >= BW || (unsigned)Y >= BH) break;
        a0 += t[X][Y][0] * wt >> 11;
        a1 += t[X][Y][1] * wt >> 11;
        a2 += t[X][Y][2] * wt >> 11;
        wt = wt * 236 >> 8;
      }
      r += a0 * rs >> 8;
      g += a1 * rs >> 8;
      b += a2 * rs >> 8;
    }
    int16_t *o = env.bloom[x][y];
    o[0] = (o[0] + 2 * clampi(r, 0, 6000)) / 3;
    o[1] = (o[1] + 2 * clampi(g, 0, 6000)) / 3;
    o[2] = (o[2] + 2 * clampi(b, 0, 6000)) / 3;
  }
}
static void bloom_update() {
  if (!s_bt) {
    s_bt = (int16_t (*)[BH][3])plat_big(sizeof(int16_t) * BW * BH * 3);
    s_bu = (int16_t (*)[BH][3])plat_big(sizeof(int16_t) * BW * BH * 3);
  }
  plat_parallel(BW, bloom_h);
  plat_parallel(BW, bloom_v);
  plat_parallel(BW, bloom_out);
}

void render_frame(uint16_t *fb) {
  s_fb = fb;
  uint32_t t0 = plat_us();
  float hl = view.y - view.ground - 1.6f;
  if (hl < .3f) hl = .3f;
  float z0 = hl * FOCAL / (SH - view.hor + 4);
  // that holds for level ground. Where it rises ahead, start before the first spot that shows above the lower edge
  if (z0 > 120) z0 = 120;
  const float below = (SH - view.hor) * (1 / FOCAL);
  for (int i = -2; i <= 2; i++) {
    const float s = i * (SW * .25f / FOCAL), dx = view.fx + view.rx * s, dz = view.fz + view.rz * s;
    for (float z = 1; z < z0; z += 1)
      if (view.y - ground_height(view.x + dx * z, view.z + dz * z) - .4f < below * z) z0 = z - 1;
  }
  view.k0 = 0;
  while (view.k0 < NSTEP - 1 && s_z[view.k0 + 1] < z0) view.k0++;
  view.yr0 = 2 * view.hor;
  view.yr1 = 2 * view.y * FOCAL / WK;
  water_rows();
  sky_rows();
  plat_parallel(NST, strip);
  uint32_t t1 = plat_us();
  if (g_cs == 1 || (g_frame & 2)) bloom_update();
  g_stats.us_strips = t1 - t0;
  g_stats.us_post = plat_us() - t1;
}

static uint16_t *s_dfb;
static const uint16_t *s_dpv;
static void deint_job(int job, int) {
  for (int x = job * STW + (g_c0 ^ 1); x < (job + 1) * STW; x += 2) {
    const uint16_t *l = s_dfb + (x ? x - 1 : 1) * SH, *r = s_dfb + (x < SW - 1 ? x + 1 : SW - 2) * SH;
    deint_col(s_dfb + x * SH, l, r, s_dpv + x * SH, SH / 8);
  }
}
void deinterlace(uint16_t *fb, const uint16_t *prev) {
  s_dfb = fb;
  s_dpv = prev;
  plat_parallel(NST, deint_job);
}

} // namespace cinema
