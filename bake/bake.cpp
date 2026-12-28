// The offline baker: terrain, ray-traced light, meshes, trees, tree pictures and mountain panoramas become one pack per landscape.
#include "bake.h"
#include "sprites.h"
#include "optimize.h"
#include <dirent.h>
#include <unordered_map>

namespace cinema::bake {
// ---------------------------------------------------------------- output
static vector<uint8_t> out;
static uint32_t put(const void *p, size_t n) {
  while (out.size() & 63) out.push_back(0);
  uint32_t o = out.size();
  out.insert(out.end(), (const uint8_t *)p, (const uint8_t *)p + n);
  return o;
}
template <class A> static uint32_t put(const vector<A> &v) { return put(v.data(), v.size() * sizeof(A)); }
static std::string out_path(const char *dir, const char *name, const char *ext) { return std::string(dir) + "/" + name + ext; }
static bool save(const std::string &f) {
  FILE *o = fopen(f.c_str(), "wb");
  if (!o) {
    perror(f.c_str());
    exit(1);
  }
  const bool ok = fwrite(out.data(), 1, out.size(), o) == out.size();
  fclose(o);
  return ok;
}
void ppm(const std::string &f, int w, int h, const vector<V> &p) {
  FILE *o = fopen(f.c_str(), "wb");
  if (!o) {
    perror(f.c_str());
    exit(1);
  }
  fprintf(o, "P6 %d %d 255\n", w, h);
  for (auto &c : p) {
    uint8_t b[3] = {u8(c.x), u8(c.y), u8(c.z)};
    fwrite(b, 1, 3, o);
  }
  fclose(o);
}
static vector<uint8_t> read_title(const char *dir, const char *name, uint32_t wh[2]) {
  vector<uint8_t> b;
  FILE *q = fopen(out_path(dir, name, ".title").c_str(), "rb");
  if (!q) return b;
  if (fread(wh, 4, 2, q) == 2 && wh[0] <= 320 && wh[1] <= 240) {
    b.resize(wh[0] * wh[1]);
    if (fread(b.data(), 1, b.size(), q) != b.size()) b.clear();
  }
  fclose(q);
  return b;
}

// ---------------------------------------------------------------- terrain
float edge_fade(float x, float z) {
  float e = min(min(x, 256 - x), min(z, 256 - z));
  return sstep(0, 26, e);
}
float segment(float px, float pz, float ax, float az, float bx, float bz) {
  float dx = bx - ax, dz = bz - az, t = clamp(((px - ax) * dx + (pz - az) * dz) / (dx * dx + dz * dz));
  return hypotf(px - ax - dx * t, pz - az - dz * t);
}
V natural_ground(const Spot &s, V base) {
  const V sand = hexc(0xc2ab84), rock = mix(hexc(0x6f675f), hexc(0x9a9086), s.fine);
  V a = mix(base, rock, sstep(.80f, .62f, s.up + (s.fine - .5f) * .15f));
  a = mix(sand, a, sstep(.12f, .65f, s.h + (s.fine - .5f) * .6f));
  if (s.h < 0) {
    a = mix(hexc(0x8a8458), hexc(0x2c4a3c), sstep(0, -3.5f, s.h));
    a = a * (.7f + .6f * s.fine);
  }
  return a;
}
void Land::begin(const char *n, const Look &l, int seed, std::function<float(float, float)> f) {
  name = n;
  look = &l;
  R = Random(seed);
  const float az = l.sunAz * PI / 180, el = l.sunEl * PI / 180;
  toSun = V(sinf(az) * cosf(el), sinf(el), cosf(az) * cosf(el));
  hm.resize(512 * 512);
  pfor(512, [&](int z) {
    for (int x = 0; x < 512; x++) hm[z * 512 + x] = f(x * CELL, z * CELL);
  });
}
float Land::Hs(int x, int z) const { return hm[(z & 511) * 512 + (x & 511)]; }
float Land::height(float x, float z) const {
  x = x / CELL;
  z = z / CELL;
  int ix = floorf(x), iz = floorf(z);
  float fx = x - ix, fz = z - iz;
  return mix(mix(Hs(ix, iz), Hs(ix + 1, iz), fx), mix(Hs(ix, iz + 1), Hs(ix + 1, iz + 1), fx), fz);
}
bool Land::clearOf(float x, float z, float m) const {
  for (auto &o : mesh.o) {
    if (o.dyn) continue;
    float r = 0;
    for (int i = o.v0; i < o.v1; i++) r = max(r, hypotf(mesh.v[i].p.x - o.origin.x, mesh.v[i].p.z - o.origin.z));
    if (hypotf(x - o.origin.x, z - o.origin.z) < r * .8f + m) return false;
  }
  return true;
}

// ---------------------------------------------------------------- trees
void Land::place(int type, float x, float z, float s, V tint) { insts.push_back({V(x, height(x, z) - .05f, z), s, type, tint}); }
void Land::plant(int n, vector<int> ty, float smin, float smax, float gap, std::function<float(float, float, float)> dens) {
  for (int i = 0; i < n; i++) {
    float x = R.r(4, 252), z = R.r(4, 252), h = height(x, z);
    if (h < .35f || (keepClear && keepClear(x, z)) || R.f() > dens(x, z, h) || !clearOf(x, z, 1.5f)) continue;
    bool ok = true;
    for (auto &t : insts)
      if (hypotf(t.p.x - x, t.p.z - z) < gap) {
        ok = false;
        break;
      }
    if (!ok) continue;
    float g = R.r(.88f, 1.08f);
    place(ty[R.u() % ty.size()], x, z, R.r(smin, smax), V(g * R.r(.96f, 1.04f), g, g * R.r(.96f, 1.04f)));
  }
}
int Land::add(Tree t) {
  trees.push_back(std::move(t));
  return trees.size() - 1;
}
Tree Land::finish(vector<Leaf> &L, vector<TBranch> &B, int spr, float sway, int keep, Random &R, bool snow) {
  Tree t;
  t.spr = spr;
  t.sway = sway;
  t.b = B;
  for (int i = L.size() - 1; i > 0; i--) std::swap(L[i], L[R.u() % (i + 1)]);
  if ((int)L.size() > keep) L.resize(keep);
  V lo(1e9, 1e9, 1e9), hi(-1e9, -1e9, -1e9);
  for (auto &l : L) {
    lo = V(min(lo.x, l.p.x), min(lo.y, l.p.y), min(lo.z, l.p.z));
    hi = V(max(hi.x, l.p.x), max(hi.y, l.p.y), max(hi.z, l.p.z));
  }
  t.cen = (lo + hi) * .5f;
  t.rad = (hi - lo) * .5f;
  t.h = hi.y;
  t.r = max(t.rad.x, t.rad.z);
  t.s.resize(L.size());
  V sun = look->sun, amb = look->amb;
  int n = L.size();
  pfor(n, [&](int i) {
    auto &l = L[i];
    float ts = 0, up = 0, side = 0;
    for (int j = 0; j < n; j++)
      if (j != i) {
        V d = L[j].p - l.p;
        float a = dot(d, toSun);
        if (a > 0) {
          float q = dot(d, d) - a * a;
          ts += expf(-q / (L[j].r * L[j].r * .7f));
        }
        if (d.y > 0) {
          float q = d.x * d.x + d.z * d.z;
          up += expf(-q / (L[j].r * L[j].r * 1.2f));
        }
        side += expf(-dot(d, d) / (1.0f));
      }
    float dens = n / 900.f;
    float st = expf(-ts * .42f / max(.4f, dens)), ao = .35f + .65f * expf(-up * .20f / max(.4f, dens));
    ao *= .55f + .45f * expf(-side * .02f / max(.4f, dens));
    V out = norm(l.p - t.cen);
    float wrap = clamp(.55f + .45f * dot(out, toSun));
    V c = l.c * (sun * (st * wrap * 1.05f) + amb * ao * 1.25f);
    if (snow) {
      float s = expf(-up * .45f) * sstep(-.3f, .6f, out.y + .4f);
      V sc = V(.92f, .94f, 1) * (sun * (st * .7f) + amb * 1.3f);
      c = mix(c, sc, clamp(s * 1.2f));
    }
    c = gam(c);
    t.s[i] = {(int16_t)(l.p.x * 256), (int16_t)(l.p.y * 256), (int16_t)(l.p.z * 256), u8(c.x), u8(c.y), u8(c.z), (uint8_t)clamp(l.r * 64, 4, 255)};
  });
  for (auto &b : t.b) {
    V a(b.a[0] / 256.f, b.a[1] / 256.f, b.a[2] / 256.f);
    float up = 0;
    for (auto &l : L) {
      V d = l.p - a;
      if (d.y > 0 && d.x * d.x + d.z * d.z < .5f) up += 1;
    }
    float s = expf(-up * .10f);
    V c = V(lin(b.r / 255.f), lin(b.g / 255.f), lin(b.bl / 255.f)) * (look->sun * (.45f * s) + look->amb * (.5f + .5f * s));
    c = gam(c);
    b.r = u8(c.x);
    b.g = u8(c.y);
    b.bl = u8(c.z);
  }
  return t;
}
static void br(vector<TBranch> &B, V a, V b, float ra, float rb, V c, int l) {
  TBranch t;
  V p[2] = {a, b};
  for (int k = 0; k < 2; k++) {
    int16_t *q = k ? t.b : t.a;
    q[0] = p[k].x * 256;
    q[1] = p[k].y * 256;
    q[2] = p[k].z * 256;
  }
  t.ra = clamp(ra * 128, 1, 255);
  t.rb = clamp(rb * 128, 1, 255);
  c = gam(c);
  t.r = u8(c.x);
  t.g = u8(c.y);
  t.bl = u8(c.z);
  t.lvl = l;
  B.push_back(t);
}
static void grow(Random &R, const TreeShape &P, V p, V d, float len, float rad, int lvl, vector<TBranch> &B, vector<Leaf> &L) {
  int ns = lvl == 0 ? 3 : 2;
  V q = p;
  float r = rad;
  for (int i = 0; i < ns; i++) {
    d = norm(d + R.dir() * (lvl ? .28f : .16f) + V(0, lvl > 1 ? -P.droop : .10f, 0));
    V e = q + d * (len / ns);
    float r2 = r * .84f;
    br(B, q, e, r, r2, P.bark * R.r(.8f, 1.15f), lvl);
    q = e;
    r = r2;
    if (lvl >= P.depth - 1 && q.y > P.len * .95f)
      for (int k = 0; k < P.perTip; k++) L.push_back({q + R.dir() * (P.jit * sqrtf(R.f())), P.leafr * R.r(.75f, 1.25f), P.col(R)});
  }
  if (lvl < P.depth) {
    int n = lvl == 0 ? 4 : (R.f() < .45f ? 3 : 2);
    float a0 = R.r(0, 6.28f);
    V u = norm(cross(d, fabsf(d.y) < .9f ? V(0, 1, 0) : V(1, 0, 0))), w = cross(d, u);
    for (int i = 0; i < n; i++) {
      float a = a0 + i * 2 * PI / n + R.r(-.4f, .4f), s = P.spread * R.r(.75f, 1.2f);
      V nd = norm(d * cosf(s) + (u * cosf(a) + w * sinf(a)) * sinf(s));
      grow(R, P, q, nd, len * R.r(.66f, .86f), r * .68f, lvl + 1, B, L);
    }
  }
}
int Land::broad(int seed, const TreeShape &P, int spr, int keep, float sway, bool snow) {
  Random R(seed);
  vector<TBranch> B;
  vector<Leaf> L;
  grow(R, P, V(0, -.3f, 0), norm(V(R.r(-.15f, .15f), 1, R.r(-.15f, .15f))), P.len, P.rad, 0, B, L);
  return add(finish(L, B, spr, sway, keep, R, snow));
}
int Land::conifer(int seed, float h, float rad, V col, int n, bool snow) {
  Random R(seed);
  vector<TBranch> B;
  vector<Leaf> L;
  V bark = hexc(0x5a4030);
  br(B, V(0, -.3f, 0), V(0, h * .5f, 0), h * .022f, h * .014f, bark, 0);
  br(B, V(0, h * .5f, 0), V(0, h * .86f, 0), h * .014f, h * .004f, bark, 0);
  for (int i = 0; i < n; i++) {
    float t = powf(R.f(), .75f);
    t = 1 - t;
    float y = h * (.12f + .88f * t);
    float rr = rad * (1 - t) * (.75f + .25f * sinf(t * 40));
    float a = R.r(0, 6.28f), q = rr * sqrtf(R.r(.25f, 1));
    L.push_back({V(cosf(a) * q, y - q * .28f, sinf(a) * q), h * .050f * R.r(.7f, 1.2f) * (1.3f - .95f * t), col * R.r(.65f, 1.25f)});
  }
  return add(finish(L, B, 3, .25f, n, R, snow));
}
int Land::pine(int seed, float h, int n) {
  Random R(seed);
  vector<TBranch> B;
  vector<Leaf> L;
  V bark = hexc(0x6b4632);
  V p(0, -.3f, 0), d = norm(V(.35f, 1, .1f));
  for (int i = 0; i < 7; i++) {
    float t = i / 7.f;
    d = norm(d + V(R.r(-.5f, .5f), .35f, R.r(-.5f, .5f)));
    V q = p + d * (h / 7);
    br(B, p, q, h * .035f * (1 - t * .7f), h * .035f * (1 - (t + .14f) * .7f), bark, 0);
    p = q;
    if (i >= 2) {
      int k = i == 6 ? 1 : 2;
      for (int j = 0; j < k; j++) {
        float a = R.r(0, 6.28f) + j * 3;
        float l = i == 6 ? 0 : h * .34f * (1.15f - t);
        V e = p + V(cosf(a) * l, h * .05f, sinf(a) * l);
        if (l > 0) br(B, p, e, h * .014f, h * .006f, bark, 1);
        float pr = h * .22f * (1.15f - t * .5f);
        for (int m = 0; m < n / 9; m++) {
          float an = R.r(0, 6.28f), q2 = pr * sqrtf(R.f());
          L.push_back({e + V(cosf(an) * q2, R.r(-.02f, .10f) * h * (1 - q2 / pr * .6f), sinf(an) * q2), h * .05f * R.r(.7f, 1.2f),
                       mix(hexc(0x2f5a35), hexc(0x5f8a3c), R.f())});
        }
      }
    }
  }
  return add(finish(L, B, 3, .25f, n, R, false));
}

// ---------------------------------------------------------------- ray casts for the baked light
static bool triHit(const Land::Tri &t, V o, V d, float tm) {
  V p = cross(d, t.e2);
  float det = dot(t.e1, p);
  if (fabsf(det) < 1e-9f) return false;
  float iv = 1 / det;
  V s = o - t.a;
  float u = dot(s, p) * iv;
  if (u < 0 || u > 1) return false;
  V q = cross(s, t.e1);
  float v = dot(d, q) * iv;
  if (v < 0 || u + v > 1) return false;
  float h = dot(t.e2, q) * iv;
  return h > .02f && h < tm;
}
void Land::build_bvh() {
  bvh.clear();
  vector<V> mid(tris.size());
  for (size_t i = 0; i < tris.size(); i++) mid[i] = tris[i].a + (tris[i].e1 + tris[i].e2) * (1 / 3.f);
  order.resize(tris.size());
  for (size_t i = 0; i < order.size(); i++) order[i] = i;
  std::function<int(int, int)> split = [&](int a, int b) {
    const int me = bvh.size();
    V lo(1e9f, 1e9f, 1e9f), hi(-1e9f, -1e9f, -1e9f);
    for (int i = a; i < b; i++)
      for (int k = 0; k < 3; k++) {
        const Tri &t = tris[order[i]];
        const V p = k == 0 ? t.a : k == 1 ? t.a + t.e1 : t.a + t.e2;
        lo = V(min(lo.x, p.x), min(lo.y, p.y), min(lo.z, p.z)), hi = V(max(hi.x, p.x), max(hi.y, p.y), max(hi.z, p.z));
      }
    bvh.push_back({lo, hi, a, b, 0});
    if (b - a <= 4) return me;
    const V d = hi - lo;
    float V::*ax = d.x > d.y && d.x > d.z ? &V::x : d.y > d.z ? &V::y : &V::z;
    std::nth_element(order.begin() + a, order.begin() + (a + b) / 2, order.begin() + b, [&](int p, int q) { return mid[p].*ax < mid[q].*ax; });
    split(a, (a + b) / 2);
    const int right = split((a + b) / 2, b);
    bvh[me].right = right;
    return me;
  };
  if (order.size()) split(0, order.size());
}
bool Land::meshOcc(V o, V d, float tm, bool frontOnly) const { // frontOnly: what the engine culls does not hide anything
  if (bvh.empty()) return false;
  auto inv = [](float x) { return 1 / (fabsf(x) < 1e-8f ? 1e-8f : x); };
  const V k(inv(d.x), inv(d.y), inv(d.z));
  int stack[64], n = 0;
  stack[n++] = 0;
  while (n) {
    const int me = stack[--n];
    const Node &b = bvh[me];
    const float x0 = (b.lo.x - o.x) * k.x, x1 = (b.hi.x - o.x) * k.x, y0 = (b.lo.y - o.y) * k.y, y1 = (b.hi.y - o.y) * k.y, z0 = (b.lo.z - o.z) * k.z,
                z1 = (b.hi.z - o.z) * k.z;
    const float t0 = max(max(min(x0, x1), min(y0, y1)), min(z0, z1)), t1 = min(min(max(x0, x1), max(y0, y1)), max(z0, z1));
    if (t1 < max(t0, 0.f) || t0 > tm) continue;
    if (b.right) {
      stack[n++] = b.right, stack[n++] = me + 1;
      continue;
    }
    for (int i = b.a; i < b.b; i++) {
      const Tri &t = tris[order[i]];
      if (frontOnly && dot(cross(t.e1, t.e2), d) <= 0) continue;
      if (triHit(t, o, d, tm)) return true;
    }
  }
  return false;
}
bool Land::terrOcc(V o, V d, float tm) {
  float t = .4f;
  while (t < tm) {
    V p = o + d * t;
    if (p.y > 60) return false;
    float h = height(p.x, p.z);
    if (h > p.y) return true;
    t += max(.25f, (p.y - h) * .4f);
  }
  return false;
}
float Land::treeTrans(V o, V d) {
  float k = 1;
  for (auto &i : insts) {
    auto &t = trees[i.type];
    V c = i.p + t.cen * i.s - o, r = t.rad * i.s;
    V a(c.x / r.x, c.y / r.y, c.z / r.z), b(d.x / r.x, d.y / r.y, d.z / r.z);
    float B = dot(a, b), A = dot(b, b);
    if (B <= 0) continue;
    float q = dot(a, a) - B * B / A;
    if (q < 1.05f) {
      V h = o + d * (B / A);
      float n = fbm(h.x * 1.7f + h.y, h.z * 1.7f + h.y, 3, 77);
      k *= mix(1.f, .22f, sstep(1.05f, .45f, q + (n - .5f) * .9f));
    }
    if (k < .05f) break;
  }
  return k;
}

// ---------------------------------------------------------------- pictures of trees
// Renders a tree (all leaves and branches, depth sorted) from nv directions into small pictures.
static vector<V> impDbg;
static void impostor(const Tree &t, TreeType &o, int nv) {
  float H = 0, Rm = 0;
  for (auto &q : t.s) {
    float r = q.size / 64.f;
    H = max(H, q.y / 256.f + r * .8f);
    Rm = max(Rm, hypotf(q.x / 256.f, q.z / 256.f) + r * .8f);
  }
  float half = max(H * .5f, Rm) * 1.05f, cy = H * .5f;
  const int N = 256;
  vector<uint8_t> blk;
  vector<vector<V>> im(nv);
  vector<vector<float>> al(nv);
  static float SA[NSPR][64][64], SL[NSPR][64][64];
  static bool have[NSPR];
  if (!have[t.spr]) {
    have[t.spr] = true;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) sprite(t.spr, (x + .5f) / 32 - 1, (y + .5f) / 32 - 1, SA[t.spr][y][x], SL[t.spr][y][x]);
  }
  float la = 0, lw = 0;
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      la += SA[t.spr][y][x] * (SL[t.spr][y][x] + .1f);
      lw += SA[t.spr][y][x];
    }
  la /= lw; // mean brightness of a leaf sprite
  pfor(nv, [&](int k) {
    float a = k * 2 * PI / nv;
    V fw(sinf(a), 0, cosf(a)), rt(fw.z, 0, -fw.x);
    struct D {
      float x, y, z, r;
      V c;
      bool leaf;
    };
    vector<D> d;
    for (auto &q : t.s) {
      V p(q.x / 256.f, q.y / 256.f, q.z / 256.f);
      d.push_back({dot(p, rt), p.y, dot(p, fw), q.size / 64.f, V(q.r, q.g, q.b), true});
    }
    for (auto &b : t.b) {
      V A(b.a[0] / 256.f, b.a[1] / 256.f, b.a[2] / 256.f), Bb(b.b[0] / 256.f, b.b[1] / 256.f, b.b[2] / 256.f);
      int n = 2 + len(Bb - A) / .05f;
      for (int i = 0; i <= n; i++) {
        float u = (float)i / n;
        V p = mix(A, Bb, u);
        d.push_back({dot(p, rt), p.y, dot(p, fw), mix(b.ra / 128.f, b.rb / 128.f, u), V(b.r, b.g, b.bl), false});
      }
    }
    std::sort(d.begin(), d.end(), [](const D &a, const D &b) { return a.z > b.z; });
    auto &I = im[k];
    auto &A = al[k];
    I.assign(N * N, V());
    A.assign(N * N, 0);
    const float s = N * .5f / half;
    for (auto &q : d) {
      float cx = N * .5f + q.x * s, yy = N * .5f - (q.y - cy) * s, r = max(q.r * s, .5f);
      for (int y = max(0, (int)(yy - r)); y <= min(N - 1, (int)(yy + r)); y++)
        for (int x = max(0, (int)(cx - r)); x <= min(N - 1, (int)(cx + r)); x++) {
          float u = (x + .5f - cx) / r, v = (y + .5f - yy) / r;
          if (fabsf(u) >= 1 || fabsf(v) >= 1) continue;
          float a, l;
          if (q.leaf) {
            int sx = (u + 1) * 32, sy = (v + 1) * 32;
            a = SA[t.spr][sy][sx] * .98f;
            l = SL[t.spr][sy][sx] + .1f;
          } else {
            a = u * u + v * v < 1;
            l = u < 0 ? 1.1f : .72f;
          }
          V &c = I[y * N + x];
          float &al_ = A[y * N + x];
          c = c * (1 - a) + q.c * (l * a);
          al_ = al_ * (1 - a) + a;
        }
    }
  });
  V m;
  float w = 0;
  for (int k = 0; k < nv; k++)
    for (int i = 0; i < N * N; i++) {
      m = m + im[k][i];
      w += al[k][i];
    }
  m = m * (1 / w);
  V base = m * (1 / la);
  float ml = dot(m, V(.3f, .59f, .11f));
  o.ir = clamp(base.x, 0, 255);
  o.ig = clamp(base.y, 0, 255);
  o.ib = clamp(base.z, 0, 255);
  o.nview = nv;
  o.ihalf = half;
  o.icy = cy;
  blk.resize(IMP_BYTES * nv);
  for (int k = 0; k < nv; k++) {
    uint8_t *e = blk.data() + k * IMP_BYTES;
    uint16_t *tx = (uint16_t *)(e + IMP_EXT * 2);
    int col = 0;
    for (int n = 64; n >= 16; n /= 2) {
      int f = N / n;
      for (int x = 0; x < n; x++, col++) {
        int lo = 255, hi = 0;
        for (int y = 0; y < n; y++) {
          V c;
          float a = 0;
          for (int j = 0; j < f; j++)
            for (int i = 0; i < f; i++) {
              int q = (y * f + j) * N + x * f + i;
              c = c + im[k][q];
              a += al[k][q];
            }
          float L = a > .01f ? la * dot(c, V(.3f, .59f, .11f)) / a / ml - .1f : 0;
          a /= f * f;
          a = clamp(a * 1.08f);
          if (x == 0 || y == 0 || x == n - 1 || y == n - 1) a *= .3f;
          uint8_t A = u8(a);
          if (A >= 4) {
            if (lo == 255) lo = y;
            hi = y;
          }
          *tx++ = A << 8 | u8(L);
          if (n == 64) impDbg.push_back(V(.35f, .45f, .6f) * (1 - a) + base * (1 / 255.f) * ((clamp(L) + .1f) * a));
        }
        e[col * 2] = lo;
        e[col * 2 + 1] = hi;
      }
    }
  }
  o.imp = put(blk);
}

