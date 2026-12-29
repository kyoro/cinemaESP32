// Shows, camera, touch gestures, streaming of packs from flash to PSRAM.
#include "cinema/core.h"

namespace cinema {
Rng g_rng;
Common g_com;
uint8_t *g_arena;
uint32_t g_frame;
int g_c0 = 0, g_cs = 1;
Stats g_stats;
#ifndef ESP_PLATFORM
uint64_t g_work[NWORK];
#endif
constexpr float WIPE = 1.9f;
static const uint8_t *s_assets;
static const Directory *s_dir;
static ShowList s_list;
static int s_pack[MAXPACK]; // show -> pack
static uint8_t *s_slot[2];
static int s_cur, s_slotPack[2] = {-1, -1};
static uint32_t s_loadPos;
static int s_loading = -1;
static float s_T, s_showT;
static int s_show, s_nextShow = -1;
static Scene *s_scene;
static float s_yaw, s_yawV, s_pitch, s_pitchV, s_idle = 99, s_wipe = 1, s_wipeDir = -1;
static uint16_t *s_old; // the last picture of the previous shot
static bool s_hold;

ShowList engine_shows() { return s_list; }
void engine_interlace(bool on) {
  g_cs = on ? 2 : 1;
  g_c0 = 0;
}

// ---------------------------------------------------------------- packs
const RawBlob *raw_find(const uint8_t *pack, const char *name) {
  const RawHdr *h = (const RawHdr *)pack;
  for (uint32_t i = 0; i < h->n; i++)
    if (!strncmp(h->blob[i].name, name, sizeof h->blob[i].name)) return &h->blob[i];
  return nullptr;
}
static int find_pack(const char *name) {
  for (uint32_t i = 0; i < s_dir->n; i++)
    if (!strncmp(s_dir->pack[i].name, name, sizeof s_dir->pack[i].name)) return i;
  return -1;
}

static inline int lin12(float v) { return (int)(v * ONE); }
static Px px3(V3f c, float k = 1) { return {(uint16_t)lin12(c.x * k), (uint16_t)lin12(c.y * k), (uint16_t)lin12(c.z * k), 0}; }
static void bind(int slot, const Look *C) {
  s_cur = slot;
  const uint8_t *b = s_slot[slot];
  const LandHdr *H = (const LandHdr *)b;
  g_land = {b, H, C};
  for (int i = 0; i < MAP_MIPS; i++) env.map[i] = at<Texel>(H->map[i]);
  env.pano = at<uint32_t>(H->pano);
  env.cell = CELL;
  env.hmax = H->hmax + .3f;
  for (int i = 0; i < SKYN; i++) {
    static const float K[4] = {0, .12f, .40f, 1.1f};
    const float s = i * 4 / FOCAL;
    const int k = s < K[1] ? 0 : s < K[2] ? 1 : 2;
    float t = clampf((s - K[k]) / (K[k + 1] - K[k]), 0, 1);
    t = t * .7f + t * t * (3 - 2 * t) * .3f;
    const V3f a = C->sky[k], c = C->sky[k + 1];
    env.sky[i] = px3({mixf(a.x, c.x, t), mixf(a.y, c.y, t), mixf(a.z, c.z, t)});
  }
  env.fog = px3(C->fog);
  env.glow = px3(C->glow);
  env.deep = px3(C->deep);
  env.cl = px3(C->cloudLit);
  env.cd = px3(C->cloudDark);
  env.foam = px3({C->fog.x * .9f + .08f, C->fog.y * .9f + .08f, C->fog.z * .9f + .08f});
  env.glowK = C->glowK;
  env.glowAmp = C->glowAmp;
  env.cloudAmt = C->cloudAmt;
  env.mistTop = C->mistTop;
  env.mistInv = 1 / C->mistTop;
  env.wave = C->wave;
  env.detail = C->detail;
  env.bloomK = C->bloom;
  env.rays = C->rays;
  env.shAmt = (int)C->shadow;
  for (int i = 0; i < 512; i++) {
    env.fogT[i] = (int)(256 * (1 - expf(-i * C->fogK)));
    env.mistT[i] = (int)(256 * C->mist * (1 - expf(-i * C->mistK)));
  }
  for (int i = 0; i < 256; i++) env.trans[i] = (int)(235 * expf(-(i / 40.f) * 1.1f / C->clarity));
  {
    int i = 0;
    while (i < 250 && env.trans[i] > 44) i++;
    env.deepH = -i / 40.f;
  } // deeper than this the bed cannot be seen
  view.nring = 0;
}
void engine_seek(float t) { s_T = t, s_showT = 20; }
float engine_time() { return s_T; }
void engine_reenter() { s_scene->enter(g_land.b); }
void engine_relook() { bind(s_cur, g_land.look); }
static bool is_land(int p) { return p >= 0 && *(const uint32_t *)(s_assets + s_dir->pack[p].off) == MAGIC_LAND; }
static void load_step(size_t bytes) { // stream the next landscape a little every frame
  if (s_loading < 0) return;
  const int sl = s_cur ^ 1;
  const uint32_t sz = s_dir->pack[s_loading].size;
  if (sz > SLOT) {
    TOO_BIG("bytes in a pack", sz);
    return;
  }
  size_t n = sz - s_loadPos;
  if (n > bytes) n = bytes;
  memcpy(s_slot[sl] + s_loadPos, s_assets + s_dir->pack[s_loading].off + s_loadPos, n);
  s_loadPos += n;
  if (s_loadPos >= sz) {
    s_slotPack[sl] = s_loading;
    s_loading = -1;
  }
}
static void request(int p) {
  if (s_slotPack[0] == p || s_slotPack[1] == p || s_loading == p) return;
  s_slotPack[s_cur ^ 1] = -1;
  s_loading = p;
  s_loadPos = 0;
}

static void enter(int show) {
  s_show = show;
  s_showT = 0;
  s_yaw = s_yawV = s_pitch = s_pitchV = 0;
  const int p = s_pack[show];
  s_scene = s_list.show[show].scene;
  s_scene->shot = s_list.show[show].shot;
  s_scene->age = 0;
  const uint8_t *pack = s_assets + s_dir->pack[p].off;
  if (s_scene->look) {
    request(p);
    while (s_loading >= 0) load_step(1 << 20);
    bind(s_slotPack[0] == p ? 0 : 1, s_scene->look);
    pack = g_land.b;
    output_title(at<uint8_t>(g_land.h->title), g_land.h->title_w, g_land.h->title_h);
    memset(env.bloom, 0, sizeof env.bloom);
    memset(env.bright, 0, sizeof env.bright);
  } else {
    const RawBlob *t = raw_find(pack, "title");
    output_title(t ? pack + t->off : nullptr, t ? t->w : 0, t ? t->h : 0);
  }
  s_scene->enter(pack);
  for (int k = 1; k < s_list.n; k++) {
    const int q = s_pack[(show + k) % s_list.n];
    if (is_land(q) && s_slotPack[s_cur] != q) {
      request(q);
      break;
    }
  }
}
void engine_hold(bool on) { s_hold = on; }
void engine_goto(int show) {
  enter(show);
  s_nextShow = -1;
  g_ov.from = nullptr;
  s_wipe = 0;
  s_wipeDir = 0;
}

static Show s_shows[MAXPACK];
static bool add_show(Show w, int pack) {
  if (pack < 0) return false;
  const uint8_t *b = s_assets + s_dir->pack[pack].off;
  if (!w.scene) {
    if (!is_land(pack) || !(w.scene = play_scene(b))) return false;
    const Play &p = *(const Play *)(b + ((const LandHdr *)b)->play);
    memcpy(w.wipe, p.wipe, 3), w.seconds = p.seconds;
  }
  if (is_land(pack) != !!w.scene->look) return false;
  s_pack[s_list.n] = pack, s_shows[s_list.n++] = w;
  return true;
}
bool engine_init(const uint8_t *assets, ShowList shows) {
  s_assets = assets, s_dir = (const Directory *)assets, s_list = {s_shows, 0};
  if (s_dir->magic != MAGIC || shows.n > MAXPACK) return false;
  for (int i = 0; i < shows.n; i++)
    if (!add_show(shows.show[i], find_pack(shows.show[i].pack))) return false;
  for (uint32_t i = 0; !shows.n && i < s_dir->n; i++) add_show({nullptr, s_dir->pack[i].name, {}}, i);
  if (!s_list.n) return false;
  const int c = find_pack("common");
  if (c < 0) return false;
  const uint8_t *cb = assets + s_dir->pack[c].off;
  const CommonHdr *ch = (const CommonHdr *)cb;
  auto cp = [&](void *d, uint32_t o, size_t n) {
    memcpy(d, cb + o, n);
    return d;
  };
  if (!g_arena) { // an editor calls this again with new assets
    g_com.cloud = (uint16_t *)cp(plat_big(131072), ch->cloud, 131072);
    g_com.wave = (int8_t *)cp(plat_fast(8192), ch->wave, 8192);
    for (int m = 0; m < 3; m++) {
      const size_t n = NSPR * (32 >> m) * (32 >> m) * 2;
      g_com.spr[m] = (uint16_t *)cp(m ? plat_fast(n) : plat_big(n), ch->sprites[m], n);
    }
    g_com.noise = (uint8_t *)cp(plat_fast(4096), ch->noise, 4096);
    g_com.detail = (int8_t *)cp(plat_fast(4096), ch->detail, 4096);
    g_arena = (uint8_t *)plat_fast(ARENA);
    for (int q = 0; q < 2; q++) {
      prims.pool[q].cap = 750;
      prims.pool[q].c = (Chunk *)plat_big(sizeof(Chunk) * 750);
      prims.pool[q].next = (uint16_t *)plat_big(1500);
      prims.tv[q] = (TV *)plat_big(sizeof(TV) * MAXTV);
    }
    for (auto &s : s_slot) s = (uint8_t *)plat_big(SLOT);
    output_init();
    render_tables();
  }
  s_slotPack[0] = s_slotPack[1] = s_loading = s_nextShow = -1;
  s_cur = 1;
  enter(0);
  s_wipe = 1;
  s_wipeDir = -1;
  return true;
}

// ---------------------------------------------------------------- per frame
float ground_height(float x, float z) {
  const int u = (int)(x / CELL) & 511, v = (int)(z / CELL) & 511;
  return env.map[0][(((v >> 2) * 128 + (u >> 2)) << 4) | (v & 3) << 2 | (u & 3)].h * H_SCALE;
}
float view_x() { return view.x; }
float view_z() { return view.z; }
void ripple(float x, float z, float strength) {
  if (view.nring == 6) {
    memmove(view.ring, view.ring + 1, sizeof(Ring) * 5);
    view.nring = 5;
  }
  view.ring[view.nring++] = {x, z, 0, strength};
}
int ripple_count() { return view.nring; }
void gust(float strength) { g_gust = strength; }
float gust() { return g_gust; }

static void camera() {
  Camera c{128, 5, 128, 0, 0};
  s_scene->camera(s_T, c);
  const Look *C = g_land.look;
  view.x = c.x;
  view.y = c.y;
  view.z = c.z;
  view.ground = ground_height(c.x, c.z);
  if (view.y < view.ground + 2.4f) view.y = view.ground + 2.4f;
  const float a = c.yaw + s_yaw;
  view.fx = sinf(a);
  view.fz = cosf(a);
  view.rx = view.fz;
  view.rz = -view.fx;
  view.hor = SH * .5f + c.tilt + s_pitch;
  const float az = C->sunAz * .01745329f, sl = tanf(C->sunEl * .01745329f), z = sinf(az) * view.fx + cosf(az) * view.fz;
  view.sunFront = z > .05f;
  if (view.sunFront) {
    view.sunx = SW * .5f + (sinf(az) * view.rx + cosf(az) * view.rz) / z * FOCAL;
    view.suny = sl / z * FOCAL;
  } else {
    view.sunx = 1e5f;
    view.suny = 0;
  }
}
static float s_dt;
static void produce(int job, int) { // geometry runs as two independent producers; static meshes balance the load
  const int core = job;
  uint32_t lap_ = cyc();
  if (job == 0) {
    s_scene->animate(s_T, s_dt);
    if (g_land.look->stars > 0) submit_disc_and_stars(s_T, true);
    LAP(8);
  } else {
    submit_plants();
    LAP(9);
  }
  submit_static(job);
  LAP(10);
}

// touch: drag = look around (with inertia), tap = scene effect, long press = next show
static bool gestures(float dt, const Input &in, float &sx, float &sy) {
  static bool was;
  static float px, py, x0, y0, held;
  bool tap = false;
  if (in.down) {
    if (!was) {
      x0 = px = in.x;
      y0 = py = in.y;
      held = 0;
    }
    const float dx = in.x - px, dy = in.y - py;
    px = in.x;
    py = in.y;
    held += dt;
    s_idle = 0;
    s_yawV = mixf(s_yawV, -dx / FOCAL / dt, .5f);
    s_pitchV = mixf(s_pitchV, dy / dt, .5f);
    if (held > .9f && held < 5 && fabsf(in.x - x0) + fabsf(in.y - y0) < 14 && s_nextShow < 0) {
      s_nextShow = (s_show + 1) % s_list.n;
      s_wipeDir = 1;
      held = 9;
    }
  } else if (was && held < .35f && fabsf(px - x0) + fabsf(py - y0) < 12) tap = true;
  was = in.down;
  sx = x0;
  sy = y0;
  s_yaw += s_yawV * dt;
  s_pitch += s_pitchV * dt;
  if (!in.down) {
    const float d = expf(-dt * 3);
    s_yawV *= d;
    s_pitchV *= d;
    if (s_idle > 5) {
      const float r = 1 - expf(-dt * .5f);
      s_yaw -= s_yaw * r;
      s_pitch -= s_pitch * r;
    }
  }
  s_pitch = clampf(s_pitch, -45, 60);
  const float lim = s_scene->yawLimit;
  if (lim > 0) s_yaw = clampf(s_yaw, -lim, lim);
  else if (s_yaw > 3.14159f) s_yaw -= 6.28318f;
  else if (s_yaw < -3.14159f) s_yaw += 6.28318f;
  return tap;
}
static void on_tap(float sx, float sy) {
  const float dy = sy - view.hor, s = (sx - SW * .5f) / FOCAL, dx = view.fx + view.rx * s, dz = view.fz + view.rz * s;
  if (dy > 2) {
    const float z = view.y * FOCAL / dy, X = view.x + dx * z, Z = view.z + dz * z;
    if (ground_height(X, Z) < 0 && z < 120) {
      ripple(X, Z, 1);
      return;
    }
  }
  g_gust = 1;
  s_scene->tap(dx, dz);
}

void engine_frame(float dt, uint16_t *fb, const uint16_t *prev, const Input &in) {
  const uint32_t t0 = plat_us();
  g_frame++;
  if (g_cs == 2) g_c0 = g_frame & 1;
  if (dt > .1f) dt = .1f;
  s_T += dt;
  s_showT += dt;
  s_idle += dt;
  float sx, sy;
  const bool tap = gestures(dt, in, sx, sy);
  {
    const Show &now = s_list.show[s_show];
    const int next = s_hold ? s_show : (s_show + 1) % s_list.n;
    const float lead = s_list.show[next].cut > 0 ? 0 : WIPE;
    if (s_list.n > 1 && s_showT > now.seconds - lead && s_nextShow < 0 && s_idle > 8 && !(s_hold && now.cut <= 0)) s_nextShow = next, s_wipeDir = 1;
  }
  float wipe = WIPE;
  if (s_nextShow >= 0 && s_list.show[s_nextShow].cut > 0) { // keep the picture that is on the panel and let the next shot run beneath it
    if (!s_old) s_old = (uint16_t *)plat_big(SW * SH * 2);
    memcpy(s_old, prev, SW * SH * 2);
    enter(s_nextShow);
    s_nextShow = -1;
    g_ov.from = s_old, s_wipe = 1, s_wipeDir = -1;
  } else if (s_wipeDir > 0) g_ov.from = nullptr;
  if (g_ov.from) wipe = s_list.show[s_show].cut;
  if (s_wipeDir > 0) {
    s_wipe += dt / wipe;
    if (s_wipe >= 1) {
      s_wipe = 1;
      enter(s_nextShow);
      s_nextShow = -1;
      s_wipeDir = -1;
    }
  } else if (s_wipeDir < 0) {
    s_wipe -= dt / wipe;
    if (s_wipe <= 0) {
      s_wipe = 0;
      s_wipeDir = 0;
    }
  }
  { // a little every frame, but ready in time: short shots leave few frames for 2.6 MB
    size_t n = 48 * 1024;
    const float frames = (s_list.show[s_show].seconds - s_showT) * .7f / dt;
    if (s_loading >= 0 && frames > 1) {
      const size_t need = (size_t)((s_dir->pack[s_loading].size - s_loadPos) / frames);
      if (need > n) n = need;
    }
    load_step(n);
  }
  s_scene->age = s_showT;
  {
    const uint8_t *c = s_list.show[s_nextShow >= 0 ? s_nextShow : s_show].wipe;
    g_ov.wipe = s_wipe;
    g_ov.wr = c[0];
    g_ov.wg = c[1];
    g_ov.wb = c[2];
  }
  {
    const float t = s_showT, len = s_list.show[s_show].seconds;
    if (s_scene->shot) g_ov.ta = 0;
    else if (len < 10) g_ov.ta = clampf((t - .5f) / .5f, 0, 1) * clampf((len - .3f - t) / .6f, 0, 1) * .92f;
    else g_ov.ta = clampf((t - 1.4f) / 1.5f, 0, 1) * clampf((8.f - t) / 1.8f, 0, 1) * .92f;
    g_ov.tx = 238 - t * 1.6f;
    g_ov.ty = 22 + t * .9f;
  } // drifts while it is shown: nothing may burn in
  g_stats.show = s_show;
  const Look *C = s_scene->look;
  if (!C) {
    s_scene->render(s_T, dt, fb, in);
    if (g_cs == 2) deinterlace(fb, prev);
    g_stats.us_geom = g_stats.us_post = 0;
    g_stats.splats = g_stats.tris = g_stats.nodes = 0;
    g_stats.us_strips = plat_us() - t0;
    return;
  }
  env.t = s_T;
  env.cloudU = s_T * C->cloudSpeed * .9f;
  env.cloudV = -s_T * C->cloudSpeed * .5f;
  env.shU = (int)(s_T * 11.f);
  env.shV = (int)(s_T * 7.f);
  g_gust += (0 - g_gust) * (1 - expf(-dt * .9f));
  memset(prims.tri, 0xff, sizeof prims.tri);
  memset(prims.spl, 0xff, sizeof prims.spl); // 0xff.. = NIL
  for (int q = 0; q < 2; q++) {
    prims.pool[q].n = prims.ns[q] = prims.nt[q] = 0;
    for (int i = 0; i < NST; i++) {
      prims.ty0[q][i] = SH;
      prims.ty1[q][i] = -1;
    }
  }
  submit_begin(s_T, C->mirror);
  camera();
  submit_disc_and_stars(s_T, false);
  for (int i = 0; i < view.nring;) {
    Ring &r = view.ring[i];
    r.t += dt;
    r.amp *= expf(-dt * .45f);
    if (r.t > 7) r = view.ring[--view.nring];
    else i++;
  }
  if (tap) on_tap(sx, sy);
  s_scene->update(s_T, dt);
  s_dt = dt;
  plat_parallel(2, produce);
  g_stats.splats = prims.ns[0] + prims.ns[1];
  g_stats.tris = prims.nt[0] + prims.nt[1];
  g_stats.nodes = prims.pool[0].n + prims.pool[1].n;
  g_stats.us_geom = plat_us() - t0;
  render_frame(fb);
  if (g_cs == 2) deinterlace(fb, prev);
}

} // namespace cinema
