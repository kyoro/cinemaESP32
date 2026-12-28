// The engine and the baker for the browser. The page runs one copy for the picture and one in a worker that bakes.
#include "bake.h"
#include "cinema/core.h"
#include "cinema/plan.h"
#include "parts.h"
#include <emscripten.h>
#include <emscripten/heap.h>
#include <sys/stat.h>
#define API extern "C" EMSCRIPTEN_KEEPALIVE

static std::string s_text; // the last message, or a text result
static std::string s_big;
namespace cinema {
void *plat_fast(size_t n) { return memset(aligned_alloc(64, (n + 63) & ~63), 0, n); }
void *plat_big(size_t n) { return plat_fast(n); }
void plat_parallel(int n, void (*fn)(int, int)) {
  for (int i = 0; i < n; i++) fn(i, i & 1);
}
uint32_t plat_us() { return (uint32_t)(emscripten_get_now() * 1000); }
void plat_too_big(const char *what, int) { s_big = what; }
ShowList cinema_shows() { return {}; }
} // namespace cinema
using namespace cinema;
using namespace cinema::bake;

API const char *text() { return s_text.c_str(); }
template <class F> static int guarded(F f) {
  try {
    s_text.clear();
    f();
    return 1;
  } catch (const std::exception &e) {
    s_text = e.what();
    return 0;
  }
}

// ---- baking; packs are written to /o in the memory file system, messages go to the console callback of the module
API int bake_common_pack() {
  mkdir("/o", 0777);
  const char *a[] = {"bake", "common", "/o"};
  return !bake_main(3, (char **)a, {});
}
API int bake_scene_pack(const char *json, int draft) {
  mkdir("/o", 0777);
  Land::draft = draft;
  return bake_scene(json, "scene", "/o");
}
API int link_assets() {
  const char *a[] = {"bake", "link", "/o"};
  return !bake_main(3, (char **)a, {{"scene", nullptr}});
}

// ---- playing: allocate(n), copy an assets.bin there, start()
static uint8_t *s_file;
static std::vector<uint16_t> s_fb(SW *SH), s_pv(SW *SH);
static std::vector<uint8_t> s_rgba(SW * SH * 4, 255);
static Play *play() { // where the running scene reads it: in the assets, not in the engine's copy
  static Play before; // until something has been baked
  if (!g_land.h) return &before;
  const Directory *d = (const Directory *)s_file;
  for (uint32_t i = 0; i < d->n; i++)
    if (!strcmp(d->pack[i].name, "scene")) return (Play *)(s_file + d->pack[i].off + ((LandHdr *)(s_file + d->pack[i].off))->play);
  return &before;
}
API uint8_t *allocate(int n) {
  static int room;
  if (n > room) free(s_file), room = (n + 0x3fffff) & ~0xfffff, s_file = (uint8_t *)aligned_alloc(4096, room);
  return s_file;
}
API int start(float t) {
  if (!engine_init(s_file, {})) return 0;
  engine_interlace(false);
  engine_goto(0);
  engine_seek(t);
  return 1;
}
API uint8_t *frame(float dt, int down, float x, float y) {
  Input in{};
  in.down = down, in.x = x, in.y = y;
  memset(g_work, 0, sizeof g_work);
  s_big.clear();
  std::swap(s_fb, s_pv);
  engine_frame(dt, s_fb.data(), s_pv.data(), in);
  uint8_t *o = s_rgba.data();
  for (int py = 0; py < SH; py++)
    for (int px = 0; px < SW; px++, o += 4) {
      uint16_t q = s_fb[px * SH + py];
      q = q >> 8 | q << 8;
      o[0] = (q >> 11) * 255 / 31, o[1] = (q >> 5 & 63) * 255 / 63, o[2] = (q & 31) * 255 / 31;
    }
  return s_rgba.data();
}
API void seek(float t) { engine_seek(t); }
API float now() { return engine_time(); }
API double *work() { // per interlaced frame, as tools/cinema.py counts it
  static double w[8];
  for (int i = 0; i < NWORK; i++) w[i] = g_work[i] * .5;
  w[2] = g_work[2]; // every triangle is set up in both fields
  w[5] = g_stats.tris, w[6] = g_stats.splats, w[7] = s_big.size();
  return w;
}
API const char *overflow() { return s_big.c_str(); }
API int apply(const char *json) { // look, camera and effects without baking
  return guarded([&] {
    static Play p;
    scene_play(json, p);
    Play &q = *play();
    const bool fx = memcmp(q.effect, p.effect, sizeof p.effect);
    q.look = p.look, q.cam = p.cam, q.yawLimit = p.yawLimit, q.neffects = p.neffects;
    memcpy(q.effect, p.effect, sizeof p.effect);
    if (!g_land.h) return;
    engine_relook();
    if (fx) engine_reenter();
  });
}
API float *camera_at(float t) {
  static Camera c;
  c = plan_camera(play()->cam, t);
  return &c.x;
}
// ---- maps
API float *heights(const char *json, int n) {
  static std::vector<float> h;
  h.resize(n * n);
  return guarded([&] { scene_heights(json, h.data(), n); }) ? h.data() : nullptr;
}
API uint8_t *ground_map() { // 256 x 256 RGBA of the baked ground
  static std::vector<uint8_t> o(256 * 256 * 4, 255);
  const Texel *m = env.map[1];
  for (int z = 0; z < 256; z++)
    for (int x = 0; x < 256; x++) {
      const uint16_t c = m[(((z >> 2) * 64 + (x >> 2)) << 4) | (z & 3) << 2 | (x & 3)].c;
      uint8_t *q = &o[(z * 256 + x) * 4];
      q[0] = (c >> 11) * 255 / 31, q[1] = (c >> 5 & 63) * 255 / 63, q[2] = (c & 31) * 255 / 31;
    }
  return o.data();
}
API int tree_count() { return g_land.h->ninsts; }
API const TreeInst *tree_list() { return at<TreeInst>(g_land.h->insts); }

