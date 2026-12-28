// Plays a landscape made from a scene.json: camera, effects and moving objects come from the pack, no scene code is needed.
#include "cinema/core.h"
#include "cinema/kit.h"
#include "cinema/plan.h"
#include <new>

namespace cinema {
struct PlayScene : Scene {
  const uint8_t *pack = nullptr;
  Drift drift[2];
  Fireflies flies;
  Fireworks works;
  float next = 0;
  const Play &play() const { return *(const Play *)(pack + ((const LandHdr *)pack)->play); }
  void enter(const uint8_t *) override {
    int d = 0;
    const Play &p = play();
    for (uint32_t i = 0; i < p.neffects; i++) {
      const EffectPlan &e = p.effect[i];
      if (e.kind <= FX_SNOW && d < 2) drift[d++].enter(*(const DriftStyle *const[]){&PETALS, &MAPLE_LEAVES, &SNOW}[e.kind], e.amount);
      if (e.kind == FX_FIREFLIES) flies.enter((int)(46 * e.amount), e.x - e.w * .5f, e.z - e.d * .5f, e.w, e.d);
      if (e.kind == FX_FIREWORKS) works.enter(), next = 3;
    }
  }
  void camera(float t, Camera &c) override { c = plan_camera(play().cam, t); }
  void update(float, float dt) override {
    const Play &p = play();
    for (uint32_t i = 0; i < p.neffects; i++) { // a fish rises
      const EffectPlan &e = p.effect[i];
      if (e.kind != FX_FISH || g_rng.f() > dt * .25f * e.amount || ripple_count() > 3) continue;
      const float x = e.x + g_rng.r(-.5f, .5f) * e.w, z = e.z + g_rng.r(-.5f, .5f) * e.d;
      if (ground_height(x, z) < -.5f) ripple(x, z, .5f);
    }
  }
  void tap(float dx, float dz) override {
    for (uint32_t i = 0; i < play().neffects; i++)
      if (play().effect[i].kind == FX_FIREWORKS) works.launch(view.x + dx * 175, view.z + dz * 175);
  }
  void animate(float t, float dt) override {
    const Play &p = play();
    int d = 0;
    for (uint32_t i = 0; i < p.neffects; i++) {
      const EffectPlan &e = p.effect[i];
      if (e.kind <= FX_SNOW && d < 2) drift[d++].draw(t, dt);
      if (e.kind == FX_FIREFLIES) flies.draw(dt);
      if (e.kind != FX_FIREWORKS) continue;
      if ((next -= dt) < 0) {
        const float x = e.x + g_rng.r(-.5f, .5f) * e.w, z = e.z + g_rng.r(-.5f, .5f) * e.d;
        works.launch(x, z), next = g_rng.r(1.2f, 5.5f) / (e.amount > .1f ? e.amount : .1f);
      }
      works.draw(t, dt);
    }
    for (uint32_t i = 0; i < p.nmovers; i++) {
      const MoverPlan &m = p.mover[i];
      const float x = m.x + m.driftx * sinf(t * .05f + i), z = m.z + m.driftz * sinf(t * .037f + i * 2), y = m.y + m.bob * sinf(t * 1.1f + i);
      for (const MeshObj *o = nullptr; (o = find_mesh(m.tag, o));) mesh(*o, x, y, z, m.yaw + m.spin * t + m.sway * sinf(t * .21f + i));
      if (m.glow <= 0) continue;
      const float k = .85f + .15f * sinf(t * 9 + i * 5) * sinf(t * 5.3f + i); // a flame
      sprite(x, y + m.glowy, z, m.glow, m.r, m.g, m.b, (int)(105 * k), SPR_GLOW, 14, SPRITE_ADD);
    }
  }
};
Scene *play_scene(const uint8_t *pack) {
  const LandHdr *h = (const LandHdr *)pack;
  if (h->magic != MAGIC_LAND || !h->play) return nullptr;
  PlayScene *s = new (plat_big(sizeof(PlayScene))) PlayScene;
  s->pack = pack, s->look = &s->play().look, s->yawLimit = s->play().yawLimit;
  return s;
}
} // namespace cinema
