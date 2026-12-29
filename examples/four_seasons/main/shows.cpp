// Four seasons: which shots there are, in which order, and what happens in them.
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
static DriftStyle larger(DriftStyle s, float k) { return s.size *= k, s.nearSize *= k, s; }
static const DriftStyle STORM = larger(PETALS, 1.6f), LEAVES = larger(MAPLE_LEAVES, 1.4f);
struct Spring : Scene {
  Drift petals;
  Spring() {
    look = &SPRING;
    yawLimit = 1;
  }
  void enter(const uint8_t *) override { petals.enter(shot == 2 ? STORM : PETALS, shot == 2 ? 1.75f : 1); }
  void camera(float t, Camera &c) override { fly(SPRING_SHOTS[shot], age, c); }
  void update(float, float dt) override {
    fish_rises(dt);
    if (cue(shot == 2 ? .5f : 1.6f, dt)) gust(shot == 2 ? 1.6f : .6f);
  }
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
    // the first shell opens just after the cut: a rocket needs 1.7 s, so it started before
    if (shot == 0) works.launch(128, 172, 1.3f);
    if (shot == 2) works.launch(120, 180, .9f), works.launch(146, 186, .5f);
    next = shot == 1 ? 1.5f : .1f;
    for (auto &l : lan) {
      do {
        l.x = shot == 1 ? g_rng.r(122, 150) : g_rng.r(98, 166);
        l.z = shot == 1 ? g_rng.r(64, 100) : g_rng.r(57, 100);
      } while (ground_height(l.x, l.z) > -.4f);
      l.yaw = g_rng.r(0, 6.28f);
      l.size = g_rng.r(.85f, 1.25f);
    }
  }
  void camera(float t, Camera &c) override { fly(SUMMER_SHOTS[shot], age, c); }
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
      const float x = g_rng.r(108, 160), z = g_rng.r(165, 200);
      works.launch(x, z, age < 4 ? .7f : 0);
      next = shot == 2 ? .55f : shot == 0 ? .85f : 2.5f; // 420 sparks are four shells
      if (age > 4) next = g_rng.r(1.2f, 4.5f);
    }
    works.draw(t, dt);
    drifting_boat(3, t, 2.7f, true);
  }
};

struct Autumn : Scene {
  Drift leaves;
  Autumn() { look = &AUTUMN; }
  void enter(const uint8_t *) override { leaves.enter(LEAVES, 1.8f); }
  void camera(float t, Camera &c) override { fly(AUTUMN_SHOTS[shot], age, c); }
  void update(float, float dt) override {
    if (cue(1, dt)) gust(shot == 1 ? 1.2f : .7f);
  }
  void animate(float t, float dt) override { leaves.draw(t, dt); }
};

struct Winter : Scene {
  Drift snow;
  Winter() { look = &WINTER; }
  void enter(const uint8_t *) override { snow.enter(SNOW); }
  void camera(float t, Camera &c) override { fly(WINTER_SHOTS[shot], age, c); }
  void update(float, float dt) override {
    if (cue(1.2f, dt)) gust(.5f);
  }
  void animate(float t, float dt) override { snow.draw(t, dt); }
};

static Spring s_spring;
static Summer s_summer;
static Autumn s_autumn;
static Winter s_winter;
// Three rounds through the year: the view, then into it, then the climax. 15 shots of 4 s, a minute in all, and never the same season twice
// in a row. The order also gives the next landscape time to come from flash.
constexpr float CUT = .5f;
#define YEAR(n)                                                                                                                                      \
  {&s_spring, "spring", {250, 226, 226}, SHOT, n, CUT}, {koi_scene(), "koi", {214, 232, 226}, SHOT, n, CUT},                                         \
      {&s_summer, "summer", {16, 22, 48}, SHOT, n, CUT}, {&s_autumn, "autumn", {248, 206, 150}, SHOT, n, CUT}, {                                     \
    &s_winter, "winter", {206, 214, 238}, SHOT, n, CUT                                                                                               \
  }
static const Show SHOWS[] = {YEAR(0), YEAR(1), YEAR(2)};
ShowList cinema::cinema_shows() { return {SHOWS, sizeof SHOWS / sizeof *SHOWS}; }
