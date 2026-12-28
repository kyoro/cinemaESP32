// Models described by parts: what the modeler saves and a scene.json contains.
#pragma once
#include "japan.h"
#include "json.h"

namespace cinema::bake {
struct Turn { // rotation by degrees about x, then z, then y
  V a, b, c;
  Turn(V deg) {
    const float X = deg.x * PI / 180, Y = deg.y * PI / 180, Z = deg.z * PI / 180;
    auto r = [&](V p) {
      p = V(p.x, p.y * cosf(X) - p.z * sinf(X), p.y * sinf(X) + p.z * cosf(X));
      p = V(p.x * cosf(Z) - p.y * sinf(Z), p.x * sinf(Z) + p.y * cosf(Z), p.z);
      return V(p.x * cosf(Y) + p.z * sinf(Y), p.y, -p.x * sinf(Y) + p.z * cosf(Y));
    };
    a = r(V(1, 0, 0)), b = r(V(0, 1, 0)), c = r(V(0, 0, 1));
  }
  V operator()(V p) const { return a * p.x + b * p.y + c * p.z; }
};
// Copies everything in `from` into the current object of `to`.
inline void append(Mesh &to, const Mesh &from, const Turn &turn, V at, V flip = V(1, 1, 1), float scale = 1) {
  const uint32_t s = to.v.size();
  const bool turned = flip.x * flip.y * flip.z < 0; // a mirror image needs the other winding
  for (auto v : from.v) {
    v.p = turn(v.p * scale) * flip + at;
    v.n = turn(v.n) * flip;
    to.v.push_back(v);
  }
  for (size_t i = 0; i + 2 < from.ix.size(); i += 3) {
    to.ix.push_back(s + from.ix[i]);
    to.ix.push_back(s + from.ix[i + (turned ? 2 : 1)]);
    to.ix.push_back(s + from.ix[i + (turned ? 1 : 2)]);
  }
}
inline void one_part(Mesh &M, const Json &p) { // stands on y = 0, centred on x and z
  const std::string shape = p["shape"].str("box");
  const V c = p["color"].albedo(0xb0a090), s = p["size"].vec(V(1, 1, 1));
  const float e = p["glow"].num(0);
  const int sides = (int)clamp(p["sides"].num(10), 3, 48), div = (int)clamp(p["div"].num(1), 1, 24); // div: rows of vertices, for finer baked light
  if (s.x <= 0 || s.y <= 0 || s.z <= 0) p.fail("every size must be above 0");
  if (shape == "box") {
    const std::string f = p["faces"].str("nswetb"); // leave out what nobody sees: fewer triangles
    M.only = 0;
    for (char q : f) M.only |= q == 's' ? 1 : q == 'n' ? 2 : q == 'w' ? 4 : q == 'e' ? 8 : q == 't' ? 16 : q == 'b' ? 32 : 0;
    if (!M.only) p.fail("faces: letters from n s w e t b");
    M.box(V(0, s.y / 2, 0), s * .5f, c, e, div, div, div);
  } else if (shape == "cylinder" || shape == "cone") { // size: width below, height, width above
    const float top = shape == "cone" ? .001f : s.z / 2;
    M.cyl(V(), V(0, s.y, 0), s.x / 2, top, c, sides, div, e, top > .01f && p["cap"].num(1));
  } else if (shape == "sphere") {
    const int rows = max(3, sides / 2);
    M.grid(
        sides, rows,
        [&](float u, float v) {
          return V(-cosf(u * 2 * PI) * sinf(v * PI) * s.x / 2, (1 - cosf(v * PI)) * s.y / 2, sinf(u * 2 * PI) * sinf(v * PI) * s.z / 2);
        },
        [&](float, float) { return c; }, e);
    for (auto &v : M.v) v.n = norm(V(v.p.x / (s.x * s.x), (v.p.y - s.y / 2) / (s.y * s.y), v.p.z / (s.z * s.z)));
  } else if (shape == "gable" || shape == "hip" || shape == "wedge") { // roofs; hip: four slopes, wedge: one
    const float x = s.x / 2, z = s.z / 2, r = shape == "hip" ? max(0.f, x - z) : x, zr = shape == "wedge" ? z : 0;
    const V a(-x, 0, -z), b(x, 0, -z), d(x, 0, z), f(-x, 0, z), l(-r, s.y, zr), m(r, s.y, zr);
    M.quad(a, l, m, b, c, e, div, div);
    M.quad(d, m, l, f, c, e, div, div);
    const V g = p["side"] ? p["side"].albedo(0) : c; // the triangular walls
    auto tri = [&](V p0, V p1, V p2) {
      const V n = norm(cross(p1 - p0, p2 - p0));
      for (V q : {p0, p1, p2}) M.ix.push_back(M.v.size()), M.v.push_back({q, g, e, n});
    };
    tri(b, m, d), tri(f, l, a);
    if (p["bottom"].num(0)) M.quad(a, b, d, f, c, e);
  } else if (shape == "mesh") { // imported: "verts": [x, y, z, ...], "tris": [a, b, c, ...], optional "colors": one per triangle
    const Json &v = p["verts"], &t = p["tris"], &cs = p["colors"];
    if (v.size() % 3 || t.size() % 3 || !t.size()) p.fail("verts and tris need three numbers each");
    if (t.size() > 60000) p.fail("more than 20000 triangles");
    for (size_t i = 0; i < t.size(); i += 3) {
      V q[3];
      for (int k = 0; k < 3; k++) {
        const float id = t[i + k].num(0);
        if (id < 0 || id * 3 + 2 >= v.size()) p.fail("tris points to a vertex that does not exist");
        const size_t j = (size_t)id * 3;
        q[k] = V(v[j].num(0), v[j + 1].num(0), v[j + 2].num(0)) * s;
      }
      const V n = norm(cross(q[1] - q[0], q[2] - q[0])), col = cs.size() > i / 3 ? cs[i / 3].albedo(0) : c;
      for (V r : q) M.ix.push_back(M.v.size()), M.v.push_back({r, col, e, n});
    }
  } else p.fail("unknown shape \"" + shape + "\": box cylinder cone sphere gable hip wedge mesh");
}
inline bool named_model(Mesh &M, const std::string &n) { // ready-made; see japan.h
  if (n == "torii") torii(M, V(), 0, 1);
  else if (n == "pagoda") pagoda(M, V(), 0);
  else if (n == "stone_lantern") lanternStone(M, V(), 1, 40);
  else if (n == "farmhouse") gassho(M, V(), 0, 1);
  else if (n == "arched_bridge") bridge(M, V(), 0, 1);
  else if (n == "boat") boat(M, V(), 1);
  else if (n == "lantern_boat") boat(M, V(), 1, true);
  else if (n == "floating_lantern") floatLantern(M, 1);
  else return false;
  return true;
}
inline void build_model(Mesh &M, const std::string &name, const Json &models, vector<int> *ends = nullptr) { // ends: index count after every part
  const Json &m = models[name.c_str()];
  if (!m) {
    if (!named_model(M, name)) models.fail("there is no model \"" + name + "\"");
    return;
  }
  const Json &parts = m["parts"];
  if (!parts.size()) m.fail("a model needs parts");
  M.begin();
  for (auto &p : parts.list) {
    Mesh one;
    one.begin();
    one_part(one, p);
    const Turn turn(p["turn"].kind == Json::NUMBER ? V(0, p["turn"].num(0), 0) : p["turn"].vec(V()));
    const Json &rep = p["repeat"]; // {"n": 5, "step": [1, 0, 0], "turn": 30}: copies, each moved and turned about the middle of the model
    const int n = (int)clamp(rep["n"].num(1), 1, 200);
    const V step = rep["step"].vec(V()), at = p["at"].vec(V());
    const std::string mir = p["mirror"].str(); // "x", "z" or "xz"
    for (int i = 0; i < n; i++) {
      Mesh placed;
      append(placed, one, turn, at + step * i);
      const Turn around(V(0, rep["turn"].num(0) * i, 0));
      const bool x = mir.find('x') != std::string::npos, z = mir.find('z') != std::string::npos;
      for (int k = 0; k < 4; k++)
        if ((!(k & 1) || x) && (!(k & 2) || z)) {
          Mesh q;
          append(q, placed, Turn(V()), V(), V(k & 1 ? -1 : 1, 1, k & 2 ? -1 : 1));
          append(M, q, around, V());
        }
    }
    if (ends) ends->push_back(M.ix.size());
  }
  M.end();
}
} // namespace cinema::bake