// ---------------------------------------------------------------- light, clusters and the pack
bool Land::draft = false;
bool Land::write(const char *dir) {
  const int views = trees.size() > 7 ? 2 : 4;
  if (getenv("CINEMA_NO_OPTIMIZE")) optimize = false; // to compare pictures with and without
  // mesh light
  for (auto &o : mesh.o)
    if (!o.dyn) // moving things cast no baked shadow
      for (int i = o.i0; i < o.i1; i += 3) {
        const V a = mesh.v[mesh.ix[i]].p;
        tris.push_back({a, mesh.v[mesh.ix[i + 1]].p - a, mesh.v[mesh.ix[i + 2]].p - a});
      }
  build_bvh();
  vector<MeshV> mv(mesh.v.size());
  pfor(mesh.v.size(), [&](int i) {
    auto &v = mesh.v[i];
    Random r(i + 1);
    bool dyn = false;
    for (auto &o : mesh.o)
      if (o.dyn && i >= o.v0 && i < o.v1) dyn = true;
    float s = 0, a = 0;
    V o = v.p + v.n * .06f;
    const int N = draft ? 16 : 96, NS = draft ? 2 : 16;
    for (int k = 0; k < N; k++) {
      V d = norm(v.n + r.dir());
      float w = .55f + .45f * d.y;
      bool oc = !dyn && meshOcc(o, d, 6);
      if (!oc) a += w;
      else a += .12f;
    }
    a /= N;
    float nl = dot(v.n, toSun);
    if (nl > 0 && !dyn)
      for (int k = 0; k < NS; k++) {
        V d = norm(toSun + r.dir() * .03f);
        if (!meshOcc(o, d, 60) && !terrOcc(o, d, 120)) s += 1.f / NS;
      }
    if (dyn) s = 1;
    if (!dyn && nl > 0) s *= treeTrans(o, toSun);
    V fill = lampFill * a;
    V c = gam(v.c * (look->sun * (max(0.f, nl) * s) + look->amb * a * 1.35f + fill));
    if (v.e > 0) c = gam(v.c);
    mv[i] = {v.p.x, v.p.y, v.p.z, u8(c.x), u8(c.y), u8(c.z), (uint8_t)v.e};
  });
  vector<MeshObj> mo;
  for (size_t k = 0; k < mesh.o.size(); k++) {
    auto &o = mesh.o[k];
    V c;
    float r = 0;
    for (int i = o.v0; i < o.v1; i++) c = c + mesh.v[i].p;
    c = c * (1.f / (o.v1 - o.v0));
    if (o.dyn) c = o.origin;
    for (int i = o.v0; i < o.v1; i++) r = max(r, len(mesh.v[i].p - c));
    if (o.dyn)
      for (int i = o.v0; i < o.v1; i++) {
        mv[i].x -= o.origin.x;
        mv[i].y -= o.origin.y;
        mv[i].z -= o.origin.z;
      }
    mo.push_back({(uint32_t)o.v0, (uint32_t)(o.v1 - o.v0), (uint32_t)o.i0, (uint32_t)(o.i1 - o.i0), c.x, c.y, c.z, r, o.dyn, 0, 0, 0, 2, 0, 0, 0});
  }
  // drop what cannot be seen; see optimize.cpp
  const Eyes eyes(optimize ? camera : nullptr, yawLimit, [&](float x, float z) { return height(x, z); });
  const size_t before = mesh.ix.size() / 3, trees0 = insts.size();
  vector<uint16_t> mi;
  {
    vector<MeshV> nv;
    for (auto &o : mo) {
      vector<MeshV> v(mv.begin() + o.v0, mv.begin() + o.v0 + o.nv);
      vector<uint32_t> ix;
      for (uint32_t i = 0; i < o.ni; i++) ix.push_back(mesh.ix[o.i0 + i] - o.v0);
      if (eyes.pos.size()) {
        if (!o.dyn)
          remove_hidden(v, ix, eyes, look->mirror, [&](V p, V d, float l) { return meshOcc(p, d, l, true) || terrOcc(p, d, min(l, 200.f)); });
        const V at(o.cx, o.cy, o.cz);
        simplify(v, ix, [&](V p) { return max(4.f, o.dyn ? eyes.distance(at) - 3 : eyes.distance(p)) / FOCAL * pixels; }, colours);
      }
      if (v.size() > 65535) {
        fprintf(stderr, "ERROR: %s: a single object has %zu vertices, the limit is 65535\n", name, v.size());
        return false;
      }
      o.v0 = nv.size(), o.nv = v.size(), o.i0 = mi.size(), o.ni = ix.size();
      nv.insert(nv.end(), v.begin(), v.end()), mi.insert(mi.end(), ix.begin(), ix.end());
    }
    mv = nv;
    if (eyes.pos.size())
      insts.erase(std::remove_if(insts.begin(), insts.end(),
                                 [&](const Inst &i) {
                                   const Tree &t = trees[i.type];
                                   const float rad = t.r * i.s * 1.8f + 1, top = t.h * i.s;
                                   if (!eyes.in_view(i.p, rad)) return true;
                                   const float near = eyes.distance(i.p);
                                   if (near > 230) return true; // beyond the last tree the engine draws
                                   if (near < 15 || draft) return false;
                                   for (auto &e : eyes.pos) // hidden by a hill from everywhere?
                                     for (float y : {1.15f, .6f, .2f})
                                       for (float side : {-.8f, 0.f, .8f}) {
                                         const V c = i.p + V(0, top * y, 0), k = norm(cross(c - e, V(0, 1, 0))), q = c + k * (side * rad), d = q - e;
                                         const float l = len(d);
                                         if (!terrOcc(e, d * (1 / l), l - rad)) return false;
                                       }
                                   return true;
                                 }),
                  insts.end());
  }
  // split static objects into clusters that face the same way: a whole cluster is skipped before its vertices are transformed
  {
    vector<MeshV> nv;
    vector<uint16_t> ni;
    vector<MeshObj> no;
    for (auto &o : mo) {
      int nt = o.ni / 3;
      if (!nt) continue;
      auto P = [&](int t, int k) {
        const MeshV &q = mv[o.v0 + mi[o.i0 + t * 3 + k]];
        return V(q.x, q.y, q.z);
      };
      vector<V> N(nt);
      vector<int> cl(nt, -1);
      for (int t = 0; t < nt; t++) {
        V n = cross(P(t, 1) - P(t, 0), P(t, 2) - P(t, 0));
        float l = len(n);
        N[t] = l > 1e-9f ? n * (1 / l) : V(0, 1, 0);
      }
      vector<vector<int>> C2;
      if (o.dyn) {
        C2.emplace_back();
        for (int t = 0; t < nt; t++) C2[0].push_back(t);
      } else {
        vector<int> rest;
        for (float lim : {.85f, .5f}) {
          for (;;) {
            int best = -1, bn = 0;
            V bd;
            for (int t = 0; t < nt; t += 1 + nt / 400)
              if (cl[t] < 0) {
                int n = 0;
                for (int u = 0; u < nt; u++)
                  if (cl[u] < 0 && dot(N[u], N[t]) > lim) n++;
                if (n > bn) {
                  bn = n;
                  best = t;
                  bd = N[t];
                }
              }
            if (best < 0 || bn < 24) break;
            C2.emplace_back();
            for (int u = 0; u < nt; u++)
              if (cl[u] < 0 && dot(N[u], bd) > lim) {
                cl[u] = C2.size();
                C2.back().push_back(u);
              }
          }
        }
        for (int t = 0; t < nt; t++)
          if (cl[t] < 0) rest.push_back(t);
        if (rest.size()) C2.push_back(rest);
      }
      for (auto &L : C2) {
        MeshObj q = o;
        q.v0 = nv.size();
        q.i0 = ni.size();
        std::unordered_map<int, int> mp;
        for (int t : L)
          for (int k = 0; k < 3; k++) {
            int id = mi[o.i0 + t * 3 + k];
            auto it = mp.find(id);
            if (it == mp.end()) {
              it = mp.emplace(id, (int)mp.size()).first;
              nv.push_back(mv[o.v0 + id]);
            }
            ni.push_back(it->second);
          }
        q.nv = nv.size() - q.v0;
        q.ni = ni.size() - q.i0;
        if (!o.dyn) {
          V c;
          for (uint32_t i = q.v0; i < nv.size(); i++) c = c + V(nv[i].x, nv[i].y, nv[i].z);
          c = c * (1.f / q.nv);
          float r = 0;
          for (uint32_t i = q.v0; i < nv.size(); i++) r = max(r, len(V(nv[i].x, nv[i].y, nv[i].z) - c));
          q.cx = c.x;
          q.cy = c.y;
          q.cz = c.z;
          q.rad = r;
          V a;
          for (int t : L) a = a + N[t];
          a = norm(a);
          float md = 1, mt = -1e9f;
          for (int t : L) md = min(md, dot(N[t], a));
          if (md > .1f) {
            for (int t : L) mt = max(mt, dot(c - P(t, 0), N[t]) / dot(a, N[t]));
            V ap = c - a * mt;
            q.ax = a.x;
            q.ay = a.y;
            q.az = a.z;
            q.cut = sqrtf(max(0.f, 1 - md * md)) + .002f;
            q.px = ap.x;
            q.py = ap.y;
            q.pz = ap.z;
          }
        }
        no.push_back(q);
      }
    }
    printf("%s: %zu objects %zu verts -> %zu clusters %zu verts\n", name, mo.size(), mv.size(), no.size(), nv.size());
    mv = nv;
    mi = ni;
    mo = no;
  }
  // terrain light + material
  vector<V> col(512 * 512);
  V dirs[24];
  {
    Random r(9);
    for (int i = 0; i < 24; i++) {
      float a = i * 2 * PI / 12 + (i >= 12 ? .26f : 0), e = i < 12 ? .35f : .95f;
      dirs[i] = V(cosf(a) * cosf(e), sinf(e), sinf(a) * cosf(e));
    }
  }
  auto normal = [&](int x, int z) { return norm(V(Hs(x - 1, z) - Hs(x + 1, z), 4 * CELL * .5f, Hs(x, z - 1) - Hs(x, z + 1))); };
  auto light = [&](int x, int z, Random &r) {
    const V n = normal(x, z), o = V(x * CELL, Hs(x, z), z * CELL) + n * .15f;
    float ao = 0, wt = 0;
    for (int i = 0; i < 24; i += draft ? 3 : 1) {
      const V &d = dirs[i];
      const float w = dot(n, d);
      if (w <= 0) continue;
      wt += w;
      if (!terrOcc(o, d, 26) && !meshOcc(o, d, 14)) ao += w;
    }
    ao /= max(.01f, wt);
    ao *= .45f + .55f * treeTrans(o, V(0, 1, 0));
    float s = 0, nl = dot(n, toSun);
    if (nl > 0) {
      const int rays = draft ? 1 : 6;
      for (int k = 0; k < rays; k++) {
        V d = norm(toSun + r.dir() * .02f);
        if (!terrOcc(o, d, 160) && !meshOcc(o, d, 60)) s += 1.f / rays;
      }
      if (s > 0) s *= treeTrans(o, toSun);
    }
    V L = look->sun * (max(0.f, nl) * s) + look->amb * (ao * 1.15f);
    for (auto &q : mesh.o)
      for (int i = q.v0; i < q.v1 && !q.dyn; i += 11) {
        auto &v = mesh.v[i];
        if (v.e <= 0) continue;
        const V d = v.p - o;
        const float q2 = dot(d, d);
        if (q2 > 160) continue;
        L = L + v.c * (max(0.f, dot(n, d)) / (q2 * sqrtf(q2) + .6f) * v.e * lampGlow);
      }
    return L;
  };
  const int ds = draft ? 4 : 1; // a draft lights every 16th point and interpolates
  vector<V> coarse(draft ? 128 * 128 : 0);
  if (draft)
    pfor(128, [&](int z) {
      Random r(z + 1);
      for (int x = 0; x < 128; x++) coarse[z * 128 + x] = light(x * ds, z * ds, r);
    });
  pfor(512, [&](int z) {
    Random r(z + 1);
    for (int x = 0; x < 512; x++) {
      const float h = Hs(x, z), X = x * CELL, Z = z * CELL;
      const V a = ground(Spot{X, Z, h, normal(x, z).y, fbm(X * .35f, Z * .35f, draft ? 3 : 5, 21), fbm(X * .06f, Z * .06f, 4, 31)});
      V L;
      if (draft) {
        auto c = [&](int i, int k) { return coarse[(((z >> 2) + k) & 127) * 128 + (((x >> 2) + i) & 127)]; };
        const float u = (x & 3) * .25f, v = (z & 3) * .25f;
        L = mix(mix(c(0, 0), c(1, 0), u), mix(c(0, 1), c(1, 1), u), v);
      } else L = light(x, z, r);
      col[z * 512 + x] = gam(a * L);
    }
  });
  LandHdr hd{};
  out.assign(sizeof hd, 0);
  hd.magic = MAGIC_LAND;
  vector<float> h = hm;
  vector<V> c = col;
  int n = 512;
  hd.hmax = *std::max_element(hm.begin(), hm.end());
  for (int m = 0; m < MAP_MIPS; m++) {
    vector<Texel> t(n * n);
    for (int z = 0; z < n; z++)
      for (int x = 0; x < n; x++) {
        int i = (((z >> 2) * (n >> 2) + (x >> 2)) << 4) | ((z & 3) << 2) | (x & 3);
        t[i] = {(int16_t)clamp(h[z * n + x] / H_SCALE, -32000, 32000), to565(c[z * n + x], hash2(x, z, m))};
      }
    hd.map[m] = put(t);
    vector<float> h2(n * n / 4);
    vector<V> c2(n * n / 4);
    for (int z = 0; z < n / 2; z++)
      for (int x = 0; x < n / 2; x++) {
        V s;
        float q = 0;
        for (int k = 0; k < 4; k++) {
          int i = (z * 2 + (k >> 1)) * n + x * 2 + (k & 1);
          s = s + lin(c[i]) * .25f;
          q += h[i] * .25f;
        }
        h2[z * n / 2 + x] = q;
        c2[z * n / 2 + x] = gam(s);
      }
    h = h2;
    c = c2;
    n /= 2;
  }
  // mountain panorama: march distant ridges with sub-pixel coverage
  {
    vector<uint8_t> p(PANO_W * PANO_H * 4);
    auto &far_ = far;
    const int SS = draft ? 1 : 3;
    vector<V> acc(PANO_W * PANO_H);
    vector<float> al(PANO_W * PANO_H);
    pfor(PANO_W, [&](int u) {
      for (int su = 0; su < SS; su++) {
        float a = ((u + (su + .5f) / SS) / PANO_W) * 2 * PI;
        float sx = sinf(a), sz = cosf(a);
        float top = 0;
        for (float d = 1600; d < 42000; d *= draft ? 1.01f : 1.0035f) {
          float X = sx * d, Z = sz * d, y = far_(X, Z);
          float row = y / d * FOCAL;
          if (row <= top) continue;
          float e = 25 + d * .002f;
          V n = norm(V(far_(X - e, Z) - far_(X + e, Z), 2 * e, far_(X, Z - e) - far_(X, Z + e)));
          float nn = fbm(X * .002f, Z * .002f, 5, 91);
          const V al_ = farGround(FarSpot{X, Z, y, n.y, nn});
          float nl = max(0.f, dot(n, norm(V(toSun.x, toSun.y + .12f, toSun.z))));
          V L = look->sun * nl * .95f + look->amb * (.55f + .45f * n.y);
          V cc = gam(al_ * L);
          float hz = 1 - expf(-d * farHaze - (.25f) * expf(-y / 500));
          cc = mix(cc, mix(V(look->fog), V(look->sky[1]), clamp(y / 3500)), clamp(hz));
          for (int r = (int)top; r <= (int)row && r < PANO_H; r++) {
            float cv = (min(row, r + 1.f) - max(top, (float)r)) / SS;
            int i = u * PANO_H + (PANO_H - 1 - r);
            acc[i] = acc[i] + cc * cv;
            al[i] += cv;
          }
          top = row;
          if (top >= PANO_H) break;
        }
      }
    });
    vector<V> dbg(PANO_W * PANO_H);
    for (int u = 0; u < PANO_W; u++)
      for (int r = 0; r < PANO_H; r++) {
        int i = u * PANO_H + r;
        p[i * 4] = u8(acc[i].x);
        p[i * 4 + 1] = u8(acc[i].y);
        p[i * 4 + 2] = u8(acc[i].z);
        p[i * 4 + 3] = u8(al[i]);
        dbg[r * PANO_W + (u + 1024) % 2048] = acc[i] + V(look->sky[1]) * (1 - al[i]);
      }
    hd.pano = put(p);
    ppm(out_path(dir, name, "_pano.ppm"), PANO_W, PANO_H, dbg);
  }
  hd.verts = put(mv);
  hd.nverts = mv.size();
  hd.idx = put(mi);
  hd.nidx = mi.size();
  hd.objs = put(mo);
  hd.nobjs = mo.size();
  vector<TSplat> ts;
  vector<TBranch> tb;
  vector<TreeType> tt;
  for (auto &t : trees) {
    tt.push_back({(uint32_t)ts.size(), (uint32_t)t.s.size(), (uint32_t)tb.size(), (uint32_t)t.b.size(), t.h, t.r, (uint32_t)t.spr, t.sway});
    impostor(t, tt.back(), views);
    ts.insert(ts.end(), t.s.begin(), t.s.end());
    tb.insert(tb.end(), t.b.begin(), t.b.end());
  }
  vector<TreeInst> ti;
  for (auto &i : insts)
    ti.push_back({i.p.x, i.p.y, i.p.z, i.s, (uint32_t)i.type, (uint8_t)clamp(i.tint.x * 128, 0, 255), (uint8_t)clamp(i.tint.y * 128, 0, 255),
                  (uint8_t)clamp(i.tint.z * 128, 0, 255), 0});
  int hidden = 0; // tufts that count towards the density but are never seen
  if (grass.density)
    for (int i = 0; i < 60000 && (int)scat.size() + hidden < grass.count; i++) {
      float x = R.r(grass.x0, grass.x1), z = R.r(grass.z0, grass.z1), hh = height(x, z);
      if (hh < grass.low || R.f() > grass.density(x, z, hh) || !clearOf(x, z, .3f)) continue;
      V tc = gam(lin(col[((int)(z / CELL)) * 512 + (int)(x / CELL)]) * grass.light);
      float sz = (hh < .5f ? R.r(.45f, .9f) : R.r(.22f, .5f)) * grass.size;
      tc = tc * grass.tint;
      if (!eyes.in_view(V(x, hh, z), 1)) {
        hidden++;
        continue;
      }
      scat.push_back({x, hh + sz * .7f, z, sz, u8(tc.x), u8(tc.y), u8(tc.z), SPR_GRASS});
    }
  {
    int n = impDbg.size() / 64;
    vector<V> d(n * 64);
    for (int x = 0; x < n; x++)
      for (int y = 0; y < 64; y++) d[y * n + x] = impDbg[x * 64 + y];
    ppm(out_path(dir, name, "_trees.ppm"), n, 64, d);
  }
  hd.splats = put(ts);
  hd.nsplats = ts.size();
  hd.branches = put(tb);
  hd.nbranches = tb.size();
  hd.types = put(tt);
  hd.ntypes = tt.size();
  hd.insts = put(ti);
  hd.ninsts = ti.size();
  hd.scatter = put(scat);
  hd.nscatter = scat.size();
  if (play) hd.play = put(play, sizeof *play);
  {
    uint32_t wh[2];
    auto b = read_title(dir, name, wh);
    if (b.size()) {
      hd.title = put(b);
      hd.title_w = wh[0];
      hd.title_h = wh[1];
    }
  }
  while (out.size() & 63) out.push_back(0);
  hd.size = out.size();
  memcpy(out.data(), &hd, sizeof hd);
  save(out_path(dir, name, ".pack"));
  ppm(out_path(dir, name, "_map.ppm"), 512, 512, col);
  if (out.size() > SLOT) {
    fprintf(stderr, "ERROR: %s is %zu KB, the limit is %u KB: fewer vertices, trees or grass\n", name, out.size() / 1024, SLOT / 1024);
    return false;
  }
  printf("@{\"type\":\"pack\",\"name\":\"%s\",\"kb\":%zu,\"mesh_tris\":%zu,\"mesh_tris_before\":%zu,\"trees_before\":%zu,\"mesh_verts\":%zu,"
         "\"clusters\":%zu,\"tree_types\":%zu,\"trees\":%zu,"
         "\"grass\":%zu,\"hmax\":%.1f}\n",
         name, out.size() / 1024, mi.size() / 3, before, trees0, mv.size(), mo.size(), tt.size(), ti.size(), scat.size(), hd.hmax);
  return true;
}

