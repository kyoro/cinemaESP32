// The shots. Each landscape has three of 4 s, and each shot has one thing to show and one movement that leads to it.
// The firmware flies them; the baker reads them to drop everything that is never seen.
#pragma once
#include "cinema/cinema.h"
#include <math.h>

struct Shot {
  float eye0[3], eye1[3]; // where the camera is at the beginning and after SHOT seconds
  float at0[3], at1[3];   // the point it keeps in the middle of the picture
};
constexpr int SHOTS = 3;
constexpr float SHOT = 4;

static const Shot SPRING_SHOTS[SHOTS] = {
    {{137, 2.6f, 42}, {128, 8.5f, 48}, {137, 8, 92}, {139, 9, 92}},          // rises from the reeds: the gate, the lake, Mt. Fuji
    {{139.4f, 3.1f, 64}, {142.4f, 4, 92.5f}, {142, 7, 100}, {152, 12, 170}}, // over the water and through the gate
    {{107, 3.2f, 44}, {113, 4.4f, 47}, {102, 6.5f, 62}, {107, 7, 68}},       // under the cherry trees, in a storm of petals
};
static const Shot SUMMER_SHOTS[SHOTS] = {
    {{122, 4, 42}, {131, 5.5f, 47}, {134, 20, 108}, {135, 25, 108}}, // fireworks above the bridge
    {{141, 1.3f, 60}, {134, 2.2f, 78}, {137, 3, 90}, {133, 6, 108}}, // among the floating lanterns
    {{134, 3.4f, 84}, {135, 13, 91}, {134, 9, 108}, {134, 24, 150}}, // climbs over the bridge into the finale
};
static const Shot AUTUMN_SHOTS[SHOTS] = {
    {{88, 13, 107}, {83, 9.5f, 124}, {128, 13, 124}, {130, 14, 128}}, // the sun behind the pagoda
    {{134, 3, 80}, {128, 10.5f, 96}, {128, 7, 128}, {128, 17, 128}},  // over the pond, then up the five roofs
    {{160, 34, 88}, {141, 25, 86}, {128, 8, 124}, {128, 11, 128}},    // from the air: a sea of red and gold
};
static const Shot WINTER_SHOTS[SHOTS] = {
    {{152, 4, 92}, {145, 13, 87}, {134, 7, 118}, {126, 7, 132}},          // rises above the roofs
    {{147, 3.6f, 93}, {138.5f, 4.4f, 107}, {131, 5, 116}, {126, 6, 119}}, // over the bridge to the lit windows
    {{100, 30, 168}, {90, 22, 150}, {126, 5, 128}, {126, 6, 126}},        // the village asleep below the mountains
};

static inline void fly(const Shot &s, float age, cinema::Camera &c) {
  const float u = age / SHOT, k = u < 1 ? u : 1 + .12f * (1 - expf((1 - u) / .12f)); // cut in full movement; a touched shot stays and comes to rest
  const float hold = u < 1 ? 0 : 1 - expf(1 - u);                                    // and then sways, so that nothing burns in
  float e[3], a[3];
  for (int i = 0; i < 3; i++) e[i] = s.eye0[i] + (s.eye1[i] - s.eye0[i]) * k, a[i] = s.at0[i] + (s.at1[i] - s.at0[i]) * k;
  e[0] += hold * 1.2f * sinf(age * .31f), e[1] += hold * .5f * sinf(age * .23f);
  const float dx = a[0] - e[0], dz = a[2] - e[2], d = sqrtf(dx * dx + dz * dz);
  c = {e[0], e[1], e[2], atan2f(dx, dz) + hold * .10f * sinf(age * .19f), (a[1] - e[1]) / d * cinema::FOCAL};
}
// for the baker: every shot, played for longer than it lasts
static inline cinema::Camera all_shots(const Shot *s, float t) {
  cinema::Camera c;
  fly(s[(int)(t / 12) % SHOTS], fmodf(t, 12), c);
  return c;
}
// true close to where a camera flies low: nothing is planted there
static inline bool in_the_way(const Shot *s, float x, float z, float width) {
  for (int i = 0; i < SHOTS; i++)
    for (float k = 0; k <= 1.1f; k += .1f) {
      const float X = s[i].eye0[0] + (s[i].eye1[0] - s[i].eye0[0]) * k, Z = s[i].eye0[2] + (s[i].eye1[2] - s[i].eye0[2]) * k;
      if (s[i].eye0[1] + (s[i].eye1[1] - s[i].eye0[1]) * k < 17 && hypotf(x - X, z - Z) < width) return true;
    }
  return false;
}
