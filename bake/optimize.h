#pragma once
#include "geometry.h"
#include "cinema/cinema.h"
#include <array>

namespace cinema::bake {
struct Eyes { // everywhere the camera goes
  struct View {
    V p;
    float yaw;
  };
  vector<V> pos;
  vector<View> views;
  float half = 9;
  Eyes(const std::function<Camera(float)> &camera, float yawLimit, std::function<float(float, float)> ground);
  bool in_view(V p, float radius) const;
  float distance(V p) const;
};
void remove_hidden(vector<MeshV> &v, vector<uint32_t> &ix, const Eyes &eyes, bool mirror,
                   const std::function<bool(V from, V dir, float distance)> &blocked);
void simplify(vector<MeshV> &v, vector<uint32_t> &ix, const std::function<float(V)> &tolerance, float colour);
} // namespace cinema::bake
