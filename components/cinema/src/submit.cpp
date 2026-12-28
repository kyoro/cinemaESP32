// Geometry: culls, projects and bins trees, meshes and sprites into the strips. Runs as two producers, one per core.
#include "cinema/core.h"
#include <atomic>

namespace cinema {
constexpr int MAXTREES = 32;
Bound g_land;
float g_gust;
template <int Q = 0>
static inline bool add_splat(float x, float y, float w, float rad, int r, int g, int b, int a, int spr, int gain, bool add, bool norefl) {
  if (rad > 90) rad = 90;
  if (x + rad < 0 || x - rad > SW || y - rad > SH + 200 || y + rad < -200) return false;
  Splat t;
  t.x = (int16_t)(x * 8);
  t.y = (int16_t)(y * 8);
  t.w = (uint16_t)w;
  t.rad = (uint16_t)(rad * 16);
  t.r = r;
  t.g = g;
  t.b = b;
  t.a = a;
  t.sprite = spr;
  t.gain = gain;
  t.add = add;
  t.norefl = norefl;
  prims.ns[Q]++;
  int ix = t.x >> 3, ir = (t.rad >> 4) + 1;
  int j0 = clampi((ix - ir) >> 3, 0, NST - 1), j1 = clampi((ix + ir) >> 3, 0, NST - 1);
  for (int j = j0; j <= j1; j++)
    if (Splat *o = bin_push<Splat>(prims.pool[Q], prims.spl[Q][j])) *o = t;
  return true;
}
struct VP {
  float x, y, z;
};
static inline VP toView(float wx, float wy, float wz) {
  float dx = wx - view.x, dz = wz - view.z;
  return {dx * view.rx + dz * view.rz, view.y - wy, dx * view.fx + dz * view.fz};
}
template <int Q = 0> static bool world_sprite(float wx, float wy, float wz, float size, int r, int g, int b, int a, int spr, int gain, bool add,
                                              bool norefl = false, float fogged = 1) {
  VP p = toView(wx, wy, wz);
  if (p.z < .5f) return false;
  const float iz = rcp(p.z);
  float f = FOCAL * iz;
  float x = SW * .5f + p.x * f, y = view.hor + p.y * f;
  if (!add) {
    int zi = (int)p.z;
    int fg = (int)(env.fogT[zi > 511 ? 511 : zi] * fogged);
    int q = 16;
    r += ((env.fog.r / q) - r) * fg >> 8;
    g += ((env.fog.g / q) - g) * fg >> 8;
    b += ((env.fog.b / q) - b) * fg >> 8;
  }
  return add_splat<Q>(x, y, clampf(WK * iz, 3, 65535), size * f, r, g, b, a, spr, gain, add, norefl);
}
static bool s_reflect;
static float s_T;
template <int Q> static inline void push_tri(const TV &p, const TV &q, const TV &r, int kind, int s0, int s1) {
  prims.nt[Q]++;
  for (int s = s0; s <= s1; s++) {
    TRec *t = bin_push<TRec>(prims.pool[Q], prims.tri[Q][kind][s]);
    if (!t) return;
    t->x[0] = p.x;
    t->x[1] = q.x;
    t->x[2] = r.x;
    if (kind) {
      t->y[0] = p.yr;
      t->y[1] = q.yr;
      t->y[2] = r.yr;
    } else {
      t->y[0] = p.y;
      t->y[1] = q.y;
      t->y[2] = r.y;
    }
    t->w[0] = p.w;
    t->w[1] = q.w;
    t->w[2] = r.w;
    t->c[0] = p.c;
    t->c[1] = q.c;
    t->c[2] = r.c;
  }
}
template <int Q> PRAM static void bin_tri(const TV &p, const TV &q, const TV &r, bool cull = true) {
  if (!p.w || !q.w || !r.w) return;
  auto mn = [](int a, int b, int c) {
    a = a < b ? a : b;
    return a < c ? a : c;
  };
  auto mx = [](int a, int b, int c) {
    a = a > b ? a : b;
    return a > c ? a : c;
  };
  int e1 = q.x - p.x, e2 = r.x - p.x;
  int det = e1 * (r.y - p.y) - e2 * (q.y - p.y), dr = s_reflect ? e1 * (r.yr - p.yr) - e2 * (q.yr - p.yr) : 0;
  bool f0 = det > 0 || (!cull && det), f1 = dr < 0 || (!cull && dr);
  if (!f0 && !f1) return; // front faces of the direct and of the mirrored view
  int x0 = mn(p.x, q.x, r.x), x1 = mx(p.x, q.x, r.x);
  if (x1 < 0 || x0 >= SW * 16) return;
  // reject what lies inside a column of the other field, then what covers no sample column
  if (g_cs == 2 && x0 >> 4 == x1 >> 4 && ((x0 >> 4) & 1) != g_c0) return;
  {
    const int a = (x0 + 3) >> 3, b = (x1 + 3) >> 3;
    if (a == b || (g_cs == 2 && b - a < 3 && ((a >> 1) & 1) != g_c0 && (((b - 1) >> 1) & 1) != g_c0)) f0 = false;
  }
  int s0 = x0 < 0 ? 0 : x0 >> 7, s1 = x1 >= SW * 16 ? NST - 1 : x1 >> 7;
  if (f0) {
    int y0 = mn(p.y, q.y, r.y), y1 = mx(p.y, q.y, r.y);
    if (y0 < SH * 16 && y1 >= 0 && (y0 + 3) >> 3 != (y1 + 3) >> 3) {
      push_tri<Q>(p, q, r, 0, s0, s1);
      int ya = clampi(y0 >> 4, -1, SH), yb = clampi((y1 >> 4) + 1, -1, SH);
      for (int s = s0; s <= s1; s++) {
        if (ya < prims.ty0[Q][s]) prims.ty0[Q][s] = ya;
        if (yb > prims.ty1[Q][s]) prims.ty1[Q][s] = yb;
      }
    }
  }
  if (f1 && mn(p.yr, q.yr, r.yr) < SH * 16) push_tri<Q>(p, q, r, 1, s0, s1);
}
static inline int fx4(float v) { return v < -2000 ? -32000 : v > 2000 ? 32000 : (int)(v * 16); }
static inline void put_tv(TV &t, float vx, float vy, float vz, float wy, int r, int g, int b) { // vy = cam - world
  if (vz < .6f) {
    t.w = 0;
    return;
  }
  float iz = rcp(vz), f = FOCAL * iz;
  t.x = fx4(SW * .5f + vx * f);
  t.y = fx4(view.hor + vy * f);
  t.yr = fx4(view.hor + (view.y + wy) * f);
  float w = WK * iz;
  t.w = w > 65000 ? 65000 : w < 3 ? 3 : (uint16_t)w;
  r = r > 1020 ? 1020 : r;
  g = g > 1020 ? 1020 : g;
  b = b > 1020 ? 1020 : b;
  t.c = r << 20 | g << 10 | b;
}
template <int Q = 0> PRAM static void submit_mesh(const MeshObj &o, float px, float py, float pz, float yaw) {
  float cx = o.dyn ? px : o.cx, cz = o.dyn ? pz : o.cz;
  VP c = toView(cx, o.cy, cz);
  if (c.z + o.rad < 1 || fabsf(c.x) > (c.z + o.rad) * .62f + o.rad * 1.2f) return;
  if (o.cut < 1) {
    bool vis = false;
    for (int m = 0; m <= (int)s_reflect; m++) {
      const float dx = o.px - view.x, dy = o.py - (m ? -view.y : view.y), dz = o.pz - view.z, d = dx * o.ax + dy * o.ay + dz * o.az;
      if (d <= 0 || d * d < o.cut * o.cut * (dx * dx + dy * dy + dz * dz)) vis = true;
    }
    if (!vis) return;
  }
  if (o.nv > MAXTV) {
    TOO_BIG("mesh vertices", o.nv);
    return;
  }
  TV *const tv = prims.tv[Q], *w = tv;
  const MeshV *v = at<MeshV>(g_land.h->verts) + o.v0;
  float cs = cosf(yaw), sn = sinf(yaw);
  int zi = clampi((int)c.z, 0, 511);
  int fg = env.fogT[zi], mg = env.mistT[zi];
  int fr = env.fog.r >> 3, fgc = env.fog.g >> 3, fb = env.fog.b >> 3;
  for (uint32_t i = 0; i < o.nv; i++, v++) {
    float x = v->x, y = v->y, z = v->z;
    if (o.dyn) {
      float X = x * cs + z * sn;
      z = -x * sn + z * cs + pz;
      x = X + px;
      y += py;
    }
    float dx = x - view.x, dz = z - view.z;
    int f = fg;
    if (y < env.mistTop) f += (int)(mg * (1 - (y > 0 ? y : 0) * env.mistInv));
    if (f > 256) f = 256;
    int e = 32 + v->e;
    if (v->e) f >>= 1;
    int r = v->r * e >> 4, g = v->g * e >> 4, b = v->b * e >> 4;
    r += (fr - r) * f >> 8;
    g += (fgc - g) * f >> 8;
    b += (fb - b) * f >> 8;
    put_tv(*w++, dx * view.rx + dz * view.rz, view.y - y, dx * view.fx + dz * view.fz, y, r, g, b);
  }
  const uint16_t *ix = at<uint16_t>(g_land.h->idx) + o.i0;
  for (uint32_t i = 0; i < o.ni; i += 3) bin_tri<Q>(tv[ix[i]], tv[ix[i + 1]], tv[ix[i + 2]]);
}

static float s_jt[16]; // leaf flutter, shared by all trees of a frame
static inline float pow43(float x) {
  union {
    float f;
    int32_t i;
  } u = {x};
  u.i = (int32_t)((u.i - 0x3f800000) * .43f) + 0x3f800000;
  return u.f;
} // x^0.43 within a few percent
static uint8_t s_impBase[MAXTREES];
static const float IMP_DIR[2][4][2] = {{{0, 1}, {0, -1}}, {{0, 1}, {1, 0}, {0, -1}, {-1, 0}}};
PRAM static void submit_tree(const TreeInst &t) {
  const TreeType &ty = at<TreeType>(g_land.h->types)[t.type];
  float R = ty.radius * t.scale, hh = ty.height * t.scale;
  VP p = toView(t.x, t.y, t.z);
  if (p.z < 1.5f || p.z > 190 || fabsf(p.x) > p.z * .605f + R) return;
  float f = FOCAL / p.z;
  float px = hh * f;
  if (view.hor + p.y * f < -20 && 0) return;
  float q = px * (1.f / 150);
  if (q > 1) q = 1;
  int n = (int)(ty.ns * (px > 150 ? 1.f : .05f + .95f * q * q));
  int cap = px > 60 ? 9999 : px > 34 ? 42 : px > 18 ? 15 : 6;
  if (n > cap) n = cap;
  if (n > (int)ty.ns) n = ty.ns;
  if (n < 5) n = 5;
  float grow = pow43((float)ty.ns * rcp(n));
  float sw = ty.sway * (.5f + g_gust);
  float ph = t.x * .31f + t.z * .17f;
  float s1 = sinf(s_T * 1.1f + ph), s2 = sinf(s_T * 2.3f + ph * 1.7f);
  float k = t.scale * (1.f / 256);
  int zi = (int)p.z;
  int fg = fogf(zi, t.y + hh * .5f);
  int f0 = fogf(zi, t.y);
  (void)f0;
  int fr = env.fog.r >> 4, fgg = env.fog.g >> 4, fb = env.fog.b >> 4;
  int ig = 256 - fg;
  int tr = t.r * ig >> 7, tgr = t.g * ig >> 7, tb = t.b * ig >> 7;
  fr = fr * fg >> 8;
  fgg = fgg * fg >> 8;
  fb = fb * fg >> 8;
  if (px < 80) { // distant: one picture, seen from the nearest of the baked directions; slightly larger with distance so that forests stay closed
    const float gs = t.scale * (1 + (ty.radius * 3 > ty.height ? .75f : .35f) * (1 - px * (1.f / 80)));
    float bd = -1e9f;
    int bv = 0;
    for (uint32_t k = 0; k < ty.nview; k++) {
      float d = (t.x - view.x) * IMP_DIR[ty.nview == 4][k][0] + (t.z - view.z) * IMP_DIR[ty.nview == 4][k][1];
      if (d > bd) {
        bd = d;
        bv = k;
      }
    }
    int r = (ty.ir * tr >> 8) + fr, g = (ty.ig * tgr >> 8) + fgg, b = (ty.ib * tb >> 8) + fb;
    add_splat<1>(SW * .5f + p.x * f + s1 * sw * .03f * f, view.hor + (p.y - ty.icy * gs + (gs - t.scale) * ty.height * .12f) * f,
                 clampf(WK * rcp(p.z), 3, 65535), ty.ihalf * gs * f, r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b, 255,
                 NSPR + s_impBase[t.type] + bv, 16, false, false);
    return;
  }
  const float *jt = s_jt;
  const TSplat *s = at<TSplat>(g_land.h->splats) + ty.s0;
  float bx = SW * .5f, rk = k * 1.f;
  float ih = 1.f / (ty.height * 256);
  for (int i = 0; i < n; i++, s++) {
    float hy = s->y * ih;
    float jit = jt[i & 15] * sw;
    float ox = (s1 * hy * hy * .10f + s2 * hy * .02f) * sw + jit;
    float lx = s->x * rk + ox, lz = s->z * rk + ox * .5f, ly = s->y * rk;
    float vz = p.z + lx * view.fx + lz * view.fz;
    if (vz < 1.2f) continue;
    const float iv = rcp(vz), ff = FOCAL * iv, vx = p.x + lx * view.rx + lz * view.rz, vy = p.y - ly;
    int r = (s->r * tr >> 8) + fr, g = (s->g * tgr >> 8) + fgg, b = (s->b * tb >> 8) + fb;
    add_splat<1>(bx + vx * ff, view.hor + vy * ff, clampf(WK * iv, 3, 65535), s->size * (1.f / 64) * t.scale * grow * ff, r > 255 ? 255 : r,
                 g > 255 ? 255 : g, b > 255 ? 255 : b, 250, ty.sprite, 16, false, (i & 1) && n > 12);
  }
  if (px < (ty.sprite == 3 ? 90 : 34)) return;
  int lv = px > 170 ? 4 : px > 80 ? 2 : 1;
  const TBranch *b = at<TBranch>(g_land.h->branches) + ty.b0;
  for (uint32_t i = 0; i < ty.nb; i++, b++) {
    if (b->lvl > lv) continue;
    float pos[2][3];
    const int16_t *e[2] = {b->a, b->b};
    for (int j = 0; j < 2; j++) {
      float hy = e[j][1] * ih, ox = (s1 * hy * hy * .10f + s2 * hy * .02f) * sw, lx = e[j][0] * k + ox, lz = e[j][2] * k + ox * .5f;
      pos[j][0] = p.x + lx * view.rx + lz * view.rz;
      pos[j][1] = e[j][1] * k;
      pos[j][2] = p.z + lx * view.fx + lz * view.fz;
    }
    if (pos[0][2] < 1 || pos[1][2] < 1) continue;
    const float i0 = rcp(pos[0][2]), i1 = rcp(pos[1][2]);
    float ax = pos[0][0] * i0, ay = -pos[0][1] * i0, bx2 = pos[1][0] * i1, by = -pos[1][1] * i1;
    float dx = bx2 - ax, dy = by - ay, l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-5f) continue;
    l = rcp(l);
    dx *= l;
    dy *= l;
    TV tv[4], *tw = tv;
    for (int j = 0; j < 2; j++) {
      float w = (j ? b->rb : b->ra) * (1.f / 128) * t.scale;
      for (int sd = -1; sd <= 1; sd += 2) {
        int lum = sd < 0 ? 300 : 190;
        auto cc = [&](int v, int fo) { return ((v * 2 * lum >> 8) * ig >> 8) + fo * 2; };
        float wy = t.y + pos[j][1] - sd * dx * w;
        put_tv(*tw++, pos[j][0] - sd * dy * w, view.y - wy, pos[j][2], wy, cc(b->r, fr), cc(b->g, fgg), cc(b->bl, fb));
      }
    }
    bin_tri<1>(tv[0], tv[1], tv[2], false);
    bin_tri<1>(tv[1], tv[3], tv[2], false);
  }
}

