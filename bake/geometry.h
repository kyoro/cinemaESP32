// Vectors, noise, random numbers and the mesh builder used by bakers.
#pragma once
#include "cinema/format.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace cinema::bake {
using std::max;
using std::min;
using std::vector;
constexpr float PI = 3.14159265f;
struct V {
  float x = 0, y = 0, z = 0;
  V() {}
  V(float a, float b, float c) : x(a), y(b), z(c) {}
  V(V3f v) : x(v.x), y(v.y), z(v.z) {}
};
inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V operator*(V a, V b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float len(V a) { return sqrtf(dot(a, a)); }
inline V norm(V a) { return a * (1.f / max(1e-9f, len(a))); }
inline V mix(V a, V b, float t) { return a + (b - a) * t; }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float clamp(float x, float a = 0, float b = 1) { return x < a ? a : x > b ? b : x; }
inline float sstep(float a, float b, float x) {
  x = clamp((x - a) / (b - a));
  return x * x * (3 - 2 * x);
}
inline float lin(float g) { return powf(max(g, 0.f), 2.2f); }
inline float gam(float l) { return powf(max(l, 0.f), 1 / 2.2f); }
inline V lin(V c) { return {lin(c.x), lin(c.y), lin(c.z)}; }
inline V gam(V c) { return {gam(c.x), gam(c.y), gam(c.z)}; }
inline V hexc(uint32_t h) { return lin(V((h >> 16) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f)); }
struct Random {
  uint32_t s;
  Random(uint32_t a = 1) : s(a * 2654435761u + 12345) {}
  uint32_t u() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float f() { return (u() >> 8) / 16777216.f; }
  float r(float a, float b) { return a + (b - a) * f(); }
  V dir() {
    float z = r(-1, 1), a = r(0, 2 * PI), q = sqrtf(1 - z * z);
    return {q * cosf(a), z, q * sinf(a)};
  }
};
inline float hash2(int x, int y, int s) {
  uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return (h & 0xffffff) / 16777215.f;
}
// value noise with quintic interpolation; per>0 makes it tile
inline float vnoise(float x, float y, int s = 0, int per = 0) {
  int ix = floorf(x), iy = floorf(y);
  float fx = x - ix, fy = y - iy;
  auto w = [&](int a) { return per ? ((a % per) + per) % per : a; };
  fx = fx * fx * fx * (fx * (fx * 6 - 15) + 10);
  fy = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  float a = hash2(w(ix), w(iy), s), b = hash2(w(ix + 1), w(iy), s), c = hash2(w(ix), w(iy + 1), s), d = hash2(w(ix + 1), w(iy + 1), s);
  return mix(mix(a, b, fx), mix(c, d, fx), fy);
}
inline float fbm(float x, float y, int oct, int s = 0, int per = 0, float g = .5f) {
  float a = 1, t = 0, n = 0;
  for (int i = 0; i < oct; i++) {
    t += a * vnoise(x, y, s + i * 17, per);
    n += a;
    a *= g;
    x *= 2;
    y *= 2;
    per *= 2;
  }
  return t / n;
}
inline float ridged(float x, float y, int oct, int s = 0) {
  float a = 1, t = 0, n = 0, p = 1;
  for (int i = 0; i < oct; i++) {
    float v = 1 - fabsf(2 * vnoise(x, y, s + i * 31) - 1);
    v *= v;
    t += a * v * p;
    n += a;
    p = clamp(v * 1.6f);
    a *= .5f;
    float nx = x * 1.62f - y * 1.18f;
    y = x * 1.18f + y * 1.62f;
    x = nx;
  }
  return t / n;
}
template <class F> void pfor(int n, F f) {
#ifdef __EMSCRIPTEN__ // pages on github.io cannot share memory between threads
  for (int i = 0; i < n; i++) f(i);
#else
  std::atomic<int> i{0};
  vector<std::thread> t;
  for (int k = 0; k < (int)std::thread::hardware_concurrency(); k++)
    t.emplace_back([&] {
      for (int j; (j = i++) < n;) f(j);
    });
  for (auto &x : t) x.join();
#endif
}
inline uint8_t u8(float v) { return (uint8_t)clamp(v * 255 + .5f, 0, 255); }
inline uint16_t to565(V g, float d = .5f) {
  int r = clamp(g.x) * 31 + d, gg = clamp(g.y) * 63 + d, b = clamp(g.z) * 31 + d;
  return min(r, 31) << 11 | min(gg, 63) << 5 | min(b, 31);
}

struct Mesh {
  struct Vt {
    V p;
    V c;
    float e;
    V n;
  };
  struct Obj {
    int v0, i0;
    uint32_t dyn;
    V origin;
    int v1, i1;
  };
  vector<Vt> v;
  vector<uint32_t> ix;
  vector<Obj> o;
  V off;
  float yaw = 0, scl = 1;
  void begin(V p = V(), float y = 0, float s = 1, uint32_t dyn = 0) {
    off = p;
    yaw = y;
    scl = s;
    o.push_back({(int)v.size(), (int)ix.size(), dyn, p, 0, 0});
  }
  void end() {
    o.back().v1 = v.size();
    o.back().i1 = ix.size();
  }
  V xf(V p) {
    p = p * scl;
    float c = cosf(yaw), s = sinf(yaw);
    return V(p.x * c + p.z * s, p.y, -p.x * s + p.z * c) + off;
  }
  // bilinear patch, outward normal = (b-a)x(d-a)
  void quad(V a, V b, V c, V d, V col, float e = 0, int nu = 1, int nv = 1) {
    a = xf(a);
    b = xf(b);
    c = xf(c);
    d = xf(d);
    V n = norm(cross(c - a, d - b));
    int s = v.size();
    for (int j = 0; j <= nv; j++)
      for (int i = 0; i <= nu; i++) {
        float u = (float)i / nu, w = (float)j / nv;
        v.push_back({mix(mix(a, b, u), mix(d, c, u), w), col, e, n});
      }
    for (int j = 0; j < nv; j++)
      for (int i = 0; i < nu; i++) {
        uint32_t p = s + j * (nu + 1) + i, q = p + nu + 1;
        for (uint32_t k : {p, p + 1, q + 1, p, q + 1, q}) ix.push_back(k);
      }
  }
  void grid(int nu, int nv, const std::function<V(float, float)> &f, const std::function<V(float, float)> &col, float e = 0) {
    int s = v.size();
    for (int j = 0; j <= nv; j++)
      for (int i = 0; i <= nu; i++) {
        float u = (float)i / nu, w = (float)j / nv, h = .02f;
        V p = xf(f(u, w));
        V du = xf(f(min(1.f, u + h), w)) - xf(f(max(0.f, u - h), w)), dv = xf(f(u, min(1.f, w + h))) - xf(f(u, max(0.f, w - h)));
        v.push_back({p, col(u, w), e, norm(cross(du, dv))});
      }
    for (int j = 0; j < nv; j++)
      for (int i = 0; i < nu; i++) {
        uint32_t p = s + j * (nu + 1) + i, q = p + nu + 1;
        for (uint32_t k : {p, p + 1, q + 1, p, q + 1, q}) ix.push_back(k);
      }
  }
  int only = 63; // faces of the next box: 1 -z, 2 +z, 4 -x, 8 +x, 16 top, 32 bottom (thin details need just the visible ones)
  void box(V c, V h, V col, float e = 0, int nx = 1, int ny = 1, int nz = 1, bool bottom = true) {
    float x0 = c.x - h.x, x1 = c.x + h.x, y0 = c.y - h.y, y1 = c.y + h.y, z0 = c.z - h.z, z1 = c.z + h.z;
    const int f = only;
    only = 63;
    if (f & 1) quad({x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0}, col, e, ny, nx);
    if (f & 2) quad({x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {x0, y0, z1}, col, e, ny, nx);
    if (f & 4) quad({x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {x0, y0, z0}, col, e, ny, nz);
    if (f & 8) quad({x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1}, col, e, ny, nz);
    if (f & 16) quad({x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, col, e, nz, nx);
    if (bottom && f & 32) quad({x0, y0, z1}, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, col, e, nz, nx);
  }
  void cyl(V a, V b, float ra, float rb, V col, int n = 8, int m = 1, float e = 0, bool cap = false) {
    V d = norm(b - a), u = norm(cross(d, fabsf(d.y) < .9f ? V(0, 1, 0) : V(1, 0, 0))), w = cross(d, u);
    grid(
        n, m,
        [=](float s, float t) {
          float q = s * 2 * PI;
          return mix(a, b, t) + (u * cosf(q) + w * sinf(q)) * mix(ra, rb, t);
        },
        [=](float, float) { return col; }, e);
    if (cap) {
      int s = v.size();
      v.push_back({xf(b), col, e, norm(xf(b + d) - xf(b))});
      for (int i = 0; i <= n; i++) {
        float q = i * 2 * PI / n;
        Vt t = v[s];
        t.p = xf(b + (u * cosf(q) + w * sinf(q)) * rb);
        v.push_back(t);
      }
      for (int i = 0; i < n; i++)
        for (int k : {s, s + 2 + i, s + 1 + i}) ix.push_back(k);
    }
  }
};

} // namespace cinema::bake