// ---------------------------------------------------------------- raw packs
RawPack::RawPack() { blobs.reserve(16); }
void RawPack::add(const char *blob, const void *p, size_t n, uint32_t w, uint32_t h) {
  if (out.empty()) out.resize(4096);
  RawBlob b{};
  snprintf(b.name, sizeof b.name, "%s", blob);
  b.off = put(p, n);
  b.size = n;
  b.w = w;
  b.h = h;
  blobs.push_back(b);
}
bool RawPack::write(const char *dir, const char *name) {
  uint32_t wh[2];
  auto t = read_title(dir, name, wh);
  if (t.size()) add("title", t, wh[0], wh[1]);
  while (out.size() & 63) out.push_back(0);
  RawHdr h{MAGIC_RAW, (uint32_t)out.size(), (uint32_t)blobs.size(), 0, {}};
  memcpy(out.data(), &h, 16);
  memcpy(out.data() + 16, blobs.data(), blobs.size() * sizeof(RawBlob));
  printf("@{\"type\":\"pack\",\"name\":\"%s\",\"kb\":%zu,\"blobs\":%zu}\n", name, out.size() / 1024, blobs.size());
  return save(out_path(dir, name, ".pack"));
}

// ---------------------------------------------------------------- textures every project uses
static vector<uint8_t> blueNoise() {
  const int N = 64;
  vector<float> e(N * N, 0);
  vector<uint8_t> r(N * N);
  vector<char> on(N * N, 0);
  Random R(4);
  vector<float> k(N * N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      int dx = min(x, N - x), dy = min(y, N - y);
      k[y * N + x] = expf(-(dx * dx + dy * dy) / (2 * 1.9f * 1.9f));
    }
  for (int i = 0; i < N * N; i++) e[i] = R.f() * 1e-3f;
  for (int n = 0; n < N * N; n++) {
    int b = -1;
    for (int i = 0; i < N * N; i++)
      if (!on[i] && (b < 0 || e[i] < e[b])) b = i;
    on[b] = 1;
    r[b] = n * 256 / (N * N);
    int bx = b % N, by = b / N;
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) e[y * N + x] += k[((y - by) & 63) * N + ((x - bx) & 63)];
  }
  return r;
}

