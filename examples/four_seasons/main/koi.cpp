// Koi pond: a scene that draws the whole picture itself. The water is the engine's surface module; the stream bed, the koi, their shadows,
// lily pads and petals are drawn here, first what is under the water, then what floats on it.
#include "koi.h"
#include "cinema/surface.h"
#include <initializer_list>
using namespace cinema;

constexpr int NK = 9, NPADS = 7, NPET = 46, SEG = 13;
static uint16_t *s_bot, *s_koi, *s_under, *s_fb;
static uint32_t *s_padt;
struct Koi {
  float x, y, a, sp, ph, L, ta, tv;
  int tex;
  float depth;
};
static Koi s_k[NK];
struct Fl {
  float x, y, a, r, va, dx, dy;
  int k;
};
static Fl s_pad[NPADS], s_pet[NPET];
static float s_sx, s_sy, s_T, s_rain, s_foodx, s_foody, s_foodt;
struct Mv {
  int16_t x, y;
  uint8_t u, v, s;
};
struct Mt {
  Mv p[3];
  const uint16_t *tex;
  int alpha;
};
static Mt *s_mt;
static int s_nmt;
static uint16_t s_head[NST + 1];
struct Mn {
  uint16_t i, n;
};
static Mn *s_mn;
static int s_nmn;
static float wrapd(float d, float s) { return d - s * floorf(d / s + .5f); }
constexpr float WX = 420, WY = 340; // koi world (wraps, larger than the screen)

