// Four seasons of Japan and a koi pond, described in code. No source images: everything below is computed.
#include "../main/looks.h"
#include "../main/cameras.h"
#include "../main/koi.h"
#include "bake.h"
#include "japan.h"
#include "mountains.h"
using namespace cinema;
using namespace cinema::bake;

static std::function<V(Random &)> between(uint32_t a, uint32_t b) {
  return [=](Random &r) { return mix(hexc(a), hexc(b), r.f()); };
}
static const auto c2 = between;
static bool lakeside(float x, float z) {
  return segment(x, z, 112, 38, 144, 38) < 9 || (fabsf(x - 128) < 10 + (z - 30) * .75f && z > 30 && z < 70);
} // in front of the camera
static bool spring(const char *name, const char *dir) {
  Land L;
  L.begin(name, SPRING, 5, [](float x, float z) {
    float n = fbm(x * .03f, z * .03f, 5, 3) - .5f, r = ridged(x * .011f + 3, z * .011f + 7, 6, 11), fine = fbm(x * .25f, z * .25f, 4, 5) - .5f;
    float h = 0;
    float d = hypotf((x - 128) / 98, (z - 138) / 84) + n * .22f;
    float hill = max(0.f, d - 1.04f) * (z < 70 ? .06f : 1.f) * 95 * (.25f + r) * (1 - .80f * expf(-powf((x - 150) / 42, 2)) * sstep(150, 200, z));
    h = (d - 1) * (d < 1 ? 11 : 7) + hill + fine * .5f * sstep(-.1f, .2f, d - 1);
    float isl = hypotf((x - 96) / 9, (z - 122) / 6) + n * .3f;
    h = max(h, (1 - isl) * 3.2f + fine * .6f);
    float cape = hypotf((x - 188) / 26, (z - 104) / 9) + n * .3f;
    h = max(h, (1 - cape) * 5.f + fine * .5f);
    if (z < 62) h = min(h, 2.2f + fine * .4f + max(0.f, fabsf(x - 128) - 26) * .10f);
    return mix(1.2f, h, edge_fade(x, z));
  });
  // trees
  TreeShape S{2.7f, .25f, 4, .66f, .03f, hexc(0x4a3632), .33f, 5, .62f, [](Random &r) {
                float k = r.f();
                return k < .12f ? hexc(0xff8fb4) * 1.1f : mix(hexc(0xffdce8), hexc(0xffb0ca), r.f()) * 1.12f;
              }};
  for (int i = 0; i < 4; i++) L.broad(11 + i * 3, S, 1, 1500, 1, false);
  L.pine(5, 7, 700);
  L.pine(9, 8, 700);
  TreeShape G{1.5f, .16f, 3, .75f, 0, hexc(0x4a3a2a), .75f, 4, .8f, c2(0x5c8a3e, 0x9ab860)};
  L.broad(3, G, 7, 260, .6f);
  G.col = c2(0xf3a9c0, 0xffdce6);
  L.broad(8, G, 1, 260, .8f);
  L.conifer(2, 9, 2.2f, hexc(0x3c6a40), 240, false);
  // buildings
  torii(L.mesh, V(141, -.2f, 92), .18f, 1.55f);
  boat(L.mesh, V(116, 0, 78), 2);
  lanternStone(L.mesh, V(121.5f, L.height(121.5f, 55), 55), 1.1f, 40);
  lanternStone(L.mesh, V(150, L.height(150, 57), 57), 1.1f, 40);
  // planting
  L.keepClear = [](float x, float z) { return lakeside(x, z) || in_the_way(SPRING_SHOTS, x, z, 5); };
  L.place(0, 99, 60, 1.05f);
  L.place(1, 161, 60, 1.0f);
  L.place(2, 89, 63, 1.1f);
  L.place(3, 171, 63, 1.1f);
  L.place(4, 95, 121, 1.0f);
  L.place(5, 98, 124, .8f);
  L.place(3, 92, 123, .75f);
  L.place(0, 186, 103, 1.1f);
  L.place(1, 178, 104, 1.0f);
  L.place(2, 195, 105, 1.1f);
  L.place(4, 171, 104, .8f);
  L.plant(2500, {0, 1, 2, 3}, .8f, 1.15f, 6.5f, [](float x, float z, float h) { return h < 3.5f ? .5f : .03f; });
  L.plant(9000, {6, 6, 7, 8, 8}, .8f, 1.3f, 4.2f, [](float x, float z, float h) { return h > 2 ? .75f : .0f; });
  L.grass.density = [](float x, float z, float) {
    return segment(x, z, 112, 38, 144, 38) < 4 ? 0 : expf(-(fabsf(z - 52) + fabsf(x - 128) * .2f) * .10f);
  };
  // materials
  L.ground = [](const Spot &s) {
    V g = mix(hexc(0x4d7a34), hexc(0x9cb350), clamp(s.fine * 1.5f - .25f));
    g = mix(g, hexc(0x3f6a38), sstep(3, 14, s.h) * .7f);
    if (vnoise(s.x * 3.1f, s.z * 3.1f, 8) > .80f) g = mix(g, hexc(0xf6bfd0), .75f);
    return natural_ground(s, g);
  };
  with_fuji(L, 0, 1050, 1900, 14200);
  L.camera = [](float t) { return all_shots(SPRING_SHOTS, t); };
  L.yawLimit = 1;
  return L.write(dir);
}