static bool bake_common(const char *dir) {
  CommonHdr h{};
  out.assign(sizeof h, 0);
  h.magic = MAGIC_COMMON;
  {
    vector<uint16_t> c(65536);
    vector<float> d(65536);
    pfor(256, [&](int y) {
      for (int x = 0; x < 256; x++) {
        float u = x / 256.f * 5, v = y / 256.f * 5;
        float wx = fbm(u, v, 4, 50, 5), wy = fbm(u + 2.5f, v, 4, 60, 5);
        float f = fbm(u + wx * 1.6f, v + wy * 1.6f, 7, 1, 5, .55f);
        d[y * 256 + x] = f;
      }
    });
    vector<float> s = d;
    std::sort(s.begin(), s.end());
    float a = s[30000], b = s[62000];
    for (auto &f : d) f = sstep(0, 1, clamp((f - a) / (b - a)));
    for (int y = 0; y < 256; y++)
      for (int x = 0; x < 256; x++) {
        float o = 0;
        for (int k = 1; k < 8; k++) o += d[((y + k * 2) & 255) * 256 + ((x - k * 2) & 255)];
        float l = clamp(1.05f - o * .17f + d[y * 256 + x] * .12f);
        c[y * 256 + x] = u8(d[y * 256 + x]) << 8 | u8(l);
      }
    h.cloud = put(c);
  }
  {
    vector<int8_t> w(64 * 64 * 2);
    vector<float> q(64 * 64);
    for (int i = 0; i < 64 * 64; i++) q[i] = 0;
    Random R(3);
    for (int k = 0; k < 34; k++) {
      int kx = (int)(R.u() % 13) - 6, ky = (int)(R.u() % 9) + 1;
      float p = R.r(0, 6.28f), am = 1 / (1.f + hypotf(kx, ky) * .55f);
      for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) q[y * 64 + x] += am * sinf((kx * x + ky * y) * 2 * PI / 64 + p);
    }
    float m = 0;
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) m = max(m, fabsf(q[((y + 1) & 63) * 64 + x] - q[((y - 1) & 63) * 64 + x]));
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        w[(y * 64 + x) * 2] = clamp((q[y * 64 + ((x + 1) & 63)] - q[y * 64 + ((x - 1) & 63)]) / m * 127, -127, 127);
        w[(y * 64 + x) * 2 + 1] = clamp((q[((y + 1) & 63) * 64 + x] - q[((y - 1) & 63) * 64 + x]) / m * 127, -127, 127);
      }
    h.wave = put(w);
  }
  vector<V> dbg(NSPR * 32 * 32);
  for (int m = 0; m < 3; m++) {
    int n = 32 >> m;
    vector<uint16_t> s(NSPR * n * n);
    pfor(NSPR, [&](int i) {
      for (int x = 0; x < n; x++)
        for (int y = 0; y < n; y++) {
          float A = 0, L = 0;
          for (int k = 0; k < 16; k++) {
            float a, l;
            sprite(i, ((x + ((k & 3) + .5f) / 4) / n) * 2 - 1, ((y + ((k >> 2) + .5f) / 4) / n) * 2 - 1, a, l);
            A += a;
            L += a * l;
          }
          L = A > 0 ? L / A : 0;
          A /= 16;
          if (x == 0 || y == 0 || x == n - 1 || y == n - 1)
            if (i != 4) A *= .3f;
          s[i * n * n + x * n + y] = u8(A) << 8 | u8(L);
          if (!m) dbg[y * NSPR * 32 + i * 32 + x] = V(.2f, .3f, .4f) * (1 - A) + V(1, .8f, .8f) * (A * L);
        }
    });
    h.sprites[m] = put(s);
  }
  ppm(out_path(dir, "common", "_sprites.ppm"), NSPR * 32, 32, dbg);
  h.noise = put(blueNoise());
  {
    vector<int8_t> d(64 * 64);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++)
        d[y * 64 + x] = clamp((fbm(x / 8.f, y / 8.f, 3, 9, 8) + .6f * vnoise(x / 2.f, y / 2.f, 3, 32) - .8f) * 230, -127, 127);
    h.detail = put(d);
  }
  while (out.size() & 63) out.push_back(0);
  h.size = out.size();
  memcpy(out.data(), &h, sizeof h);
  printf("@{\"type\":\"pack\",\"name\":\"common\",\"kb\":%zu}\n", out.size() / 1024);
  return save(out_path(dir, "common", ".pack"));
}