static void push(const Mv &a, const Mv &b, const Mv &c, const uint16_t *tex, int alpha) {
  int x0 = a.x < b.x ? a.x : b.x, x1 = a.x > b.x ? a.x : b.x;
  if (c.x < x0) x0 = c.x;
  if (c.x > x1) x1 = c.x;
  if (x1 < 0 || x0 >= SW * 8 || s_nmt >= 4000) return;
  int s0 = clampi(x0 >> 6, 0, NST - 1), s1 = clampi(x1 >> 6, 0, NST - 1);
  if (s_nmn + s1 - s0 + 1 > 9000) return;
  s_mt[s_nmt] = {{a, b, c}, tex, alpha};
  for (int s = s0; s <= s1; s++) {
    s_mn[s_nmn] = {(uint16_t)s_nmt, s_head[s]};
    s_head[s] = s_nmn++;
  }
  s_nmt++;
}
static void koi_mesh(const Koi &k, float ox, float oy, float grow, bool shadow) {
  float px[SEG + 1], py[SEG + 1], nx[SEG + 1], ny[SEG + 1];
  float x = wrapd(k.x - s_sx - SW * .5f, WX) + SW * .5f + ox, y = wrapd(k.y - s_sy - SH * .5f, WY) + SH * .5f + oy;
  if (x < -110 || x > SW + 110 || y < -110 || y > SH + 110) return;
  float a = k.a, st = k.L / SEG;
  x += cosf(a) * k.L * .4f;
  y += sinf(a) * k.L * .4f;
  for (int i = 0; i <= SEG; i++) {
    float t = (float)i / SEG;
    float aa = a - k.tv * t * .55f + sinf(k.ph - t * 4.2f) * (.05f + .42f * t * t);
    px[i] = x;
    py[i] = y;
    nx[i] = -sinf(aa);
    ny[i] = cosf(aa);
    x -= cosf(aa) * st;
    y -= sinf(aa) * st;
  }
  const uint16_t *T = shadow ? nullptr : s_koi + k.tex * KOI_TW * KOI_TH;
  int al = shadow ? 95 : 256;
  int sh = (int)(205 + 50 * (1 - k.depth));
  auto mv = [&](float X, float Y, float u, float v, float s) {
    return Mv{(int16_t)(clampf(X, -2000, 2000) * 8), (int16_t)(clampf(Y, -2000, 2000) * 8), (uint8_t)(u * (KOI_TW - 1)), (uint8_t)(v * (KOI_TH - 1)),
              (uint8_t)(clampf(s, 0, 255))};
  };
  auto wid = [&](float t) {
    float w = t < .82f ? powf(sinf(3.14159f * powf(clampf(t / .92f + .035f, 0, 1), .62f)), .72f) : 0;
    if (t >= .82f) w = .17f;
    return w * k.L * .128f * grow;
  };
  // fins first (they go beneath): pectorals, pelvics, tail
  auto fin = [&](int i, float side, float len, float ang, float wd) {
    float bx = px[i] + nx[i] * wid((float)i / SEG) * side * .7f, by = py[i] + ny[i] * wid((float)i / SEG) * side * .7f;
    float fx = ny[i], fy = -nx[i];
    float c = cosf(ang), s = sinf(ang);
    float dx = -fx * c + nx[i] * side * s, dy = -fy * c + ny[i] * side * s;
    push(mv(bx + fx * wd, by + fy * wd, .5f, .5f, sh), mv(bx + dx * len, by + dy * len, .9f, .1f, sh),
         mv(bx + dx * len * .72f - fx * wd * 1.6f, by + dy * len * .72f - fy * wd * 1.6f, .9f, .9f, sh), T, shadow ? 50 : 150);
  };
  float flap = .15f * sinf(k.ph * .7f);
  for (int s = -1; s <= 1; s += 2) {
    fin(3, s, k.L * .20f * grow, 1.0f + flap * s, k.L * .035f);
    fin(8, s, k.L * .11f * grow, .8f, k.L * .02f);
  }
  {
    int i = SEG;
    float fx = ny[i], fy = -nx[i];
    float sw = sinf(k.ph - 5.0f) * .5f;
    for (int s = -1; s <= 1; s += 2) {
      float q = k.L * .20f * grow;
      float ex = px[i] - fx * q + nx[i] * (s * q * .48f + sw * q), ey = py[i] - fy * q + ny[i] * (s * q * .48f + sw * q);
      float mx = px[i] - fx * q * .55f + nx[i] * sw * q * .5f, my = py[i] - fy * q * .55f + ny[i] * sw * q * .5f;
      push(mv(px[i] + fx * 3, py[i] + fy * 3, .8f, .5f, sh), mv(ex, ey, .95f, s > 0 ? .1f : .9f, sh), mv(mx, my, .9f, .5f, sh), T, shadow ? 60 : 190);
    }
  }
  static const float V_[5] = {0, .2f, .5f, .8f, 1}, X_[5] = {-1, -.66f, 0, .66f, 1}, S_[5] = {.50f, .86f, 1.12f, .98f, .62f};
  Mv pr[5], cu[5];
  for (int i = 0; i <= SEG; i++) {
    float t = (float)i / SEG, w = wid(t);
    for (int j = 0; j < 5; j++) cu[j] = mv(px[i] + nx[i] * w * X_[j], py[i] + ny[i] * w * X_[j], t, V_[j], sh * S_[j]);
    if (i)
      for (int j = 0; j < 4; j++) {
        push(pr[j], cu[j], cu[j + 1], T, al);
        push(pr[j], cu[j + 1], pr[j + 1], T, al);
      }
    for (int j = 0; j < 5; j++) pr[j] = cu[j];
  }
}
PRAM static void mtri(const Mt &m, int x0, uint16_t *ub) { // ub column-major, native 565
  const Mv *a = &m.p[0], *b = &m.p[1], *c = &m.p[2];
  float ax = a->x * .125f - x0, ay = a->y * .125f, bx = b->x * .125f - x0, by = b->y * .125f, cx = c->x * .125f - x0, cy = c->y * .125f;
  float det = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
  if (fabsf(det) < .05f) return;
  float id = rcp(det);
  float xl = fminf(ax, fminf(bx, cx)), xh = fmaxf(ax, fmaxf(bx, cx));
  int xs = (int)ceilf(xl - .5f), xe = (int)ceilf(xh - .5f) - 1;
  if (xs < 0) xs = 0;
  if (xe > STW - 1) xe = STW - 1;
  if (g_cs == 2 && ((xs ^ g_c0) & 1)) xs++;
  for (int x = xs; x <= xe; x += g_cs) {
    float p = x + .5f, lo = 1e9f, hi = -1e9f;
    auto ed = [&](float x0, float y0, float x1, float y1) {
      if ((x0 <= p) != (x1 <= p)) {
        float y = y0 + (p - x0) * (y1 - y0) * rcp(x1 - x0);
        if (y < lo) lo = y;
        if (y > hi) hi = y;
      }
    };
    ed(ax, ay, bx, by);
    ed(bx, by, cx, cy);
    ed(cx, cy, ax, ay);
    if (hi <= lo) continue;
    int ys = (int)ceilf(lo - .5f), ye = (int)ceilf(hi - .5f) - 1;
    if (ys < 0) ys = 0;
    if (ye > SH - 1) ye = SH - 1;
    if (ys > ye) continue;
    float dx = p - ax, dy = ys + .5f - ay;
    float l1 = (dx * (cy - ay) - (cx - ax) * dy) * id, l2 = ((bx - ax) * dy - dx * (by - ay)) * id, d1 = -(cx - ax) * id, d2 = (bx - ax) * id;
    auto at = [&](int A, int B, int C) { return (int)((A + (B - A) * l1 + (C - A) * l2) * 65536); };
    auto dt = [&](int A, int B, int C) { return (int)(((B - A) * d1 + (C - A) * d2) * 65536); };
    int u = at(a->u, b->u, c->u), du = dt(a->u, b->u, c->u), v = at(a->v, b->v, c->v), dv = dt(a->v, b->v, c->v), s = at(a->s, b->s, c->s),
        ds = dt(a->s, b->s, c->s);
    uint16_t *o = ub + x * SH + ys;
    for (int y = ys; y <= ye; y++, o++, u += du, v += dv, s += ds) {
      uint16_t d = *o;
      int r = d >> 11, g = d >> 5 & 63, bl = d & 31;
      int al = m.alpha;
      if (!m.tex) {
        int k = 256 - al;
        *o = (r * k >> 8) << 11 | (g * k >> 8) << 5 | (bl * k >> 8);
        continue;
      }
      uint16_t t = m.tex[clampi(v >> 16, 0, KOI_TH - 1) * KOI_TW + clampi(u >> 16, 0, KOI_TW - 1)];
      int S = clampi(s >> 16, 0, 300);
      int tr = (t >> 11) * S >> 8, tg = (t >> 5 & 63) * S >> 8, tb = (t & 31) * S >> 8;
      if (tr > 31) tr = 31;
      if (tg > 63) tg = 63;
      if (tb > 31) tb = 31;
      r += (tr - r) * al >> 8;
      g += (tg - g) * al >> 8;
      bl += (tb - bl) * al >> 8;
      *o = r << 11 | g << 5 | bl;
    }
  }
}
static inline uint32_t spr(uint16_t c) { return (c | (uint32_t)c << 16) & 0x07E0F81F; }
struct FD {
  float x, y, r, c, s;
  int k, kind;
};
static FD s_fd[NPADS + NPET];
static int s_nfd;
PRAM static void bed(int job) { // stream bed (constant sub-pixel scroll) + shadows + koi
  int x0 = job * STW;
  uint16_t *ub = s_under + x0 * SH;
  const uint16_t *T = s_bot;
  int sx = (int)floorf(s_sx * 32), sy = (int)floorf(s_sy * 32);
  int fx = sx & 31, fy = sy & 31;
  sx >>= 5;
  sy >>= 5;
  const uint32_t wx0 = 32 - fx, wx1 = fx, wy0 = 32 - fy, wy1 = fy;
  for (int i = g_c0; i < STW; i += g_cs) {
    uint16_t *o = ub + i * SH;
    int u = (x0 + i + sx) & 511, u1 = (u + 1) & 511;
    const uint16_t *Ta = T + (u << 9), *Tb = T + (u1 << 9);
    auto row = [&](int v) { return (spr(Ta[v & 511]) * wx0 + spr(Tb[v & 511]) * wx1) >> 5 & 0x07E0F81F; };
    uint32_t h0 = row(sy); // separable: each texel row is blended once
    for (int y = 0; y < SH; y++) {
      uint32_t h1 = row(y + sy + 1), s = h0 * wy0 + h1 * wy1;
      h0 = h1;
      s = (s + (uint32_t)((((y ^ i) & 1) * 16 + (y & 1) * 8) | 4) * 0x00200801u) >> 5 & 0x07E0F81F;
      o[y] = s | s >> 16;
    }
  }
  for (int k = 0; k < s_nfd; k++) {
    const FD &f = s_fd[k];
    float ox = f.x + 13 - x0, oy = f.y + 17, r = f.kind ? f.r * .8f : f.r;
    if (ox + r < 0 || ox - r > STW) continue;
    for (int i = g_c0; i < STW; i += g_cs) {
      float dx = i + .5f - ox;
      float q = r * r - dx * dx;
      if (q <= 0) continue;
      int a = clampi((int)(oy - sqrtf(q)), 0, SH), b = clampi((int)(oy + sqrtf(q)), 0, SH);
      uint16_t *o = ub + i * SH;
      for (int y = a; y < b; y++) {
        uint16_t d = o[y];
        o[y] = f.kind ? d - (d >> 2 & 0x39E7) : (d >> 1 & 0x7BEF) + (d >> 4 & 0x0861);
      }
    }
  }
}
static void under(int job, int core) {
  uint32_t lap_ = cyc();
  bed(job);
  LAP(0);
  int x0 = job * STW;
  uint16_t *ub = s_under + x0 * SH;
  static uint16_t locs[2][700];
  uint16_t *loc = locs[core]; /* off the stack: keeps the frame within l32i reach */
  int n = 0;
  for (int e = s_head[job]; e != 0xffff && n < 700; e = s_mn[e].n) loc[n++] = s_mn[e].i;
  while (n--) mtri(s_mt[loc[n]], x0, ub);
  LAP(1);
}
static inline int swap16(int c) { return (c >> 8 | c << 8) & 0xffff; }
static void over(int job, int core) {
  uint32_t lap_ = cyc();
  for (int i = g_c0; i < STW; i += g_cs) {
    int x = job * STW + i;
    uint16_t *dst = s_fb + x * SH;
    const uint8_t *N = g_com.noise + ((x & 63) << 6);
    surface_column(dst, x, core);
    LAP(2);
    // floating lily pads and petals (rotated sprites with bilinear edge alpha)
    for (int k = 0; k < s_nfd; k++) {
      const FD &f = s_fd[k];
      float dx = x + .5f - f.x;
      if (dx < -f.r || dx > f.r) continue;
      float hh = sqrtf(f.r * f.r - dx * dx);
      int ya = clampi((int)(f.y - hh), 0, SH), yb = clampi((int)(f.y + hh) + 1, 0, SH);
      int n = f.kind ? 32 : PAD_N;
      float sc = n * .5f / f.r * 65536;
      int u = (int)((dx * f.c + (ya + .5f - f.y) * f.s) * sc) + (n << 15), v = (int)((-dx * f.s + (ya + .5f - f.y) * f.c) * sc) + (n << 15),
          du = (int)(f.s * sc), dv = (int)(f.c * sc);
      const uint32_t *P4 = s_padt;
      const uint16_t *S = g_com.spr[0] + (8 + 0) * 1024;
      for (int y = ya; y < yb; y++, u += du, v += dv) {
        int iu = u >> 16, iv = v >> 16;
        if ((unsigned)iu >= (unsigned)n || (unsigned)iv >= (unsigned)n) continue;
        int r, g, b, a;
        if (f.kind) {
          uint16_t q = S[iu * 32 + iv];
          a = q >> 8;
          int l = (q & 255) + 40;
          r = 255 * l >> 8;
          g = 196 * l >> 8;
          b = 214 * l >> 8;
          if (r > 255) r = 255;
        } else {
          uint32_t q = P4[iv * PAD_N + iu];
          a = q >> 24;
          r = q & 255;
          g = q >> 8 & 255;
          b = q >> 16 & 255;
          r = r * 225 >> 8;
          g = g * 225 >> 8;
          b = b * 225 >> 8;
        }
        if (a < 8) continue;
        int k = 256 - a - (a >> 7), al = f.kind ? a : 256;
        int d = swap16(dst[y]);
        int nn = N[y & 63];
        r = ((d >> 11) * k * 8 + r * al + nn * 8) >> 11;
        g = ((d >> 5 & 63) * k * 4 + g * al + nn * 4) >> 10;
        b = ((d & 31) * k * 8 + b * al + nn * 8) >> 11;
        if (r > 31) r = 31;
        if (g > 63) g = 63;
        if (b > 31) b = 31;
        dst[y] = swap16(r << 11 | g << 5 | b);
      }
    }
    overlay_column(dst, x);
    LAP(3);
  }
}

