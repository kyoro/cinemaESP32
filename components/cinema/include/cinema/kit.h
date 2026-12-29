// Ready-made animation for scenes: falling petals, leaves and snow, fireflies, fireworks.
// Each keeps its particles in PSRAM. Call enter() from Scene::enter and draw() from Scene::animate.
#pragma once
#include "cinema.h"

namespace cinema {

struct Particle {
  float x, y, z, vx, vy, vz, ph, sz;
  uint8_t r, g, b, k;
};

struct DriftStyle {
  int count;           // 100 to 300
  float fall, flutter; // metres per second
  float size, nearSize;
  int alpha, farAlpha, nearAlpha; // near: closer than 3.2 m, far: beyond 24 m
  int sprite, frames;
  float spin;     // cycles through `frames` sprites
  int nearSprite; // -1: the same as far away
  int gain;
  uint8_t from[3], to[3]; // colour range ...
  const uint8_t (*palette)[3];
  int colours; // ... or a palette (from/to are then ignored)
};
extern const DriftStyle PETALS, MAPLE_LEAVES, SNOW;

struct Drift { // fills a 32 x 14 x 32 m box that travels with the camera
  void enter(const DriftStyle &style, float amount = 1);
  void draw(float t, float dt);

private:
  const DriftStyle *st = nullptr;
  int n = 0;
  Particle *p = nullptr;
};

struct Fireflies {
  void enter(int count, float x0, float z0, float w, float d); // the area they live in
  void draw(float dt);

private:
  int n = 0;
  float x0, z0, sx, sz;
  Particle *p = nullptr;
};

struct Fireworks {
  void enter();
  void launch(float x, float z, float age = 0); // a rocket that bursts by itself, 1.7 s after its start; age = how long ago that was
  void draw(float t, float dt);

private:
  struct Spark {
    float x, y, z, vx, vy, vz, life, max;
    uint8_t r, g, b, k;
  };
  Spark *f = nullptr;
  int next = 0;
  void burst(float x, float y, float z);
};

} // namespace cinema
