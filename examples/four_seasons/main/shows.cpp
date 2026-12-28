// Four seasons: which scenes there are, how the camera glides and what moves.
#include "cinema/kit.h"
#include "cameras.h"
#include "koi.h"
#include "looks.h"
#include <math.h>
using namespace cinema;

static void fish_rises(float dt) {
  if (g_rng.f() < dt * .25f && ripple_count() < 4) {
    const float x = g_rng.r(105, 150), z = g_rng.r(62, 85);
    if (ground_height(x, z) < -.5f) ripple(x, z, .5f);
  }
}
static void drifting_boat(uint32_t tag, float t, float turn, bool lantern) {
  const MeshObj *o = find_mesh(tag);
  if (!o) return;
  const float x = o->cx + 1.5f * sinf(t * .05f), z = o->cz + .8f * sinf(t * .037f);
  mesh(*o, x, .04f * sinf(t * 1.1f), z, turn + .12f * sinf(t * .21f));
  if (lantern) sprite(x, 1.7f, z, 2.2f, 255, 140, 50, 90, SPR_GLOW, 14, SPRITE_ADD);
}
struct Spring : Scene {
  Drift petals;
  Spring() {
    look = &SPRING;
    yawLimit = 1;
  }
  void enter(const uint8_t *) override { petals.enter(PETALS); }
  void camera(float t, Camera &c) override { spring_camera(t, c); }
  void update(float, float dt) override { fish_rises(dt); }
  void animate(float t, float dt) override {
    petals.draw(t, dt);
    drifting_boat(2, t, .5f, false);
  }
};

struct Summer : Scene {
  static constexpr int LANTERNS = 26;
  struct Lantern {
    float x, z, yaw, size;
  } lan[LANTERNS];
  Fireflies flies;
  Fireworks works;
  float next = 0;
  Summer() {
    look = &SUMMER;
    yawLimit = 1;
  }
  void enter(const uint8_t *) override {
    flies.enter(46, 105, 49, 49.6f, 13.44f);
    works.enter();
    next = 5;
    for (auto &l : lan) {
      do {
        l.x = g_rng.r(98, 166);
        l.z = g_rng.r(57, 100);
      } while (ground_height(l.x, l.z) > -.4f);
      l.yaw = g_rng.r(0, 6.28f);
      l.size = g_rng.r(.85f, 1.25f);
    }
  }
  void camera(float t, Camera &c) override { summer_camera(t, c); }
  void update(float, float dt) override { fish_rises(dt); }
  void tap(float dx, float dz) override { works.launch(view_x() + dx * 175, view_z() + dz * 175); }
  void animate(float t, float dt) override {
    flies.draw(dt);
    const MeshObj *body = find_mesh(1);
    for (int i = 0; i < LANTERNS && body; i++) {
      Lantern &l = lan[i];
      float nx = l.x + (.22f + .1f * sinf(i)) * dt;
      const float nz = l.z + .12f * sinf(t * .13f + i) * dt;
      if (nx > 170) nx = 96;
      if (ground_height(nx, nz) < -.25f) {
        l.x = nx;
        l.z = nz;
      } else {
        l.z -= .2f * dt;
        if (l.z < 57) l.z = 95;
      } // the shore turns them back
      const float y = .05f * sinf(t * 1.3f + i), flicker = .85f + .15f * sinf(t * 9 + i * 5) * sinf(t * 5.3f + i);
      mesh(*body, l.x, y, l.z, l.yaw + t * .06f);
      sprite(l.x, y + .45f, l.z, 1.7f, 255, 130, 40, (int)(105 * flicker), SPR_GLOW, 14, SPRITE_ADD);
    }
    next -= dt;
    if (next < 0) {
      const float x = g_rng.r(95, 175), z = g_rng.r(165, 205);
      works.launch(x, z);
      next = g_rng.r(1.2f, 5.5f);
      if (g_rng.f() < .3f) next = .35f;
    }
    works.draw(t, dt);
    drifting_boat(3, t, 2.7f, true);
  }
};

struct Autumn : Scene {
  Drift leaves;
  Autumn() { look = &AUTUMN; }
  void enter(const uint8_t *) override { leaves.enter(MAPLE_LEAVES); }
  void camera(float t, Camera &c) override { autumn_camera(t, c); }
  void animate(float t, float dt) override { leaves.draw(t, dt); }
};

struct Winter : Scene {
  Drift snow;
  Winter() { look = &WINTER; }
  void enter(const uint8_t *) override { snow.enter(SNOW); }
  void camera(float t, Camera &c) override { winter_camera(t, c); }
  void animate(float t, float dt) override { snow.draw(t, dt); }
};

static Spring s_spring;
static Summer s_summer;
static Autumn s_autumn;
static Winter s_winter;
static const Show SHOWS[] = {{&s_spring, "spring", {250, 226, 226}},
                             {koi_scene(), "koi", {214, 232, 226}},
                             {&s_summer, "summer", {16, 22, 48}},
                             {&s_autumn, "autumn", {248, 206, 150}},
                             {&s_winter, "winter", {206, 214, 238}}};
ShowList cinema::cinema_shows() { return {SHOWS, sizeof SHOWS / sizeof *SHOWS}; }
