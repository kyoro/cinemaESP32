// Engine internals: numeric helpers, buffers and the state shared by the render stages.
// Scenes normally need only cinema.h; include this to write a renderer of your own (see surface.h for an example).
#pragma once
#include <math.h>
#include <string.h>
#include "cinema.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_cpu.h"
#else
#include <stdio.h>
#include <stdlib.h>
#endif

namespace cinema {

// ---- platform hooks: src/esp/run.cpp on the ESP32-S3, host/sim.cpp on a computer
void *plat_fast(size_t n);                                // internal SRAM, 16-byte aligned
void *plat_big(size_t n);                                 // PSRAM, 64-byte aligned
void plat_parallel(int n, void (*fn)(int job, int core)); // run jobs on both cores, in rough order
uint32_t plat_us();

// a scene that outgrows a buffer must fail the host check instead of silently losing an object
#ifdef __EMSCRIPTEN__
void plat_too_big(const char *what, int n); // the editor tells the user and goes on drawing, as the board does
#define TOO_BIG(what, n) plat_too_big(what, n)
#elif defined(ESP_PLATFORM)
#define TOO_BIG(what, n) ((void)0)
#else
#define TOO_BIG(what, n) (fprintf(stderr, "ERROR: too many %s: %d\n", what, (int)(n)), abort())
#endif
struct Stats {
  int splats, tris, nodes;
  uint32_t us_geom, us_strips, us_post;
  int show;
};
extern Stats g_stats;
// for editors: jump to a moment without the title; use a changed Look
void engine_seek(float t);
float engine_time();
void engine_relook();
void engine_reenter();
// per-stage cycle profile (both cores summed), printed by the firmware
#ifdef ESP_PLATFORM
static inline uint32_t cyc() { return esp_cpu_get_cycle_count(); }
#else
static inline uint32_t cyc() { return 0; }
#endif
constexpr int NPROF = 12; // 8..11: the parts of the geometry stage
extern uint32_t g_prof[2][NPROF];
#define LAP(k)                                                                                                                                       \
  do {                                                                                                                                               \
    uint32_t n_ = cyc();                                                                                                                             \
    g_prof[core][k] += n_ - lap_;                                                                                                                    \
    lap_ = n_;                                                                                                                                       \
  } while (0)

// work done per frame, counted on a computer only: comparable between machines and runs, unlike time
constexpr int NWORK = 5; // terrain steps, water pixels, triangles set up, sprite pixels, samples inside triangles
#ifdef ESP_PLATFORM
#define WORK(k, n) ((void)0)
#else
extern uint64_t g_work[NWORK];
#define WORK(k, n) (g_work[k] += (n))
#endif

// ---- shared internals
// Each stage must be its own function: inlined together their stack frame outgrows the 1 KB reach of l32i/s32i and every spill costs three instructions.
#define STAGE __attribute__((noinline))
#ifdef ESP_PLATFORM
#define PRAM IRAM_ATTR STAGE // per-pixel stages run from internal RAM
#else
#define PRAM STAGE
#endif
struct Px {
  uint16_t r, g, b, w;
}; // 12-bit display colour with headroom, w = K/z
constexpr int ONE = 4080;
constexpr float WK = 52000.f;
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
// reciprocal: the S3 FPU has no divide instruction (GCC calls a ROM routine), so seed + two Newton steps inline
static inline float rsq(float x) { // 1 / sqrt(x)
#ifdef __XTENSA__
  float r, h, t;
  asm("rsqrt0.s %0, %1" : "=f"(r) : "f"(x));
  h = x * .5f;
  for (int i = 0; i < 2; i++) {
    t = 1.5f - h * r * r;
    r *= t;
  }
  return r;
#else
  return 1 / sqrtf(x);
#endif
}
static inline float rcp(float x) {
#ifdef ESP_PLATFORM
  float r, e;
  asm("recip0.s %0, %2\n const.s %1, 1\n msub.s %1, %2, %0\n madd.s %0, %0, %1\n const.s %1, 1\n msub.s %1, %2, %0\n madd.s %0, %0, %1"
      : "=&f"(r), "=&f"(e)
      : "f"(x));
  return r;
#else
  return 1.f / x;
#endif
}

struct Common {
  const uint16_t *cloud;
  int8_t *wave;
  uint16_t *spr[3];
  uint8_t *noise;
  int8_t *detail;
};
extern Common g_com;
extern uint8_t *g_arena;
constexpr size_t ARENA = 169 * 1024; // scratch shared by the two renderers
extern uint32_t g_frame;
// Interlaced rendering: each frame draws columns g_c0, g_c0 + g_cs, ... and the others keep the previous frame (the camera glides,
// so this doubles the frame rate and adds temporal anti-aliasing).
extern int g_c0, g_cs;

struct Overlay {
  const uint8_t *title;
  int tw, th;
  float tx, ty, ta;
  float wipe;
  const uint16_t *from; // the picture that gives way; null: the colour below
  uint8_t wr, wg, wb;
};
extern Overlay g_ov;
void resolve_column(const Px *src, int x, uint16_t *dst, const int16_t *add /* SH*4 or null */, int vig);
void overlay_column(uint16_t *dst, int x);

// ---- renderer state
constexpr int NSTEP = 270, SKYN = 100, BW = 40, BH = 30;
constexpr int MAXTV = 12000, MAXSTRIPSPL = 900;
struct Splat {
  int16_t x, y;
  uint16_t w, rad;
  uint8_t r, g, b, a, sprite, gain;
  uint8_t add : 1, norefl : 1;
  uint8_t pad;
}; // 16 B; x,y 1/8 px, rad 1/16 px
struct TV {
  int16_t x, y, yr;
  uint16_t w;
  uint32_t c;
}; // projected vertex, 1/16 px; colour 10:10:10; w = 0: behind the eye
struct TRec {
  int16_t x[3], y[3];
  uint16_t w[3], pad;
  uint32_t c[3];
}; // self-contained triangle, 32 B
// Geometry is binned straight into per-strip lists of 512-byte chunks, so a strip reads its primitives as sequential cache lines.
// Each core fills its own pool (no locking).
union Chunk {
  TRec t[16];
  Splat s[32];
};
static_assert(sizeof(Chunk) == 512);
constexpr uint16_t NIL = 0xffff;
struct Pool {
  Chunk *c;
  uint16_t *next;
  int n, cap;
};
struct Bin {
  uint16_t head, n;
};
template <class T> static inline T *bin_push(Pool &p, Bin &b) {
  constexpr int N = sizeof(Chunk) / sizeof(T);
  if (b.head == NIL || b.n == N) {
    if (p.n >= p.cap) {
      TOO_BIG("primitive chunks", p.n);
      return nullptr;
    }
    p.next[p.n] = b.head;
    b.head = p.n++;
    b.n = 0;
  }
  return (T *)&p.c[b.head] + b.n++;
}
template <class T, class F> static inline void bin_each(const Pool &p, const Bin &b, F f) {
  constexpr int N = sizeof(Chunk) / sizeof(T);
  for (int h = b.head, n = b.n; h != NIL; h = p.next[h], n = N) {
    const T *t = (const T *)&p.c[h];
    for (int i = 0; i < n; i++) f(t[i]);
  }
}
struct Ring {
  float x, z, t, amp;
};
struct View {
  float x, y, z, fx, fz, rx, rz, hor, ground;
  float sunx, suny;
  bool sunFront;
  int k0;
  float yr0, yr1;
  Ring ring[6];
  int nring;
};
extern const uint8_t *g_imp[48]; // pre-rendered trees: sprite numbers NSPR and up
struct Prim {
  Pool pool[2];
  Bin tri[2][2][NST], spl[2][NST];
  int16_t ty0[2][NST], ty1[2][NST];
  TV *tv[2];
  int ns[2], nt[2];
}; // [producer], tri: [direct / mirrored]
struct Env {
  const Texel *map[MAP_MIPS];
  const uint32_t *pano;
  float cell, hmax;
  Px sky[SKYN];
  Px fog, glow, deep, cl, cd, foam;
  float glowK, glowAmp, cloudAmt, cloudU, cloudV;
  int shU, shV, shAmt;
  uint16_t fogT[512], mistT[512], trans[256];
  float mistTop, mistInv, wave, t, detail, bloomK, rays, deepH;
  int16_t bright[BW][BH][3], bloom[BW][BH][3];
};
extern View view;
extern Prim prims;
extern Env env;
static inline int fogf(int zi, float h) {
  if (zi > 511) zi = 511;
  int f = env.fogT[zi];
  if (h < env.mistTop) f += (int)(env.mistT[zi] * (1.f - (h > 0 ? h : 0) * env.mistInv));
  return f > 256 ? 256 : f;
}
void render_tables();
void render_frame(uint16_t *fb);
void deinterlace(uint16_t *fb, const uint16_t *prev);

// ---- submission (submit.cpp): Q = producer = core, so that no locking is needed
struct Bound {
  const uint8_t *b;
  const LandHdr *h;
  const Look *look;
};
extern Bound g_land; // the landscape being shown
template <class T> static inline const T *at(uint32_t o) { return (const T *)(g_land.b + o); }
void submit_begin(float t, bool mirror);
void submit_static(int core); // static meshes, shared out between both producers
void submit_plants();         // trees and grass; core 1
void submit_disc_and_stars(float t, bool stars);
Scene *play_scene(const uint8_t *pack); // play.cpp: the scene of a pack made from a scene.json; null if it has none
void output_init();
void output_title(const uint8_t *alpha, int w, int h);
extern float g_gust;

} // namespace cinema