// ---- modeler: x y z, normal, linear colour, glow, part; three vertices per triangle
API float *model(const char *models, const char *name) {
  static std::vector<float> o;
  return guarded([&] {
    Mesh M;
    std::vector<int> ends;
    build_model(M, name, Json::parse(models), &ends);
    o.assign(1, 0);
    size_t part = 0;
    for (size_t i = 0; i < M.ix.size(); i++) {
      while (part < ends.size() && (int)i >= ends[part]) part++;
      const auto &v = M.v[M.ix[i]];
      for (float f : {v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z, v.c.x, v.c.y, v.c.z, v.e, (float)part}) o.push_back(f);
    }
    o[0] = M.ix.size();
  })
             ? o.data()
             : nullptr;
}

// ---- every value of the look a scene.json asks for, presets filled in, as JSON
API const char *look(const char *json) {
  static std::string o;
  o.clear();
  guarded([&] {
    static Play p;
    scene_play(json, p);
    const Look &l = p.look;
    char b[96];
    auto num = [&](const char *k, float v) { snprintf(b, sizeof b, "%s\"%s\":%.5g", o.empty() ? "{" : ",", k, v), o += b; };
    auto col = [&](const char *k, V3f c) { snprintf(b, sizeof b, "%s\"%s\":[%.4g,%.4g,%.4g]", o.empty() ? "{" : ",", k, c.x, c.y, c.z), o += b; };
#define N(k) num(#k, l.k);
#define C(k) col(#k, l.k);
    N(sunAz)
    N(sunEl) C(sun) C(amb) C(fog) N(fogK) N(mist) N(mistTop) N(mistK) C(deep) N(wave) N(clarity) C(glow) N(glowK) N(glowAmp) C(cloudLit) C(cloudDark)
        N(cloudAmt) N(cloudSpeed) N(discSize) C(disc) N(stars) N(bloom) N(rays) C(grade) N(detail) N(shadow) N(discGain) N(moon) N(mirror) o +=
        ",\"sky\":[";
    for (int i = 0; i < 4; i++) snprintf(b, sizeof b, "%s[%.4g,%.4g,%.4g]", i ? "," : "", l.sky[i].x, l.sky[i].y, l.sky[i].z), o += b;
    o += "]}";
  });
  return o.c_str();
}