struct Pond : Scene {
  void enter(const uint8_t *pack) override {
    if (!s_bot) { // flash is too slow to read per pixel
      auto copy = [&](const char *name) {
        const RawBlob *b = raw_find(pack, name);
        void *p = plat_big(b->size);
        memcpy(p, pack + b->off, b->size);
        return p;
      };
      s_bot = (uint16_t *)copy("bed");
      s_koi = (uint16_t *)copy("koi");
      s_padt = (uint32_t *)copy("pad");
      surface_init(raw_data<uint16_t>(pack, "canopy"));
      s_under = surface_under();
      s_mt = (Mt *)plat_big(sizeof(Mt) * 4000);
      s_mn = (Mn *)plat_big(sizeof(Mn) * 9000);
    }
    surface_reset();
    s_foodt = 0;
    for (int i = 0; i < NK; i++)
      s_k[i] = {g_rng.r(0, WX), g_rng.r(0, WY), g_rng.r(0, 6.28f), 24, g_rng.r(0, 6), g_rng.r(62, 92) * (i % 4 == 3 ? .7f : 1), 0, 0,
                i % KOI_N,      g_rng.r(0, 1)};
    const float mx = s_sx + SW * .5f, my = s_sy + SH * .5f; // the middle of the picture
    for (int i = 0; i < NK; i++) {
      Koi &k = s_k[i];
      if (shot == 0) { // a ring that closes in on the food
        const float a = i * 6.2832f / NK + g_rng.r(-.2f, .2f), r = g_rng.r(120, 165);
        k.x = mx + r * cosf(a), k.y = my + r * .8f * sinf(a), k.a = a + 3.1416f + g_rng.r(-.5f, .5f), k.sp = 40;
      } else if (shot == 1) { // two large ones pass close below the surface, the others keep away
        if (i < 2)
          k.L = 150, k.tex = i ? 1 : 0, k.depth = .1f + .1f * i, k.x = mx + (i ? 150 : -135), k.y = my + (i ? 56 : -56), k.a = i ? 3.06f : -.08f;
        else k.L *= .8f, k.depth = .9f;
      } else k.x = mx - 190 + (i % 3) * 75 - (i / 3) * 18, k.y = my - 85 + (i / 3) * 80 + (i % 3) * 14, k.a = .12f, k.sp = 60; // a school
    }
    for (int i = 0; i < NPADS; i++) s_pad[i] = {g_rng.r(0, WX), g_rng.r(0, WY), g_rng.r(0, 6.28f), g_rng.r(17, 33), g_rng.r(-.05f, .05f), 0, 0, 0};
    for (int i = 0; i < NPET; i++)
      s_pet[i] = {g_rng.r(0, WX), g_rng.r(0, WY), g_rng.r(0, 6.28f), g_rng.r(3.2f, 5.0f), g_rng.r(-.4f, .4f), 0, 0, (int)(g_rng.u() & 7)};
  }
  void render(float t, float dt, uint16_t *fb, const Input &in) override {
    s_fb = fb;
    s_T = t;
    static float lx, ly;
    static bool ld;
    s_sx += (5.0f + 2.5f * sinf(t * .13f)) * dt;
    s_sy += (3.2f * sinf(t * .09f) + 1.2f) * dt;
    if (s_sx > 6720 * 16) s_sx -= 6720 * 16; // multiple of every tile period
    if (in.down) {
      float d = ld ? hypotf(in.x - lx, in.y - ly) : 9;
      int n = 1 + (int)(d / 5);
      for (int i = 0; i < n; i++)
        surface_drop(s_sx + (ld ? mixf(lx, in.x, (i + 1.f) / n) : in.x), s_sy + (ld ? mixf(ly, in.y, (i + 1.f) / n) : in.y), 3.4f, ld ? -520 : -2600);
      lx = in.x;
      ly = in.y;
      s_foodx = in.x + s_sx;
      s_foody = in.y + s_sy;
      s_foodt = 5;
    }
    ld = in.down;
    surface_begin(s_sx, s_sy, t);
    if (shot == 0 && age < 4) {
      s_foodx = s_sx + SW * .5f, s_foody = s_sy + SH * .5f, s_foodt = 1;
      for (float when : {.5f, .9f, 1.4f, 2.f, 2.7f, 3.3f})
        if (cue(when, dt)) surface_drop(s_foodx + g_rng.r(-22, 22), s_foody + g_rng.r(-18, 18), 3.4f, -2600);
    }
    if (shot == 2 && age < 4)
      for (float when : {.6f, 1.5f, 2.4f, 3.2f})
        if (cue(when, dt)) surface_drop(s_sx + g_rng.r(60, SW - 60), s_sy + g_rng.r(50, SH - 50), 4.f, -3000);
    s_rain -= dt;
    if (s_rain < 0) {
      s_rain = g_rng.r(.35f, 1.5f);
      surface_drop(s_sx + g_rng.r(0, SW), s_sy + g_rng.r(0, SH), g_rng.r(2.2f, 3.4f), -(int)g_rng.r(900, 2400));
    }
    if (s_foodt > 0) s_foodt -= dt;
    for (int i = 0; i < NK; i++) {
      Koi &k = s_k[i];
      float want = .5f * sinf(t * .23f + i * 2.1f) + .35f * sinf(t * .57f + i);
      float sp = 20 + 9 * sinf(t * .4f + i * 1.7f);
      if (age < 4 && (shot == 2 || (shot == 1 && i < 2))) sp = shot == 2 ? 66 : 42, want *= .25f;
      float ax = 0, ay = 0;
      for (int j = 0; j < NK; j++)
        if (j != i) {
          float dx = wrapd(k.x - s_k[j].x, WX), dy = wrapd(k.y - s_k[j].y, WY), d = dx * dx + dy * dy;
          if (d < 2600) {
            ax += dx / (d + 40);
            ay += dy / (d + 40);
          }
        }
      if (s_foodt > 0) {
        float dx = wrapd(s_foodx - k.x, WX), dy = wrapd(s_foody - k.y, WY), d = hypotf(dx, dy);
        if (d < 230 && d > 14) {
          ax += dx / d * .10f;
          ay += dy / d * .10f;
          sp = 62;
        }
      }
      float turn = want * .5f;
      if (ax * ax + ay * ay > 1e-6f) {
        float ta = atan2f(ay, ax);
        float da = wrapd(ta - k.a, 6.28318f);
        turn += da * clampf(sqrtf(ax * ax + ay * ay) * 26, 0, 1.9f);
      }
      turn = clampf(turn, -1.9f, 1.9f);
      k.tv += (turn - k.tv) * (1 - expf(-dt * 2.2f));
      k.sp += (sp - k.sp) * (1 - expf(-dt * 1.6f));
      k.a += k.tv * dt;
      k.x += cosf(k.a) * k.sp * dt;
      k.y += sinf(k.a) * k.sp * dt;
      k.ph += dt * (2.2f + k.sp * .115f);
      k.x = wrapd(k.x - s_sx - SW * .5f, WX) + s_sx + SW * .5f;
      k.y = wrapd(k.y - s_sy - SH * .5f, WY) + s_sy + SH * .5f;
      if (k.depth < .35f && g_rng.f() < dt * 1.6f) surface_drop(k.x - cosf(k.a) * k.L * .5f, k.y - sinf(k.a) * k.L * .5f, 2.6f, -420);
    }
    s_nfd = 0;
    auto flo = [&](Fl &f, int kind) {
      float hx = wrapd(f.x - s_sx - SW * .5f, WX) + SW * .5f, hy = wrapd(f.y - s_sy - SH * .5f, WY) + SH * .5f;
      if (hx > 2 && hx < SW - 2 && hy > 2 && hy < SH - 2) {
        int cx = (int)floorf((hx + s_sx) * .5f), cy = (int)floorf((hy + s_sy) * .5f);
        float g = kind ? .010f : .0022f;
        f.dx -= (surface_height(cx + 1, cy) - surface_height(cx - 1, cy)) * g * dt * 30;
        f.dy -= (surface_height(cx, cy + 1) - surface_height(cx, cy - 1)) * g * dt * 30;
      }
      float dm = expf(-dt * 1.4f);
      f.dx *= dm;
      f.dy *= dm;
      f.x += (f.dx + 1.5f * sinf(t * .3f + f.r)) * dt;
      f.y += (f.dy + 1.2f * cosf(t * .27f + f.r * 2)) * dt;
      f.a += (f.va + f.dx * .01f) * dt;
      s_fd[s_nfd++] = {hx, hy, f.r, cosf(f.a), sinf(f.a), f.k, kind};
    };
    for (auto &f : s_pad) flo(f, 0);
    for (auto &f : s_pet) flo(f, 1);
    surface_step();
    s_nmt = s_nmn = 0;
    for (auto &h : s_head) h = 0xffff;
    for (auto &k : s_k) koi_mesh(k, 9 + 8 * (1 - k.depth), 12 + 10 * (1 - k.depth), 1.05f, true);
    for (int p = 0; p < 2; p++)
      for (auto &k : s_k)
        if ((k.depth < .5f) == p) koi_mesh(k, 0, 0, 1, false);
    plat_parallel(NST, under);
    plat_parallel(NST, over);
  }
};
cinema::Scene *koi_scene() {
  static Pond pond;
  return &pond;
}