static std::atomic<uint32_t> s_nextObj;
template <int Q> static void static_meshes() {
  const MeshObj *o = at<MeshObj>(g_land.h->objs);
  for (uint32_t i; (i = s_nextObj.fetch_add(1)) < g_land.h->nobjs;)
    if (!o[i].dyn) submit_mesh<Q>(o[i], 0, 0, 0, 0);
}
void submit_static(int core) { core ? static_meshes<1>() : static_meshes<0>(); }
void submit_plants() {
  const TreeInst *ti = at<TreeInst>(g_land.h->insts);
  for (uint32_t i = 0; i < g_land.h->ninsts; i++) submit_tree(ti[i]);
  for (uint32_t i = 0; i < g_land.h->nscatter; i++) {
    const Scatter &s = at<Scatter>(g_land.h->scatter)[i];
    float dx = s.x - view.x, dz = s.z - view.z, z = dx * view.fx + dz * view.fz;
    if (z < 1.5f || z > 42) continue;
    float x = dx * view.rx + dz * view.rz;
    if (fabsf(x) > z * .62f + 1) continue;
    float a = z > 30 ? (42 - z) * (1.f / 12) : 1;
    world_sprite<1>(s.x + .06f * sinf(s_T * 1.7f + s.x) * (1 + 3 * g_gust), s.y, s.z, s.size, s.r, s.g, s.b, (int)(a * 235), 4, 16, false, false);
  }
}
void submit_disc_and_stars(float t, bool stars) {
  const Look &C = *g_land.look;
  if (stars) {
    if (C.stars > 0) {
      Rng r;
      r.s = 991;
      for (int i = 0; i < 230; i++) {
        float a = r.r(-3.1416f, 3.1416f), e = .10f + r.f() * .75f, m = r.f(), ph = r.r(0, 6.28f);
        float dx = sinf(a), dz = cosf(a), z = dx * view.fx + dz * view.fz;
        if (z < .35f) continue;
        float f = FOCAL / z, x = SW * .5f + (dx * view.rx + dz * view.rz) * f, y = view.hor - e * f;
        if (y < -4) continue;
        int A = (int)((90 + 165 * m * m) * C.stars * (.7f + .3f * sinf(t * (2 + m * 3) + ph)));
        add_splat(x, y, 1, m > .93f ? 3.2f : .8f + m * .5f, 220, 228, 255, A, m > .93f ? 6 : 0, 26, true, false);
      }
    }
    return;
  }
  if (view.sunFront && fabsf(view.sunx - 160) < 400) {
    int r = (int)(C.disc.x * 98), g = (int)(C.disc.y * 98), b = (int)(C.disc.z * 98);
    if (C.moon) {
      static const float m[5][3] = {{-.30f, -.25f, .42f}, {.12f, -.38f, .34f}, {.34f, .02f, .36f}, {-.12f, .22f, .30f}, {.10f, .52f, .22f}};
      for (auto &q : m)
        add_splat(view.sunx + q[0] * C.discSize, view.hor - view.suny + q[1] * C.discSize, 1, q[2] * C.discSize * 1.3f, 130, 135, 160, 110, 0, 16,
                  false, false);
    }
    add_splat(view.sunx, view.hor - view.suny, 1, C.discSize, clampi(r, 0, 255), clampi(g, 0, 255), clampi(b, 0, 255), 240, 19, (int)C.discGain,
              false, false);
  }
}
void submit_begin(float t, bool mirror) {
  s_T = t;
  s_reflect = mirror;
  s_nextObj = 0;
  for (int i = 0; i < 16; i++) s_jt[i] = sinf(t * 3.1f + i * 2.4f) * .012f;
  int n = 0;
  const TreeType *ty = at<TreeType>(g_land.h->types);
  if (g_land.h->ntypes > MAXTREES) {
    TOO_BIG("tree types", g_land.h->ntypes);
    return;
  }
  for (uint32_t i = 0; i < g_land.h->ntypes; i++) {
    s_impBase[i] = n;
    for (uint32_t k = 0; k < ty[i].nview; k++) {
      if (n >= 48) {
        TOO_BIG("tree pictures", n);
        return;
      }
      g_imp[n++] = g_land.b + ty[i].imp + k * IMP_BYTES;
    }
  }
}

// ---- public
void sprite(float x, float y, float z, float size, int r, int g, int b, int alpha, int spr, int gain, int flags) {
  world_sprite(x, y, z, size, r, g, b, alpha, spr, gain, flags & SPRITE_ADD, flags & SPRITE_NO_MIRROR);
}
void screen_sprite(float px, float py, float w, float radius, int r, int g, int b, int alpha, int spr, int gain, int flags) {
  add_splat(px, py, w, radius, r, g, b, alpha, spr, gain, flags & SPRITE_ADD, flags & SPRITE_NO_MIRROR);
}
void mesh(const MeshObj &o, float x, float y, float z, float yaw) { submit_mesh(o, x, y, z, yaw); }
const MeshObj *find_mesh(uint32_t tag, const MeshObj *after) {
  const MeshObj *o = at<MeshObj>(g_land.h->objs), *e = o + g_land.h->nobjs;
  for (o = after ? after + 1 : o; o < e; o++)
    if (o->dyn == tag) return o;
  return nullptr;
}

} // namespace cinema
