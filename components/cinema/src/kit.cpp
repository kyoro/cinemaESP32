#include "cinema/kit.h"
#include "cinema/core.h"

namespace cinema {
static const uint8_t MAPLE[4][3] = {{235, 60, 30}, {250, 140, 40}, {250, 200, 60}, {200, 40, 30}};
const DriftStyle PETALS = {170, .75f, .9f, .085f, .085f, 235, 120, 190, SPR_PETAL, 8, 1.6f, -1, 17, {255, 200, 215}, {255, 240, 245}, nullptr, 0};
const DriftStyle MAPLE_LEAVES = {120, .75f, .9f, .13f, .13f, 235, 120, 200, SPR_MAPLE_LEAF, 3, 1.2f, -1, 18, {}, {}, MAPLE, 4};
const DriftStyle SNOW = {300, .95f,      .35f, .045f,           .055f,           210,     210, 48, SPR_GLOW, 1,
                         0,   SPR_BOKEH, 18,   {225, 232, 255}, {225, 232, 255}, nullptr, 0}; // near flakes are out of focus

static constexpr int MAXPART = 300, NSPARK = 420;
static Particle *alloc_particles() { return (Particle *)plat_big(sizeof(Particle) * MAXPART); }
static void seed(Particle &p) {
  p = {g_rng.r(0, 32), g_rng.r(0, 14), g_rng.r(0, 32), 0, 0, 0, g_rng.r(0, 6.28f), g_rng.r(.7f, 1.3f), 255, 255, 255, (uint8_t)(g_rng.u() & 255)};
}

void Drift::enter(const DriftStyle &style, float amount) {
  st = &style;
  n = (int)(style.count * amount);
  if (n > MAXPART) {
    TOO_BIG("particles", n);
    n = MAXPART;
  }
  if (!p) p = alloc_particles();
  for (int i = 0; i < n; i++) {
    Particle &q = p[i];
    seed(q);
    const float k = g_rng.f();
    auto mix = [&](int j) { return (uint8_t)(st->from[j] + (st->to[j] - st->from[j]) * k); };
    q.r = mix(0);
    q.g = mix(1);
    q.b = mix(2);
    if (st->palette) {
      const uint8_t *c = st->palette[g_rng.u() % st->colours];
      q.r = c[0];
      q.g = c[1];
      q.b = c[2];
    }
  }
}
void Drift::draw(float t, float dt) {
  const float w = gust(), wx = .7f + w * 6 + .5f * sinf(t * .4f), wz = -.35f + .4f * sinf(t * .31f) - w * 2, cx = view.x, cz = view.z;
  auto wrap = [](float v, float c, float s) {
    float q = (v - c) / s;
    return c + (q - floorf(q) - .5f) * s;
  };
  for (int i = 0; i < n; i++) {
    Particle &q = p[i];
    q.ph += dt * (1.3f + (q.k & 7) * .25f);
    q.x += (wx * q.sz + sinf(q.ph) * st->flutter) * dt;
    q.z += (wz * q.sz + cosf(q.ph * .8f) * st->flutter) * dt;
    q.y -= (st->fall * q.sz + .35f * sinf(q.ph * 2)) * dt - w * dt * 1.5f;
    const float X = wrap(q.x, cx + view.fx * 13, 32), Z = wrap(q.z, cz + view.fz * 13, 32), Y = wrap(q.y, view.y, 14);
    if (Y < 0) continue;
    const float z = (X - view.x) * view.fx + (Z - view.z) * view.fz;
    if (z < 1.1f) continue;
    const bool close = z < 3.2f;
    const int spr = close && st->nearSprite >= 0 ? st->nearSprite : st->sprite + (int)(q.ph * st->spin) % st->frames;
    sprite(X, Y, Z, (close ? st->nearSize : st->size) * q.sz, q.r, q.g, q.b,
           close    ? st->nearAlpha
           : z > 24 ? st->farAlpha
                    : st->alpha,
           spr, st->gain, SPRITE_NO_MIRROR);
  }
}

void Fireflies::enter(int count, float x, float z, float w, float d) {
  x0 = x;
  z0 = z;
  sx = w / 32;
  sz = d / 32;
  n = count;
  if (n > MAXPART) {
    TOO_BIG("particles", n);
    n = MAXPART;
  }
  if (!p) p = alloc_particles();
  for (int i = 0; i < n; i++) {
    seed(p[i]);
    g_rng.f();
  }
}
void Fireflies::draw(float dt) {
  for (int i = 0; i < n; i++) {
    Particle &q = p[i];
    q.ph += dt;
    const float X = x0 + q.x * sx + 1.6f * sinf(q.ph * .5f + i), Z = z0 + q.z * sz + 1.6f * cosf(q.ph * .41f + i * 2);
    float Y = .5f + fmodf(q.y, 3.5f) + .5f * sinf(q.ph * .7f + i);
    const float g = ground_height(X, Z);
    if (g > 0) Y += g;
    float bl = sinf(q.ph * 1.7f + i * 1.3f);
    bl = bl > 0 ? bl * bl : 0;
    if (bl < .02f) continue;
    sprite(X, Y, Z, .40f, 150, 255, 90, (int)(bl * 170), SPR_GLOW, 14, SPRITE_ADD);
    sprite(X, Y, Z, .08f, 235, 255, 170, (int)(bl * 255), SPR_GLOW, 40, SPRITE_ADD);
  }
}

void Fireworks::enter() {
  if (!f) f = (Spark *)plat_big(sizeof(Spark) * NSPARK);
  for (int i = 0; i < NSPARK; i++) f[i].life = 0;
}
void Fireworks::launch(float x, float z, float age) {
  Spark &s = f[next];
  next = (next + 1) % NSPARK;
  s = {x, 0, z, g_rng.r(-1, 1), g_rng.r(34, 39), 0, 1, 1.7f, 255, 200, 130, 2};
  for (; age > 0; age -= .05f) s.life -= .05f / s.max, s.vy -= 5.f * .05f, s.x += s.vx * .05f, s.y += s.vy * .05f;
}
void Fireworks::burst(float x, float y, float z) {
  static const uint8_t cs[7][3] = {{255, 190, 90},  {255, 90, 90},   {120, 200, 255}, {255, 130, 220},
                                   {140, 255, 150}, {255, 230, 150}, {190, 140, 255}};
  const uint8_t *c = cs[g_rng.u() % 7], *c2 = cs[g_rng.u() % 7];
  const float sp = g_rng.r(22, 32);
  const int n = 95;
  for (int i = 0; i < n; i++) { // evenly spread over a sphere, every third spark forms a slower inner shell
    Spark &s = f[next];
    next = (next + 1) % NSPARK;
    const float u = 1 - 2 * (i + .5f) / n, a = i * 2.39996f, q = sqrtf(1 - u * u);
    const bool in = i % 3 == 0;
    const float v = sp * (in ? .5f : 1) * g_rng.r(.94f, 1.05f);
    const uint8_t *k = in ? c2 : c;
    s = {x, y, z, cosf(a) * q * v, u * v, sinf(a) * q * v, 1, g_rng.r(1.9f, 2.6f), k[0], k[1], k[2], 1};
  }
}
void Fireworks::draw(float t, float dt) {
  for (int i = 0; i < NSPARK; i++) {
    Spark &s = f[i];
    if (s.life <= 0) continue;
    s.life -= dt / s.max;
    if (s.life <= 0) {
      if (s.k == 2) burst(s.x, s.y, s.z);
      continue;
    }
    const float dr = s.k == 1 ? 1 - 1.15f * dt : 1;
    s.vx *= dr;
    s.vy = s.vy * dr - (s.k == 1 ? 2.6f : 5.f) * dt;
    s.vz *= dr;
    s.x += s.vx * dt;
    s.y += s.vy * dt;
    s.z += s.vz * dt;
    float a = s.life > .75f ? 1 : s.life * 1.33f;
    if (s.life < .4f) a *= .55f + .45f * sinf(t * 31 + i * 7);
    const int A = (int)(a * 255);
    if (s.k == 2) {
      sprite(s.x, s.y, s.z, .8f, 255, 210, 140, 200, SPR_GLOW, 40, SPRITE_ADD);
      continue;
    }
    sprite(s.x, s.y, s.z, 1.15f, s.r, s.g, s.b, A, SPR_GLOW, 52, SPRITE_ADD);
    sprite(s.x - s.vx * .10f, s.y - s.vy * .10f, s.z - s.vz * .10f, .8f, s.r, s.g, s.b, A >> 1, SPR_GLOW, 34, SPRITE_ADD);
    sprite(s.x - s.vx * .2f, s.y - s.vy * .2f, s.z - s.vz * .2f, .7f, s.r, s.g, s.b, A >> 2, SPR_GLOW, 28, SPRITE_ADD);
  }
}

} // namespace cinema