// ---------------------------------------------------------------- linking
// Landscapes get fixed places, so that a rebake changes only the flash blocks of the pack that changed.
static bool link(const char *dir, const vector<std::string> &names) {
  out.resize(4096);
  Directory d{};
  d.magic = MAGIC;
  constexpr size_t STRIDE = 0x2C0000;
  static_assert(STRIDE >= SLOT);
  if (names.size() > MAXPACK) {
    fprintf(stderr, "ERROR: more than %d packs\n", MAXPACK);
    return false;
  }
  struct F {
    std::string n;
    vector<uint8_t> b;
    bool land;
  };
  vector<F> fs;
  for (auto &n : names) {
    F f{n, {}, false};
    FILE *q = fopen(out_path(dir, n.c_str(), ".pack").c_str(), "rb");
    if (!q) {
      fprintf(stderr, "ERROR: pack %s has not been baked\n", n.c_str());
      return false;
    }
    uint8_t b[4096];
    for (size_t k; (k = fread(b, 1, sizeof b, q)) > 0;) f.b.insert(f.b.end(), b, b + k);
    fclose(q);
    f.land = f.b.size() > 4 && *(const uint32_t *)f.b.data() == MAGIC_LAND;
    fs.push_back(std::move(f));
  }
  std::stable_sort(fs.begin(), fs.end(), [](const F &a, const F &b) { return a.land < b.land; });
  bool first = true;
  size_t land = 0;
  for (auto &f : fs) {
    size_t o = (out.size() + 4095) & ~4095;
    if (f.land) {
      if (first) land = (o + 0xFFFFF) & ~(size_t)0xFFFFF;
      else land += STRIDE;
      first = false;
      o = land;
    }
    out.resize(o, 0xff);
    PackRef &r = d.pack[d.n++];
    snprintf(r.name, sizeof r.name, "%s", f.n.c_str());
    r.off = o;
    r.size = f.b.size();
    out.insert(out.end(), f.b.begin(), f.b.end());
  }
  while (out.size() & 4095) out.push_back(0xff);
  memcpy(out.data(), &d, sizeof d);
  printf("@{\"type\":\"assets\",\"bytes\":%zu,\"packs\":%u}\n", out.size(), d.n);
  return save(out_path(dir, "assets", ".bin"));
}