static bool summer(const char *name, const char *dir) {
  Land L;
  L.begin(name, SUMMER, 82, [](float x, float z) {
    float n = fbm(x * .03f, z * .03f, 5, 3) - .5f, r = ridged(x * .011f + 3, z * .011f + 7, 6, 11), fine = fbm(x * .25f, z * .25f, 4, 5) - .5f;
    float h = 0;
    float d = hypotf((x - 128) / 104, (z - 134) / 82) + n * .2f;
    h = (d - 1) * (d < 1 ? 11 : 7) + max(0.f, d - 1.05f) * (z < 70 ? .06f : 1.f) * 120 * (.2f + r) + fine * .4f * sstep(-.1f, .2f, d - 1);
    float il = hypotf((x - 100) / 13, (z - 104) / 9) + n * .25f;
    h = max(h, (1 - il) * 3.4f + fine * .4f);
    float ir = hypotf((x - 168) / 20, (z - 112) / 12) + n * .25f;
    h = max(h, (1 - ir) * 4.f + fine * .4f);
    if (z < 62) h = min(h, 1.8f + fine * .4f + max(0.f, fabsf(x - 128) - 26) * .10f);
    return mix(1.2f, h, edge_fade(x, z));
  });
  // trees
  TreeShape G{2.0f, .2f, 4, .75f, .04f, hexc(0x3a2c24), .55f, 3, .7f, c2(0x2f6a3a, 0x6a9a48)};
  L.broad(4, G, 7, 900, .8f);
  L.broad(14, G, 7, 900, .8f);
  L.pine(5, 7, 650);
  L.pine(12, 8, 650);
  L.conifer(2, 10, 2.4f, hexc(0x2c5a3c), 240, false);
  TreeShape W{2.4f, .25f, 4, .62f, .42f, hexc(0x3a2c24), .42f, 4, .5f, c2(0x5f9a48, 0x9ac060)};
  L.broad(21, W, 7, 1000, 1.6f);
  // buildings
  bridge(L.mesh, V(134, .9f, 108), .12f, 2.2f);
  floatLantern(L.mesh, 1);
  boat(L.mesh, V(150, 0, 84), 3, true);
  for (int i = 0; i < 4; i++) lanternStone(L.mesh, V(93 + i * 5, L.height(93 + i * 5, 100), 100 - fabsf(i - 1.5f)), 1.4f, 90);
  lanternStone(L.mesh, V(120, L.height(120, 54), 54), 1.1f, 90);
  lanternStone(L.mesh, V(160, L.height(160, 106), 106), 1.4f, 90);
  torii(L.mesh, V(172, L.height(172, 109), 109), -.5f, .95f);
  // planting
  L.keepClear = [](float x, float z) { return lakeside(x, z) || in_the_way(SUMMER_SHOTS, x, z, 5); };
  L.place(5, 98, 59, 1.15f);
  L.place(0, 163, 59, 1.15f);
  L.place(5, 94, 107, .8f);
  L.place(2, 104, 102, .9f);
  L.place(3, 176, 113, .9f);
  L.place(0, 164, 115, .7f);
  L.plant(2500, {0, 1, 2, 5}, .75f, 1.1f, 7, [](float x, float z, float h) { return h < 3.5f ? .4f : .05f; });
  L.plant(9000, {4, 4, 0}, .6f, 1.1f, 4.6f, [](float x, float z, float h) { return h > 2 ? .6f : 0.f; });
  L.grass.density = [](float x, float z, float) {
    return segment(x, z, 112, 38, 144, 38) < 4 ? 0 : expf(-(fabsf(z - 52) + fabsf(x - 128) * .2f) * .10f);
  };
  // materials
  L.ground = [](const Spot &s) { return natural_ground(s, mix(hexc(0x2d5a30), hexc(0x5f8440), s.fine) * (s.h > 3 ? .40f : .75f)); };
  with_fuji(L, 1, 1200, -4200, 17500);
  L.lampFill = V(.20f, .115f, .07f);
  L.camera = [](float t) { return all_shots(SUMMER_SHOTS, t); };
  L.yawLimit = 1;
  return L.write(dir);
}

