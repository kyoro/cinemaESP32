// Buildings and boats of a Japanese landscape. Sizes in metres; every mesh is lit by the baker, so give each one a place in the world.
// These are also the worked examples of how to spend triangles: thin details have only the faces a visitor can see (Mesh::only).
#pragma once
#include "geometry.h"

namespace cinema::bake {
inline void torii(Mesh &M, V p, float yaw, float s) {
  V red = hexc(0xd8391e), blk = hexc(0x2a2424);
  M.begin(p, yaw, s);
  for (int k = -1; k <= 1; k += 2) {
    M.cyl({k * 2.75f, -2.5f, 0}, {k * 2.45f, 5.4f, 0}, .34f, .29f, red, 12, 6);
    M.cyl({k * 2.76f, -.2f, 0}, {k * 2.72f, .75f, 0}, .40f, .385f, blk, 12, 1);
    for (int j = -1; j <= 1; j += 2) {
      M.cyl({k * 2.75f, -2.5f, j * 1.35f}, {k * 2.68f, 2.6f, j * 1.25f}, .18f, .16f, red, 8, 4);
      M.box({k * 2.68f, 2.66f, j * 1.25f}, {.25f, .07f, .25f}, blk);
    }
    for (float y : {.9f, 2.0f}) M.box({k * 2.7f, y, 0}, {.09f, .12f, 1.75f}, red, 0, 1, 1, 4);
  }
  M.box({0, 4.25f, 0}, {3.35f, .20f, .13f}, red, 0, 8);
  M.box({0, 4.85f, 0}, {.17f, .45f, .12f}, red);
  M.box({0, 4.85f, -.14f}, {.26f, .36f, .03f}, hexc(0xd9a93a));
  auto beam = [&](float y, float hw, float hh, float hd, V c, float up) {
    int n = 12;
    for (int i = 0; i < n; i++) {
      float a = -1 + 2.f * i / n, b = -1 + 2.f * (i + 1) / n;
      auto Y = [&](float t) { return y + up * t * t * fabsf(t); };
      float x0 = a * hw, x1 = b * hw, y0 = Y(a), y1 = Y(b);
      M.quad({x0, y0 - hh, -hd}, {x0, y0 + hh, -hd}, {x1, y1 + hh, -hd}, {x1, y1 - hh, -hd}, c);
      M.quad({x1, y1 - hh, hd}, {x1, y1 + hh, hd}, {x0, y0 + hh, hd}, {x0, y0 - hh, hd}, c);
      M.quad({x0, y0 + hh, -hd}, {x0, y0 + hh, hd}, {x1, y1 + hh, hd}, {x1, y1 + hh, -hd}, c);
      M.quad({x0, y0 - hh, hd}, {x0, y0 - hh, -hd}, {x1, y1 - hh, -hd}, {x1, y1 - hh, hd}, c);
      if (i == 0) M.quad({x0, y0 - hh, hd}, {x0, y0 + hh, hd}, {x0, y0 + hh, -hd}, {x0, y0 - hh, -hd}, c);
      if (i == n - 1) M.quad({x1, y1 - hh, -hd}, {x1, y1 + hh, -hd}, {x1, y1 + hh, hd}, {x1, y1 - hh, hd}, c);
    }
  };
  beam(5.50f, 3.75f, .17f, .25f, red, .38f);
  beam(5.80f, 4.15f, .15f, .38f, blk, .50f);
  M.end();
}
inline void roof(Mesh &M, float y, float R, float r, float rise, float th, float up, V tile, V under,
                 V edge) { // square hipped roof with sweeping corners
  for (int s = 0; s < 4; s++) {
    float a = s * PI / 2, ca = cosf(a), sa = sinf(a);
    auto rot = [=](V p) { return V(p.x * ca + p.z * sa, p.y, -p.x * sa + p.z * ca); };
    auto P = [=](float u, float v, float dy) {
      float t = u * 2 - 1, w = mix(R, r, v);
      float yy = y + rise * (v * .55f + v * v * .45f) + up * powf(fabsf(t), 3) * (1 - v) * (1 - v) + dy;
      return rot(V(-t * w, yy, w));
    };
    M.grid(
        8, 2, [=](float u, float v) { return P(1 - u, v, th); },
        [=](float u, float v) {
          float k = (int(roundf(u * 8)) & 1) ? .80f : 1.12f;
          return tile * k;
        });
    M.grid(8, 1, [=](float u, float v) { return P(1 - u, 0, v * th); }, [=](float, float) { return edge; });
    M.grid(
        8, 1, [=](float u, float v) { return P(u, v * .85f, 0); }, [=](float u, float) { return under * ((int(roundf(u * 8)) & 1) ? .8f : 1.1f); });
  }
}
inline void pagoda(Mesh &M, V p, float yaw) {
  V red = hexc(0xb8351f), wall = hexc(0xe9dfca), tile = hexc(0x4c5560), dk = hexc(0x4a2a1c), stone = hexc(0x9a948a), gold = hexc(0xe0b040);
  M.begin(p, yaw, 1);
  M.box({0, .1f, 0}, {5.4f, .6f, 5.4f}, stone, 0, 6, 1, 6, false);
  M.box({0, .75f, -5.9f}, {1.2f, .25f, .6f}, stone);
  float y = .7f;
  for (int k = 0; k < 5; k++) {
    float w = 2.75f - k * .26f, h = k ? 1.75f : 2.9f, R = w + 2.15f - k * .06f;
    const float up = h + (k == 4 ? 1.22f : .68f); // the wall ends under the roof, not below it: from the ground one would look through
    M.box({0, y + up * .5f, 0}, {w, up * .5f, w}, wall, 0, 3, 2, 3, false);
    for (int s = 0; s < 4; s++) {
      const int fr = (const int[]){2, 8, 1, 4}[s];
      float a = s * PI / 2, ca = cosf(a), sa = sinf(a);
      auto T = [&](V q) { return V(q.x * ca + q.z * sa, q.y, -q.x * sa + q.z * ca); };
      for (int c = 0; c < 4; c++) {
        float x = -w + c * 2 * w / 3;
        V q = T({x, y + h * .5f, w + .05f});
        M.only = fr;
        M.box(q, V(.13f, h * .5f, .13f), red, 0, 1, 1, 1, false);
      }
      for (float yy : {y + .12f, y + h - .28f}) {
        V q = T({0, yy, w + .04f});
        bool xz = s & 1;
        M.only = fr;
        M.box(q, xz ? V(.09f, .12f, w) : V(w, .12f, .09f), red, 0, xz ? 1 : 2, 1, xz ? 2 : 1);
      }
      V q = T({0, y + h * .45f, w + .07f});
      bool xz = s & 1;
      M.only = fr;
      M.box(q, xz ? V(.04f, h * .32f, w * .30f) : V(w * .30f, h * .32f, .04f), k ? hexc(0xffb050) : dk, k ? 22 : 0);
      if (k) {
        V a0 = T({-w - .75f, y + .62f, w + .75f}), b0 = T({w + .75f, y + .62f, w + .75f});
        M.cyl(a0, b0, .05f, .05f, red, 4, 1);
        V d = T({0, y + .05f, w + .45f});
        M.only = fr | 48;
        M.box(d, xz ? V(.38f, .05f, w + .8f) : V(w + .8f, .05f, .38f), red, 0, xz ? 1 : 4, 1, xz ? 4 : 1);
        for (int c = 0; c < 4; c++) {
          V e = T({(-1 + c / 1.5f) * (w + .75f), y + .33f, w + .75f});
          M.only = fr;
          M.box(e, {.05f, .3f, .05f}, red, 0, 1, 1, 1, false);
        }
      }
    }
    roof(M, y + h - .05f, R, w - .42f, k == 4 ? 1.75f : 1.0f, .16f, .62f, tile, red * .75f, dk);
    y += h + (k == 4 ? 1.6f : .72f);
  }
  M.cyl({0, y - .2f, 0}, {0, y + 6.0f, 0}, .09f, .05f, gold, 6, 2);
  for (int i = 0; i < 9; i++) M.cyl({0, y + 1.0f + i * .42f, 0}, {0, y + 1.12f + i * .42f, 0}, .46f - i * .025f, .46f - i * .025f, gold, 6, 1);
  M.box({0, y + .2f, 0}, {.5f, .25f, .5f}, gold);
  M.cyl({0, y + 5.7f, 0}, {0, y + 6.1f, 0}, .18f, .02f, gold, 8);
  M.end();
}
inline void lanternStone(Mesh &M, V p, float s, float e) {
  V st = hexc(0x8d8a82), li = hexc(0xffc070);
  M.begin(p, .4f, s);
  M.box({0, .05f, 0}, {.36f, .12f, .36f}, st);
  M.cyl({0, .1f, 0}, {0, 1.15f, 0}, .13f, .12f, st, 6, 2);
  M.box({0, 1.2f, 0}, {.28f, .07f, .28f}, st);
  M.box({0, 1.42f, 0}, {.17f, .16f, .17f}, e > 0 ? li : hexc(0x504838), e);
  for (int a = -1; a < 2; a += 2)
    for (int b = -1; b < 2; b += 2) M.box({a * .19f, 1.42f, b * .19f}, {.035f, .16f, .035f}, st);
  M.cyl({0, 1.58f, 0}, {0, 1.85f, 0}, .44f, .10f, st, 6, 2);
  M.cyl({0, 1.85f, 0}, {0, 2.05f, 0}, .08f, .02f, st, 5);
  M.end();
}
inline void gassho(Mesh &M, V p, float yaw, float s) {
  V wood = hexc(0x5b4230), dark = hexc(0x3a2a20), snow = V(.90f, .93f, 1.f), thatch = hexc(0x6b5a48), win = hexc(0xffb45a);
  M.begin(p, yaw, s);
  float L = 6.2f, W = 4.0f, h = 3.5f, rt = 10.0f, ov = 1.0f;
  M.box({0, h * .5f - .4f, 0}, {L, h * .5f + .4f, W}, wood, 0, 3, 1, 2, false);
  for (int k = -1; k <= 1; k += 2) {
    for (int i = 0; i < 5; i++) {
      float x = -L + 1.2f + i * 2.4f;
      M.only = k > 0 ? 2 : 1;
      M.box({x, 1.35f, k * (W + .03f)}, {.72f, .62f, .05f}, i == 2 ? dark : win, i == 2 ? 0 : 36, 1, 1, 1, false);
      M.only = k > 0 ? 2 : 1;
      M.box({x, 1.35f, k * (W + .09f)}, {.04f, .62f, .03f}, dark);
      M.only = k > 0 ? 2 : 1;
      M.box({x, 1.35f, k * (W + .09f)}, {.72f, .04f, .03f}, dark);
    }
  }
  for (int k = -1; k <= 1; k += 2) {
    float x = k * L; // gable walls
    V a(x, h, -W), b(x, h, W), c(x, rt - .08f, 0);
    if (k > 0) M.quad(a, mix(a, c, 1), c, b, wood * 1.1f, 0, 2, 2);
    else M.quad(b, c, c, a, wood * 1.1f, 0, 2, 2);
    for (int f = 0; f < 3; f++) {
      float yy = h + .7f + f * 1.75f, ww = (1 - (yy - h) / (rt - h)) * W * .52f;
      M.only = k > 0 ? 8 : 4;
      M.box({x + k * .04f, yy, 0}, {.05f, .55f, ww}, win, 30);
      for (int j = -1; j <= 1; j++) {
        M.only = k > 0 ? 8 : 4;
        M.box({x + k * .10f, yy, j * ww * .5f}, {.03f, .55f, .05f}, dark);
      }
      M.only = k > 0 ? 8 : 4;
      M.box({x + k * .08f, yy - .75f, 0}, {.10f, .07f, ww * 1.5f}, dark);
    }
  }
  float e = W + 1.25f, ey = 1.6f;
  auto bump = [](float u, float v) { return .10f * sinf(u * 9 + v * 5) + .06f * sinf(u * 23); };
  for (int k = -1; k <= 1; k += 2) {
    auto P = [=](float u, float v, float t) {
      float x = (u * 2 - 1) * (L + ov);
      x *= k;
      return V(x, mix(ey, rt, v) + t + (t > .3f ? bump(u, v) * (1 - v * .6f) : 0), k * mix(e, 0, v));
    };
    M.grid(4, 3, [=](float u, float v) { return P(u, v, .75f); }, [=](float, float) { return snow; });
    M.grid(2, 1, [=](float u, float v) { return P(1 - u, v, 0); }, [=](float, float) { return thatch; });
    M.grid(4, 1, [=](float u, float v) { return P(u, 0, mix(0, .75f, v)); }, [=](float, float v) { return v < .5f ? thatch : snow; });
    for (int q = 0; q < 4; q++)
      M.grid(
          2, 3,
          [=](float w, float v) {
            if (q & 2) w = 1 - w;
            return P(q & 1, v, w * .75f);
          },
          [=](float w, float v) {
            if (q & 2) w = 1 - w;
            return w > .4f ? snow : thatch;
          });
  }
  M.end();
}
inline void bridge(Mesh &M, V p, float yaw, float s) {
  V red = hexc(0xc8321c), dk = hexc(0x6b3a22), gold = hexc(0xd8a83c);
  M.begin(p, yaw, s);
  float L = 9, W = 1.5f, top = 3.1f;
  auto Y = [=](float t) { return top * (1 - t * t) + .4f; };
  int n = 16;
  for (int i = 0; i < n; i++) {
    float a = -1 + 2.f * i / n, b = -1 + 2.f * (i + 1) / n, x0 = a * L, x1 = b * L, y0 = Y(a), y1 = Y(b);
    M.quad({x0, y0, -W}, {x0, y0, W}, {x1, y1, W}, {x1, y1, -W}, dk * 1.6f, 0, 2);
    M.quad({x0, y0 - .35f, W}, {x0, y0 - .35f, -W}, {x1, y1 - .35f, -W}, {x1, y1 - .35f, W}, dk);
    for (int k = -1; k <= 1; k += 2) {
      float z = k * W;
      if (k < 0) M.quad({x0, y0 - .4f, z}, {x0, y0 + .06f, z}, {x1, y1 + .06f, z}, {x1, y1 - .4f, z}, red);
      else M.quad({x1, y1 - .4f, z}, {x1, y1 + .06f, z}, {x0, y0 + .06f, z}, {x0, y0 - .4f, z}, red);
      M.cyl({x0, y0 + .95f, z}, {x1, y1 + .95f, z}, .07f, .07f, red, 3);
      M.cyl({x0, y0 + .5f, z}, {x1, y1 + .5f, z}, .045f, .045f, red, 3);
      if (!(i & 1) || i == n - 1) {
        float x = i == n - 1 ? x1 : x0, y = i == n - 1 ? y1 : y0;
        M.only = 15;
        M.box({x, y + .55f, z}, {.075f, .55f, .075f}, red);
        if (i % 4 == 0 || i == n - 1) M.cyl({x, y + 1.1f, z}, {x, y + 1.35f, z}, .10f, .03f, gold, 4);
      }
    }
  }
  for (float t : {-.62f, -.22f, .22f, .62f})
    for (int k = -1; k <= 1; k += 2) M.cyl({t * L, -2.5f, k * 1.2f}, {t * L, Y(t) - .2f, k * 1.2f}, .16f, .15f, red, 7, 3);
  M.end();
}
inline void boat(Mesh &M, V p, uint32_t dyn, bool lantern = false) {
  V w = hexc(0x7a5636), in = hexc(0x9a7850);
  M.begin(p, 0, 1, dyn);
  auto hull = [](float u, float v, float in) {
    float t = u * 2 - 1, b = (.82f - in) * powf(max(0.f, 1 - t * t * t * t), .7f) + .02f;
    float a = (v * 2 - 1);
    return V(t * (3.2f - in), mix(-.25f, .42f + .45f * t * t * t * t, powf(fabsf(a), 1.6f)) + in * .6f * (1 - fabsf(a)), a * b);
  };
  M.grid(12, 6, [=](float u, float v) { return hull(1 - u, v, 0); }, [=](float, float) { return w; });
  M.grid(12, 6, [=](float u, float v) { return hull(u, v, .07f); }, [=](float, float) { return in; });
  for (float x : {-1.2f, .9f}) M.box({x, .25f, 0}, {.18f, .04f, .68f}, in);
  if (lantern) {
    M.cyl({-2.2f, .2f, 0}, {-2.2f, 2.0f, 0}, .04f, .04f, w, 5);
    M.box({-2.2f, 1.75f, 0}, {.2f, .28f, .2f}, hexc(0xffb050), 60);
  }
  M.end();
}
inline void floatLantern(Mesh &M, uint32_t dyn) {
  M.begin(V(), 0, 1, dyn);
  M.box({0, .03f, 0}, {.34f, .05f, .34f}, hexc(0x6a4a2c));
  V p = hexc(0xffa040);
  float w = .24f;
  for (int s = 0; s < 4; s++) {
    float a = s * PI / 2, ca = cosf(a), sa = sinf(a);
    auto T = [&](V q) { return V(q.x * ca + q.z * sa, q.y, -q.x * sa + q.z * ca); };
    M.grid(
        1, 3, [=](float u, float v) { return T(V((u * 2 - 1) * w, .08f + v * .62f, w)); },
        [=](float, float v) { return mix(V(1, .62f, .22f), V(.9f, .22f, .06f), fabsf(v - .35f) * 1.3f); }, 90);
    M.only = 15;
    M.box(T({w, .4f, w}), {.02f, .33f, .02f}, hexc(0x302018));
  }
  M.end();
}

} // namespace cinema::bake
