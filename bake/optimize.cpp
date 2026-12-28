// Removes what nobody can see. The baker knows the whole camera path, so it can decide this once, exactly, instead of the board every frame:
//   1. triangles that face away from, or are hidden from, every position the camera ever takes (reflections in the water included)
//   2. trees and grass that never enter the picture
//   3. vertices whose removal changes the picture by less than a fraction of a pixel and a few steps of colour
#include "optimize.h"
#include <map>
#include <unordered_map>

namespace cinema::bake {
Eyes::Eyes(const std::function<Camera(float)> &camera, float yawLimit, std::function<float(float, float)> ground) {
  if (!camera) return;
  // half the picture, a margin for the pixels at the edge, and as far as a finger may turn the view
  half = yawLimit > 0 ? atanf(SW * .5f / FOCAL) + .06f + yawLimit : 9;
  std::map<std::tuple<int, int, int>, int> seen;
  for (float t = 0; t < 2400; t += .6f) {
    const Camera c = camera(t);
    const V p(c.x, max(c.y, ground(c.x, c.z) + 2.4f), c.z);
    if (half < PI) views.push_back({p, c.yaw});
    if (seen.emplace(std::tuple((int)floorf(p.x / 1.5f), (int)floorf(p.y / 1.5f), (int)floorf(p.z / 1.5f)), 1).second) pos.push_back(p);
  }
  Random r(3); // in random order the first few already see most things
  for (int i = pos.size() - 1; i > 0; i--) std::swap(pos[i], pos[r.u() % (i + 1)]);
}
bool Eyes::in_view(V p, float radius) const {
  if (half >= PI) return true;
  for (auto &e : views) {
    const float dx = p.x - e.p.x, dz = p.z - e.p.z, d = hypotf(dx, dz);
    if (d < radius + 3) return true;
    float a = atan2f(dx, dz) - e.yaw;
    a -= 2 * PI * floorf(a / (2 * PI) + .5f);
    if (fabsf(a) < half + asinf(radius / d)) return true;
  }
  return false;
}
float Eyes::distance(V p) const {
  float m = 1e9f;
  for (auto &e : pos) m = min(m, len(p - e));
  return m;
}

void remove_hidden(vector<MeshV> &v, vector<uint32_t> &ix, const Eyes &eyes, bool mirror,
                   const std::function<bool(V from, V dir, float distance)> &blocked) {
  if (eyes.pos.empty()) return;
  const int nt = ix.size() / 3;
  vector<char> keep(nt, 0);
  auto P = [&](uint32_t i) { return V(v[i].x, v[i].y, v[i].z); };
  pfor(nt, [&](int t) {
    const V a = P(ix[t * 3]), b = P(ix[t * 3 + 1]), c = P(ix[t * 3 + 2]), n0 = cross(b - a, c - a);
    if (len(n0) < 1e-7f) return; // no area
    const V n = norm(n0), m = (a + b + c) * (1 / 3.f);
    if (!eyes.in_view(m, max(len(a - m), max(len(b - m), len(c - m))))) return;
    // samples close to the corners and edges find the slivers that show past a neighbour
    static const float B[10][2] = {{.33f, .33f}, {.04f, .04f}, {.92f, .04f}, {.04f, .92f}, {.48f, .04f},
                                   {.04f, .48f}, {.48f, .48f}, {.2f, .2f},   {.6f, .2f},   {.2f, .6f}};
    for (int flip = 0; flip <= (mirror ? 1 : 0); flip++)
      for (auto &e0 : eyes.pos) {
        const V e = flip ? V(e0.x, -e0.y, e0.z) : e0;
        if (dot(e - a, n) < -.05f) continue;
        for (auto &q : B) {
          const V s = a + (b - a) * q[0] + (c - a) * q[1] + n * .03f, d = e - s;
          const float l = len(d);
          if (flip) { // reflected: the ray ends at the water
            if (s.y <= 0) continue;
            if (blocked(s, d * (1 / l), l * s.y / (s.y - e.y))) continue;
          } else if (blocked(s, d * (1 / l), l)) continue;
          keep[t] = 1;
          return;
        }
      }
  });
  vector<uint32_t> out;
  for (int t = 0; t < nt; t++)
    if (keep[t]) out.insert(out.end(), {ix[t * 3], ix[t * 3 + 1], ix[t * 3 + 2]});
  ix = out;
}

// closest point of a triangle, as weights of its corners
static V closest(V p, V a, V b, V c) {
  const V ab = b - a, ac = c - a, ap = p - a;
  const float d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return {1, 0, 0};
  const V bp = p - b;
  const float d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return {0, 1, 0};
  const float vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return {1 - d1 / (d1 - d3), d1 / (d1 - d3), 0};
  const V cp = p - c;
  const float d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return {0, 0, 1};
  const float vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return {1 - d2 / (d2 - d6), 0, d2 / (d2 - d6)};
  const float va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
    const float w = (d4 - d3) / (d4 - d3 + d5 - d6);
    return {0, 1 - w, w};
  }
  const float k = 1 / (va + vb + vc);
  return {1 - (vb + vc) * k, vb * k, vc * k};
}