static bool autumn(const char *name, const char *dir) {
  Land L;
  L.begin(name, AUTUMN, 159, [](float x, float z) {
    float n = fbm(x * .03f, z * .03f, 5, 3) - .5f, r = ridged(x * .011f + 3, z * .011f + 7, 6, 11), fine = fbm(x * .25f, z * .25f, 4, 5) - .5f;
    float h = 0;
    float d = hypotf(x - 128, z - 128);
    h = 1.6f + n * 2.2f + fine * .35f + sstep(62, 122, d) * 42 * (.30f + r);
    h = mix(h, 4.6f, 1 - sstep(13, 20, d));
    float p = hypotf((x - 128) / 27, (z - 94) / 17) + n * .35f;
    h = min(h, (p - 1) * 6.5f + .0f);
    float p2 = hypotf((x - 160) / 13, (z - 104) / 11) + n * .35f;
    h = min(h, (p2 - 1) * 6.f);
    return mix(5.2f, h, edge_fade(x, z));
  });
  // trees
  uint32_t cs[5][2] = {{0xd8271a, 0xff6a2a}, {0xf08a1c, 0xffc23a}, {0xb81c1c, 0xe8482a}, {0xe8b024, 0xffe060}, {0xff5a22, 0xff9a30}};
  for (int i = 0; i < 5; i++) {
    TreeShape S{1.9f, .2f, 4, .74f, .0f, hexc(0x453028), .46f, 3, .6f, c2(cs[i][0], cs[i][1])};
    L.broad(31 + i * 5, S, 2, 900, .9f);
  }
  for (int i = 0; i < 4; i++) {
    TreeShape G{1.6f, .16f, 3, .75f, 0, hexc(0x4a3a2a), .8f, 4, .8f, c2(cs[i][0], cs[i][1])};
    L.broad(60 + i, G, 2, 240, .6f);
  }
  L.pine(5, 7, 650);
  L.conifer(2, 10, 2.3f, hexc(0x3f6238), 260, false);
  // buildings
  pagoda(L.mesh, V(128, 4.6f, 128), .0f);
  for (int i = 0; i < 6; i++) {
    float x = 128 + (i & 1 ? 5.f : -5.f), z = 112 + (i / 2) * 2.4f;
    lanternStone(L.mesh, V(x, L.height(x, z), z), 1.2f, 30);
  }
  bridge(L.mesh, V(149.5f, .2f, 99), 1.2f, .8f);
  // planting
  L.keepClear = [](float x, float z) { return in_the_way(AUTUMN_SHOTS, x, z, 9); };
  for (int i = 0; i < 13; i++) {
    float a = i * .483f + .3f, r = 19 + 3 * sinf(i * 2.3f);
    float x = 128 + cosf(a) * r, z = 128 + sinf(a) * r;
    if (L.height(x, z) > .5f && L.clearOf(x, z, .5f) && fabsf(x - 128) + max(0.f, z - 118) > 5) L.place(i % 5, x, z, L.R.r(.75f, 1.05f));
  }
  L.plant(3500, {0, 1, 2, 3, 4}, .8f, 1.25f, 6, [](float x, float z, float h) {
    float d = hypotf(x - 128, z - 128);
    return d < 82 && d > 24 ? .8f : 0;
  });
  L.place(9, 116, 108, .8f);
  L.place(9, 142, 112, .7f);
  L.plant(9000, {5, 6, 7, 8, 5, 6, 10}, .85f, 1.4f, 4.6f, [](float x, float z, float h) {
    float d = hypotf(x - 128, z - 128);
    return d >= 80 ? .8f : 0;
  });
  L.grass.density = [](float x, float z, float) { return expf(-fabsf(hypotf(x - 128, z - 124) - 42) * .10f); };
  // materials
  L.ground = [](const Spot &s) {
    V g = mix(hexc(0x6a7434), hexc(0xb59a48), s.fine);
    float lf = vnoise(s.x * 2.7f, s.z * 2.7f, 8);
    V lc = mix(hexc(0xc0301c), hexc(0xf0a030), vnoise(s.x * 1.3f, s.z * 1.3f, 18));
    V a = mix(g, lc, sstep(.45f, .7f, lf * .6f + s.coarse * .6f) * .85f);
    float d = hypotf(s.x - 128, s.z - 128);
    a = mix(a, hexc(0xc8bca4), 1 - sstep(10, 14, d + s.fine * 3));
    if (fabsf(s.x - 128 + s.fine * 2 - 1) < 2.2f && s.z < 118 && s.z > 104) a = hexc(0xb8ac98);
    return natural_ground(s, a);
  };
  L.far = [](float X, float Z) { return ridges(2, 1150, X, Z); };
  L.farGround = [](const FarSpot &s) { return mix(hexc(0x7a4a2a), hexc(0xa8683a), s.fine); };
  L.farHaze = .00011f;
  L.camera = [](float t) { return all_shots(AUTUMN_SHOTS, t); };
  return L.write(dir);
}