int bake_main(int c, char **v, std::initializer_list<Pack> given) {
  vector<Pack> packs(given);
  static vector<std::string> names; // Pack keeps pointers
  if (DIR *d = opendir("scenes")) {
    while (dirent *e = readdir(d)) {
      const std::string f = e->d_name;
      if (f.size() > 5 && f[0] != '.' && f.substr(f.size() - 5) == ".json") names.push_back(f.substr(0, f.size() - 5));
    }
    closedir(d);
    std::sort(names.begin(), names.end());
  }
  for (auto &n : names)
    packs.push_back({n.c_str(), [](const char *name, const char *dir) {
                       std::string text;
                       FILE *f = fopen((std::string("scenes/") + name + ".json").c_str(), "rb");
                       char b[4096];
                       for (size_t k; f && (k = fread(b, 1, sizeof b, f)) > 0;) text.append(b, k);
                       if (f) fclose(f);
                       return bake_scene(text.c_str(), name, dir);
                     }});
  const std::string cmd = c > 1 ? v[1] : "";
  const char *dir = c > 2 ? v[2] : "build";
  if (cmd == "list") {
    puts("common");
    for (auto &p : packs) puts(p.name);
    return 0;
  }
  if (cmd == "link") {
    vector<std::string> n{"common"};
    for (auto &p : packs) n.push_back(p.name);
    return !link(dir, n);
  }
  if (cmd == "common") return !bake_common(dir);
  for (auto &p : packs)
    if (cmd == p.name) return !p.bake(p.name, dir);
  fprintf(stderr, "bake list | link <dir> | <pack> <dir>\n");
  return 2;
}

} // namespace cinema::bake