void simplify(vector<MeshV> &v, vector<uint32_t> &ix, const std::function<float(V)> &tolerance, float colour) {
  { // weld
    std::map<std::tuple<int, int, int, uint32_t>, uint32_t> at;
    vector<uint32_t> to(v.size());
    for (size_t i = 0; i < v.size(); i++) {
      const MeshV &q = v[i];
      to[i] = at.emplace(std::tuple((int)lroundf(q.x * 2000), (int)lroundf(q.y * 2000), (int)lroundf(q.z * 2000),
                                    (uint32_t)q.r | q.g << 8 | q.b << 16 | q.e << 24),
                         i)
                  .first->second;
    }
    for (auto &i : ix) i = to[i];
  }
  struct T {
    uint32_t i[3];
    bool alive;
    vector<uint32_t> lost;
  }; // lost: removed vertices this triangle now stands for
  vector<T> t;
  vector<vector<int>> of(v.size());
  auto P = [&](uint32_t i) { return V(v[i].x, v[i].y, v[i].z); };
  for (size_t k = 0; k < ix.size(); k += 3) {
    if (ix[k] == ix[k + 1] || ix[k + 1] == ix[k + 2] || ix[k] == ix[k + 2]) continue;
    for (int j = 0; j < 3; j++) of[ix[k + j]].push_back(t.size());
    t.push_back({{ix[k], ix[k + 1], ix[k + 2]}, true, {}});
  }
  vector<float> tol(v.size());
  pfor(v.size(), [&](int i) { tol[i] = of[i].empty() ? 0 : tolerance(P(i)); });
  auto error = [&](uint32_t u, const uint32_t *q) { // 1 = just acceptable
    const V a = P(q[0]), b = P(q[1]), c = P(q[2]), w = closest(P(u), a, b, c), d = a * w.x + b * w.y + c * w.z - P(u);
    const MeshV &A = v[q[0]], &B = v[q[1]], &C = v[q[2]], &U = v[u];
    auto ch = [&](uint8_t MeshV::*m) { return fabsf(A.*m * w.x + B.*m * w.y + C.*m * w.z - U.*m); };
    return max(len(d) / tol[u], max(max(ch(&MeshV::r), ch(&MeshV::g)), max(ch(&MeshV::b), ch(&MeshV::e))) / colour);
  };
  for (bool again = true; again;) {
    again = false;
    for (uint32_t u = 0; u < v.size(); u++) {
      vector<int> fan;
      for (int k : of[u])
        if (t[k].alive) fan.push_back(k);
      of[u] = fan;
      if (fan.empty()) continue;
      std::map<uint32_t, int> edge;
      vector<uint32_t> pts{u};
      for (int k : fan) {
        for (uint32_t i : t[k].i)
          if (i != u) edge[i]++;
        pts.insert(pts.end(), t[k].lost.begin(), t[k].lost.end());
      }
      vector<uint32_t> rim;
      for (auto &e : edge)
        if (e.second == 1) rim.push_back(e.first);
      if (!rim.empty() && rim.size() != 2) continue;
      if (rim.size() == 2) { // a corner of the outline stays; a point on a straight stretch may go
        const V a = P(rim[0]), ab = P(rim[1]) - a, d = P(u) - a;
        if (len(d - ab * clamp(dot(d, ab) / max(dot(ab, ab), 1e-9f))) > tol[u]) continue;
      }
      float best = 1;
      uint32_t to = u;
      vector<uint32_t> cand = rim;
      if (rim.empty())
        for (auto &e : edge) cand.push_back(e.first);
      for (uint32_t w : cand) {
        float worst = 0;
        vector<std::array<uint32_t, 3>> neu;
        for (int k : fan) {
          std::array<uint32_t, 3> q = {t[k].i[0], t[k].i[1], t[k].i[2]};
          if (q[0] == w || q[1] == w || q[2] == w) continue;
          const V n0 = cross(P(q[1]) - P(q[0]), P(q[2]) - P(q[0]));
          for (auto &i : q)
            if (i == u) i = w;
          const V n1 = cross(P(q[1]) - P(q[0]), P(q[2]) - P(q[0]));
          if (len(n1) < 1e-6f || dot(norm(n0), norm(n1)) < .8f) {
            worst = 9;
            break;
          }
          neu.push_back(q);
        }
        if (neu.empty()) continue;
        for (size_t i = 0; i < pts.size() && worst < best; i++) {
          float e = 9;
          for (auto &q : neu) e = min(e, error(pts[i], q.data()));
          worst = max(worst, e);
        }
        if (worst < best) best = worst, to = w;
      }
      if (to == u) continue;
      vector<int> left;
      for (int k : fan) {
        t[k].lost.clear();
        bool gone = false;
        for (uint32_t i : t[k].i) gone |= i == to;
        if (gone) {
          t[k].alive = false;
          continue;
        }
        for (auto &i : t[k].i)
          if (i == u) i = to;
        of[to].push_back(k), left.push_back(k);
      }
      for (uint32_t p : pts) {
        int b = left[0];
        float e = 1e9f;
        for (int k : left)
          if (const float q = error(p, t[k].i); q < e) e = q, b = k;
        t[b].lost.push_back(p);
      }
      of[u].clear(), again = true;
    }
  }
  vector<MeshV> nv;
  vector<uint32_t> ni;
  std::unordered_map<uint32_t, uint32_t> id;
  for (auto &q : t)
    if (q.alive)
      for (uint32_t i : q.i) {
        auto it = id.emplace(i, (uint32_t)nv.size());
        if (it.second) nv.push_back(v[i]);
        ni.push_back(it.first->second);
      }
  v = nv, ix = ni;
}
} // namespace cinema::bake