static bool winter(const char *name, const char *dir) {
  Land L;
  L.begin(name, WINTER, 236, [](float x, float z) {
    float n = fbm(x * .03f, z * .03f, 5, 3) - .5f, r = ridged(x * .011f + 3, z * .011f + 7, 6, 11), fine = fbm(x * .25f, z * .25f, 4, 5) - .5f;
    float h = 0;
    float d = hypotf(x - 128, z - 128);
    h = 1.4f + n * 1.6f + fine * .18f + sstep(58, 122, d) * 50 * (.25f + r);
    float st = fabsf(z - (110 + 13 * sinf(x * .035f) + 5 * sinf(x * .09f))) + n * 3;
    h = min(h, (st - 4.2f) * .55f);
    return mix(5.2f, h, edge_fade(x, z));
  });
  // trees
  L.conifer(2, 13, 2.9f, hexc(0x2c4a3c), 700, true);
  L.conifer(5, 11, 2.7f, hexc(0x2c4a3c), 600, true);
  L.conifer(7, 12, 2.8f, hexc(0x2c4a3c), 240, true);
  L.pine(8, 7, 600);
  TreeShape B{1.9f, .17f, 4, .68f, 0, hexc(0x4a3a34), .22f, 2, .35f, c2(0xd8e0f0, 0xffffff)};
  L.broad(33, B, 1, 500, .6f);
  // buildings
  float hs[7][4] = {{122, 130, .35f, 1},   {143, 136, -.5f, .95f}, {128, 147, .1f, 1.05f}, {106, 139, .9f, .95f},
                    {149, 117, .9f, .85f}, {109, 119, -.3f, .85f}, {127, 119, 1.45f, .72f}};
  for (auto &h : hs) gassho(L.mesh, V(h[0], L.height(h[0], h[1]) - .2f, h[1]), h[2], h[3]);
  for (int i = 0; i < 5; i++) {
    float x = 112 + i * 8.f, z = 126.5f + (i & 1);
    lanternStone(L.mesh, V(x, L.height(x, z), z), 1.2f, 70);
  }
  bridge(L.mesh, V(134, .3f, 113), 1.35f, .62f);
  // planting
  L.keepClear = [](float x, float z) { return in_the_way(WINTER_SHOTS, x, z, 7); };
  L.plant(900, {4, 3}, .7f, 1.1f, 8, [](float x, float z, float h) {
    float d = hypotf(x - 128, z - 128);
    return d < 50 ? .4f : 0;
  });
  L.plant(3500, {0, 1}, .75f, 1.2f, 5, [](float x, float z, float h) {
    float d = hypotf(x - 128, z - 128);
    return d < 82 && d > 52 ? .75f : 0;
  });
  L.plant(9000, {2}, .8f, 1.3f, 4.4f, [](float x, float z, float h) {
    float d = hypotf(x - 128, z - 128);
    return d >= 82 ? .75f : 0;
  });
  L.grass = {[](float x, float z, float h) { return h > 1.2f ? 0 : expf(-fabsf(hypotf(x - 128, z - 124) - 40) * .10f); }};
  L.grass.low = .1f;
  L.grass.light = .35f;
  L.grass.size = .6f;
  L.grass.tint = V(1, .85f, .65f);
  // materials
  L.ground = [](const Spot &s) {
    if (s.h < 0) return hexc(0x4a5864) * (.6f + .8f * s.fine);
    return mix(hexc(0x59606a), mix(V(.80f, .85f, .93f), V(.93f, .95f, 1.f), s.fine), sstep(-.10f, .18f, s.h));
  };
  L.far = [](float X, float Z) { return ridges(3, 2500, X, Z); };
  L.farGround = [](const FarSpot &s) {
    return mix(mix(hexc(0x3c5238), hexc(0x566a48), s.fine), V(.93f, .95f, 1), sstep(.35f, .62f, s.up + (s.fine - .5f) * .35f) * .9f + .05f);
  };
  L.lampGlow = .012f;
  L.camera = [](float t) { return all_shots(WINTER_SHOTS, t); };
  return L.write(dir);
}

