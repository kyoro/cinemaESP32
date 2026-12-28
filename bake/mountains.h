// Distant mountains for Land::far: anything from 1.6 to 42 km away, drawn into the panorama behind the map.
#pragma once
#include "bake.h"
namespace cinema::bake {
inline float ridges(int k, float amp, float X, float Z) {
  const float r = ridged(X * .00022f + k * 9, Z * .00022f + 4, 9, 40 + k);
  return r * r * amp * sstep(1500, 7000, hypotf(X, Z));
}
inline void with_fuji(Land &L, int k, float amp, float fx, float fz) { // a volcano 14 to 17 km away
  L.far = [=](float X, float Z) {
    float y = ridges(k, amp, X, Z);
    const float d = hypotf(X, Z), q = hypotf(X - fx, Z - fz);
    float a = atan2f(Z - fz, X - fx);
    float g = fbm(a * 7 + 20, q * .00025f, 5, 71);
    float g2 = fabsf(2 * vnoise(a * 13 + 30, q * .0006f, 5) - 1);
    float f = 4250 * powf(max(0.f, 1 - q / 14500), 2.35f);
    f = min(f, 3560 + 90 * sinf(a * 3) + 60 * sinf(a * 7));
    f += (g - .5f) * 330 * sstep(0, 3500, q) + (g2 - .5f) * 150 * sstep(300, 2500, q);
    return max(y * sstep(6000, 12500, q), f);
  };
  L.farGround = [=](const FarSpot &s) {
    V a = mix(hexc(0x3c5238), hexc(0x566a48), s.fine);
    if (hypotf(s.x - fx, s.z - fz) >= 14500) return a;
    a = mix(a, mix(hexc(0x5a5668), hexc(0x7a6a70), s.fine), sstep(900, 2000, s.y));
    return mix(a, V(.93f, .95f, 1), sstep(1750, 2650, s.y + (s.fine - .5f) * 1500 + s.up * 300 - 250));
  };
}
} // namespace cinema::bake