static bool koi(const char *name, const char *dir) { // stones, a cherry canopy to reflect, koi patterns, a lily pad
  RawPack P;
  {
    const int N = 512;
    struct S {
      float x, y, r, ry, an, z;
      V c;
    };
    vector<S> st;
    Random R(12);
    uint32_t pal[] = {0x8a8272, 0x6f6a60, 0xa89a80, 0x5a5c58, 0x94785c, 0x7c8478, 0xb8ac98, 0x4c4a48};
    for (int i = 0; i < 2600; i++) {
      float s = powf(R.f(), 3.2f);
      float r = 4 + s * 24;
      st.push_back({R.r(0, N), R.r(0, N), r, r * R.r(.6f, .95f), R.r(0, 3.14f), R.r(0, 3) + r * .30f, hexc(pal[R.u() % 8]) * R.r(.7f, 1.15f)});
    }
    vector<float> H(N * N, -6);
    vector<V> A(N * N, hexc(0x4a4030));
    for (auto &s : st)
      for (int y = s.y - s.r - 2; y < s.y + s.r + 2; y++)
        for (int x = s.x - s.r - 2; x < s.x + s.r + 2; x++) {
          float dx = x - s.x, dy = y - s.y, u = (dx * cosf(s.an) + dy * sinf(s.an)) / s.r, v = (-dx * sinf(s.an) + dy * cosf(s.an)) / s.ry;
          float n = fbm(x * .07f, y * .07f, 3, 40) * .3f;
          float q = powf(powf(fabsf(u), 2.5f) + powf(fabsf(v), 2.5f), .4f) + n - .15f;
          if (q >= 1) continue;
          float hh = s.z + sqrtf(1 - q * q) * s.r * .55f;
          int i = (y & 511) * N + (x & 511);
          if (hh > H[i]) {
            H[i] = hh;
            A[i] = s.c;
          }
        }
    vector<uint16_t> b(N * N);
    vector<V> dg(N * N);
    pfor(N, [&](int y) {
      for (int x = 0; x < N; x++) {
        auto h = [&](int a, int b) { return H[((y + b) & 511) * N + ((x + a) & 511)]; };
        float c = h(0, 0);
        V n = norm(V(h(-1, 0) - h(1, 0), 2.6f, h(0, -1) - h(0, 1)));
        float ao = 1;
        for (int k = 1; k < 9; k++) {
          float a = k * 2.4f;
          for (int e = 0; e < 4; e++) ao -= clamp((h(cosf(a + e * 1.57f) * k * 2, sinf(a + e * 1.57f) * k * 2) - c) / (k * 2.2f)) * .035f;
        }
        ao = clamp(ao, .12f, 1);
        float sh = 1;
        for (int k = 1; k < 22; k++)
          if (h(-k, -k) > c + k * 1.05f) sh = min(sh, .35f);
        float nn = fbm(x / 16.f, y / 16.f, 6, 5, 32), mo = sstep(.50f, .68f, fbm(x / 64.f, y / 64.f, 5, 15, 8));
        V al = A[y * N + x] * (.65f + .7f * nn);
        al = mix(al, hexc(0x5a7a38) * (.6f + .8f * nn), mo * .65f * clamp(n.y));
        float d = max(0.f, dot(n, norm(V(-.6f, 1.f, -.6f)))) * sh;
        V L = al * (V(1.5f, 1.45f, 1.2f) * d + V(.30f, .42f, .45f) * ao);
        L = L * V(.62f, .95f, .86f) * .55f;
        V g = gam(L);
        dg[y * N + x] = g;
        b[y * N + x] = to565(g, .3f + .4f * hash2(x, y, 2));
      }
    });
    P.add("bed", b, N, N);
    ppm(std::string(dir) + "/koi_pond.ppm", N, N, dg);
  }
  {
    const int N = 256;
    vector<V> c(N * N);
    pfor(N, [&](int y) {
      for (int x = 0; x < N; x++) {
        float f = fbm(x / 64.f, y / 64.f, 4, 7, 4);
        c[y * N + x] = mix(V(.42f, .60f, .80f), V(.92f, .94f, .98f), sstep(.35f, .75f, f));
      }
    });
    Random R(5);
    auto line = [&](float x0, float y0, float x1, float y1, float w, V k) {
      int n = hypotf(x1 - x0, y1 - y0) * 2 + 1;
      for (int i = 0; i <= n; i++) {
        float X = mix(x0, x1, (float)i / n), Y = mix(y0, y1, (float)i / n);
        for (int a = -3; a <= 3; a++)
          for (int b = -3; b <= 3; b++) {
            float d = hypotf(a, b);
            if (d < w) {
              auto &q = c[(((int)Y + b) & 255) * N + (((int)X + a) & 255)];
              q = mix(q, k, .8f);
            }
          }
      }
    };
    std::function<void(float, float, float, float, int)> g = [&](float x, float y, float a, float l, int d) {
      float X = x + cosf(a) * l, Y = y + sinf(a) * l;
      line(x, y, X, Y, max(.8f, 3.2f - d * .8f), V(.16f, .12f, .12f));
      if (d > 1)
        for (int i = 0; i < 16; i++) {
          float bx = X + R.r(-13, 13), by = Y + R.r(-13, 13), r = R.r(1.6f, 3.8f);
          V k = mix(V(.98f, .72f, .82f), V(1, .93f, .96f), R.f());
          for (int u = -4; u <= 4; u++)
            for (int v = -4; v <= 4; v++)
              if (hypotf(u, v) < r) c[(((int)by + v) & 255) * N + (((int)bx + u) & 255)] = k;
        }
      if (d < 5)
        for (int i = 0; i < 2; i++) g(X, Y, a + R.r(-.75f, .75f), l * R.r(.7f, .92f), d + 1);
    };
    g(0, 40, .5f, 46, 0);
    g(250, 200, 3.5f, 42, 0);
    g(120, 250, -1.2f, 36, 1);
    vector<uint16_t> b(N * N);
    for (int i = 0; i < N * N; i++) b[i] = to565(c[i], hash2(i, 3, 1));
    P.add("canopy", b, N, N);
    ppm(std::string(dir) + "/koi_canopy.ppm", N, N, c);
  }
  {
    vector<uint16_t> k(KOI_N * KOI_TW * KOI_TH);
    vector<V> dg(KOI_N * KOI_TH * KOI_TW);
    for (int f = 0; f < KOI_N; f++)
      for (int y = 0; y < KOI_TH; y++)
        for (int x = 0; x < KOI_TW; x++) {
          float u = (float)x / KOI_TW, v = (y + .5f) / KOI_TH * 2 - 1;
          float n = fbm(u * 5 + f * 7.3f, v * 1.3f + f * 3, 4, f * 11), n2 = fbm(u * 7 + f * 3.3f + 9, v * 1.8f + 4, 4, f * 11 + 5);
          V w(.97f, .94f, .90f), r(.93f, .24f, .07f), bk(.08f, .08f, .10f), c = w;
          float R = sstep(.50f, .535f, n), B = sstep(.60f, .63f, n2);
          if (f == 0) c = mix(w, r, R);
          if (f == 1) c = mix(mix(w, r, R), bk, B);
          if (f == 2) c = mix(mix(bk, r, sstep(.46f, .5f, n)), w, sstep(.62f, .66f, n2));
          if (f == 3) c = V(.98f, .72f, .22f) * (.9f + .2f * n);
          if (f == 4) c = mix(V(.42f, .50f, .60f), r, sstep(.45f, .9f, fabsf(v)) * .9f);
          if (f == 5) c = (hypotf(u - .17f, v * .45f) < .09f) ? V(.90f, .10f, .05f) : w;
          if (u < .10f) c = mix(c, V(c.x, c.y * .93f, c.z * .9f), .6f);
          float sc = .93f + .10f * ((int(u * 46) + int((v + 1) * 6)) & 1);
          if (u > .2f && u < .9f) c = c * sc;
          c = c * (1.05f - .42f * v * v);
          if (u < .115f && u > .075f && fabsf(fabsf(v) - .62f) < .13f) c = V(.02f, .02f, .03f);
          if (fabsf(v) < .10f && u > .3f && u < .72f) c = c * .80f;
          k[(f * KOI_TH + y) * KOI_TW + x] = to565(c);
          dg[(f * KOI_TH + y) * KOI_TW + x] = c;
        }
    P.add("koi", k, KOI_TW, KOI_TH);
    ppm(std::string(dir) + "/koi_koi.ppm", KOI_TW, KOI_TH * KOI_N, dg);
  }
  {
    const int N = PAD_N;
    vector<uint8_t> a(N * N * 4);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        V c;
        float A = 0;
        for (int k = 0; k < 4; k++) {
          float u = ((x + (k & 1) * .5f) / N) * 2 - 1, v = ((y + (k >> 1) * .5f) / N) * 2 - 1, r = hypotf(u, v), t = atan2f(v, u);
          float e = .93f + .02f * sinf(t * 9);
          bool in = r < e && !(fabsf(t) < .17f * (r > .08f));
          if (!in) continue;
          A += .25f;
          float vein = powf(fabsf(cosf(t * 8)), 18) * sstep(.05f, .3f, r) * (1 - r * .6f);
          float n = fbm(u * 6, v * 6, 4, 8);
          V g = mix(V(.20f, .46f, .20f), V(.46f, .68f, .26f), n * .8f + .2f * r);
          g = mix(g, V(.62f, .78f, .40f), vein * .5f);
          g = g * (.86f + .22f * (-u - v) * .5f + .12f * r);
          if (r > e - .06f) g = mix(g, V(.62f, .42f, .24f), .6f);
          c = c + g * .25f;
        }
        int i = (y * N + x) * 4;
        a[i] = u8(c.x);
        a[i + 1] = u8(c.y);
        a[i + 2] = u8(c.z);
        a[i + 3] = u8(A);
      }
    P.add("pad", a, N, N);
  }
  return P.write(dir, name);
}

int main(int c, char **v) { return bake_main(c, v, {{"spring", spring}, {"koi", koi}, {"summer", summer}, {"autumn", autumn}, {"winter", winter}}); }
