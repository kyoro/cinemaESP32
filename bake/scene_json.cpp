// Turns a scene.json into a landscape. The format is documented in docs/scene-format.md; the editor in the browser writes the same files.
#include "bake.h"
#include "cinema/looks.h"
#include "cinema/plan.h"
#include "mountains.h"
#include "parts.h"
#include <map>

namespace cinema::bake {
static std::string escaped(const std::string &s) {
  std::string r;
  for (char c : s) (c == '"' || c == '\\') ? (r += '\\', r += c) : (r += (unsigned char)c < 32 ? ' ' : c);
  return r;
}
static float rad(const Json &j, float otherwise) { return j.num(otherwise) * PI / 180; }

static Look read_look(const Json &j) {
  const std::string n = j["preset"].str("day");
  const std::map<std::string, const Look *> all = {
      {"dawn", &LOOK_DAWN}, {"day", &LOOK_DAY}, {"golden", &LOOK_GOLDEN}, {"moonlight", &LOOK_MOONLIGHT}, {"snowlight", &LOOK_SNOWLIGHT}};
  if (!all.count(n)) j["preset"].fail("look.preset is one of: dawn day golden moonlight snowlight");
  Look l = *all.at(n);
  auto col = [&](const char *k, V3f &c) {
    const V v = j[k].rgb(V(c));
    c = {v.x, v.y, v.z};
  };
  auto num = [&](const char *k, float &f) { f = j[k].num(f); };
  col("sun", l.sun), col("amb", l.amb), col("fog", l.fog), col("deep", l.deep), col("glow", l.glow), col("cloudLit", l.cloudLit);
  col("cloudDark", l.cloudDark), col("disc", l.disc), col("grade", l.grade);
  for (size_t i = 0; i < 4 && i < j["sky"].size(); i++) {
    const V v = j["sky"][i].rgb(V());
    l.sky[i] = {v.x, v.y, v.z};
  }
  num("sunAz", l.sunAz), num("sunEl", l.sunEl), num("fogK", l.fogK), num("mist", l.mist), num("mistTop", l.mistTop), num("mistK", l.mistK);
  num("wave", l.wave), num("clarity", l.clarity), num("glowK", l.glowK), num("glowAmp", l.glowAmp), num("cloudAmt", l.cloudAmt);
  num("cloudSpeed", l.cloudSpeed), num("discSize", l.discSize), num("stars", l.stars), num("bloom", l.bloom), num("rays", l.rays);
  num("detail", l.detail), num("shadow", l.shadow), num("discGain", l.discGain);
  l.moon = j["moon"].num(l.moon), l.mirror = j["mirror"].num(l.mirror);
  return l;
}

struct Feature {
  int kind;
  float x, z, rx, rz, h, edge, rough, x2, z2;
};
enum { HILL, ISLAND, LAKE, FLAT, MOUNTAINS, RIVER };
static float terrain(float x, float z, float base, float rough, float fine, float border, int s, const vector<Feature> &fs) {
  const float n = fbm(x * .03f, z * .03f, 5, 3 + s) - .5f, r = ridged(x * .011f + 3 + s, z * .011f + 7, 6, 11),
              f = fbm(x * .25f, z * .25f, 4, 5 + s) - .5f;
  float h = base + n * rough + f * fine;
  for (auto &q : fs) {
    const float d = hypotf((x - q.x) / q.rx, (z - q.z) / q.rz) + n * q.rough;
    if (q.kind == HILL) h += q.h * sstep(0, 1, 1 - d) * (.8f + .4f * r);
    if (q.kind == ISLAND) h = max(h, (1 - d) * q.h + f * fine);
    if (q.kind == LAKE) h = min(h, max(-q.h * 3, (d - 1) * q.h) + f * fine * sstep(-.1f, .2f, d - 1));
    if (q.kind == FLAT) h = mix(h, q.h, 1 - sstep(1, 1 + q.edge, d));
    if (q.kind == MOUNTAINS) h += q.h * sstep(1, 1 + q.edge, d) * (.3f + r);
    if (q.kind == RIVER) h = min(h, (segment(x, z, q.x, q.z, q.x2, q.z2) + n * 14 * q.rough - q.rx) * .55f);
  }
  return mix(border, h, edge_fade(x, z));
}

static int read_tree(Land &L, const Json &j, int nth) {
  const std::string k = j["kind"].str("broad");
  const int seed = (int)j["seed"].num(11 + nth * 5);
  const bool snow = j["snow"].num(0);
  struct Kind {
    const char *name;
    TreeShape s;
    int sprite, leaves;
    float sway;
    uint32_t a, b;
  };
  const Kind kinds[] = {
      {"cherry", {2.7f, .25f, 4, .66f, .03f, hexc(0x4a3632), .33f, 5, .62f, {}}, SPR_BLOSSOM, 1500, 1, 0xffdce8, 0xffa0bd},
      {"maple", {1.9f, .20f, 4, .74f, 0, hexc(0x453028), .46f, 3, .6f, {}}, SPR_MAPLE, 900, .9f, 0xd8271a, 0xff8a2a},
      {"broad", {2.0f, .20f, 4, .75f, .04f, hexc(0x3a2c24), .55f, 3, .7f, {}}, SPR_LEAVES, 900, .8f, 0x2f6a3a, 0x7aa64c},
      {"willow", {2.4f, .25f, 4, .62f, .42f, hexc(0x3a2c24), .42f, 4, .5f, {}}, SPR_LEAVES, 1000, 1.6f, 0x5f9a48, 0x9ac060},
      {"bush", {1.5f, .16f, 3, .75f, 0, hexc(0x4a3a2a), .75f, 4, .8f, {}}, SPR_LEAVES, 260, .6f, 0x5c8a3e, 0x9ab860},
      {"bare", {1.9f, .17f, 4, .68f, 0, hexc(0x4a3a34), .22f, 2, .35f, {}}, SPR_BLOSSOM, 500, .6f, 0xd8e0f0, 0xffffff},
  };
  const Json &c = j["colors"];
  if (k == "pine") return L.pine(seed, j["height"].num(7.5f), (int)clamp(j["leaves"].num(650), 60, 3000));
  if (k == "cedar") {
    const float h = j["height"].num(10);
    return L.conifer(seed, h, j["width"].num(h * .24f), c[0].albedo(0x2c5a3c), (int)clamp(j["leaves"].num(240), 60, 3000), snow);
  }
  for (auto &q : kinds)
    if (k == q.name) {
      TreeShape s = q.s;
      const V a = c[0].albedo(q.a), b = c[1] ? c[1].albedo(0) : c[0] ? a : hexc(q.b);
      s.col = [=](Random &r) { return mix(a, b, r.f()); };
      const float g = j["height"].num(0) > 0 ? j["height"].num(0) / (s.len * 2.9f) : 1; // about the height of the finished tree
      s.len *= g, s.rad *= g, s.leafr *= sqrtf(g), s.jit *= g;
      return L.broad(seed, s, q.sprite, (int)clamp(j["leaves"].num(q.leaves), 60, 3000), q.sway, snow);
    }
  j.fail("unknown kind of tree \"" + k + "\": cherry maple broad willow bush bare pine cedar");
}

static void read_camera(const Json &j, CameraPlan &c) {
  const std::string k = j["kind"].str("orbit");
  const Json &s = j["sway"], &at = j["at"];
  if (k == "glide") {
    c.kind = CAM_GLIDE;
    const V p = at.vec(V(128, 6, 44));
    c.at = {p.x, p.y, p.z, rad(j["yaw"], 0), j["tilt"].num(10)};
    c.sway = {s["x"].num(11), s["y"].num(.9f), s["z"].num(3), rad(s["yaw"], 16), s["tilt"].num(5)};
  } else if (k == "orbit") {
    c.kind = CAM_ORBIT;
    c.at = {at[0].num(128), j["height"].num(11), at[1].num(128), rad(j["yaw"], 0), j["tilt"].num(0)};
    c.radius = j["radius"].num(44), c.angle = rad(j["start"], 200),
    c.speed = 2 * PI / (fabsf(j["seconds"].num(110)) < 20 ? 20 : j["seconds"].num(110));
    c.sway = {s["x"].num(1.5f), s["y"].num(2.6f), 0, rad(s["yaw"], 10), s["tilt"].num(8)};
  } else if (k == "path") {
    c.kind = CAM_PATH, c.loop = max(10.f, j["seconds"].num(60));
    for (auto &q : j["points"].list) { // [x, y, z, yaw, tilt]
      if (c.nkeys == 16) j.fail("a path has 16 points at most");
      if (q.size() < 3) q.fail("a point is [x, y, z, yaw, tilt]");
      c.key[c.nkeys++] = {q[0].num(0), q[1].num(0), q[2].num(0), rad(q[3], 0), q[4].num(0)};
    }
    if (c.nkeys < 3) j.fail("a path needs at least 3 points");
  } else j.fail("camera.kind is one of: glide orbit path");
}

// Everything that needs no baking: the editor changes it while the scene runs.
static void read_play(const Json &j, Play &P) {
  P = Play{};
  P.look = read_look(j["look"]);
  P.seconds = clamp(j["seconds"].num(48), 5, 3600);
  const V w = j["wipe"].rgb(V(P.look.fog));
  P.wipe[0] = u8(w.x), P.wipe[1] = u8(w.y), P.wipe[2] = u8(w.z);
  read_camera(j["camera"], P.cam);
  P.yawLimit = P.cam.kind == CAM_GLIDE ? 1 : 0;
  if (j["camera"]["turnLimit"]) P.yawLimit = rad(j["camera"]["turnLimit"], 0);
  // effects
  for (auto &e : j["effects"].list) {
    const char *names[] = {"petals", "maple_leaves", "snow", "fireflies", "fireworks", "fish"};
    const std::string k = e["kind"].str();
    int kind = -1;
    for (int i = 0; i < 6; i++)
      if (k == names[i]) kind = i;
    if (kind < 0) e.fail("an effect is one of: petals maple_leaves snow fireflies fireworks fish");
    if (P.neffects == 8) e.fail("8 effects at most");
    P.effect[P.neffects++] = {(uint32_t)kind,  clamp(e["amount"].num(1), 0, 2),
                              e["x"].num(128), e["z"].num(kind == FX_FIREWORKS ? 210 : 100),
                              e["w"].num(40),  e["d"].num(30)};
  }
}
void scene_play(const char *json, Play &p) { read_play(Json::parse(json), p); }

static std::function<float(float, float)> read_terrain(const Json &j) {
  const int seed = (int)j["seed"].num(5);
  const Json &T = j["terrain"];
  vector<Feature> fs;
  for (auto &f : T["features"].list) {
    const std::string k = f["kind"].str();
    const char *names[] = {"hill", "island", "lake", "flat", "mountains", "river"};
    int kind = -1;
    for (int i = 0; i < 6; i++)
      if (k == names[i]) kind = i;
    if (kind < 0) f.fail("a feature is one of: hill island lake flat mountains river");
    const float r = max(.5f, f["r"].num(kind == RIVER ? 4 : 20)), height[] = {12, 4, 7, 3, 42, 0};
    fs.push_back({kind, f["x"].num(128), f["z"].num(128), max(.5f, f["rx"].num(r)), max(.5f, f["rz"].num(r)), f["h"].num(height[kind]),
                  max(.01f, f["edge"].num(1)), f["rough"].num(.3f), f["x2"].num(200), f["z2"].num(128)});
  }
  const float base = T["base"].num(1.6f), rough = T["rough"].num(2.2f), fine = T["fine"].num(.4f), border = T["border"].num(max(1.2f, base));
  return [=](float x, float z) { return terrain(x, z, base, rough, fine, border, seed % 97, fs); };
}
void scene_heights(const char *json, float *h, int n) {
  const auto f = read_terrain(Json::parse(json));
  for (int z = 0; z < n; z++)
    for (int x = 0; x < n; x++) h[z * n + x] = f(x * 256.f / n, z * 256.f / n);
}
static bool build(const Json &j, const char *name, const char *dir, const std::function<void(std::string)> &warn) {
  static Play P; // written into the pack
  read_play(j, P);
  const int seed = (int)j["seed"].num(5);
  j["title"], j["subtitle"], j["cinema"]; // drawn by tools/cinema.py

  Land L;
  L.begin(name, P.look, seed, read_terrain(j));
  L.camera = [&](float t) { return plan_camera(P.cam, t); };
  L.yawLimit = P.yawLimit, L.play = &P;
  L.optimize = j["optimize"].num(1);
  // where the camera goes: keep it free, and see what is near it
  vector<Camera> eyes;
  for (float t = 0; t < 600; t += 1.5f) eyes.push_back(L.camera(t));
  for (auto &c : eyes) {
    if (c.x < 24 || c.x > 232 || c.z < 24 || c.z > 232) {
      warn("the camera comes close to the border of the map (24 to 232), where the land repeats");
      break;
    }
  }
  for (auto &c : eyes)
    if (c.y < max(0.f, L.height(c.x, c.z)) + .8f) {
      char b[160];
      snprintf(b, sizeof b, "the camera touches the ground near x %.0f, z %.0f: it flies at %.1f m, the ground is at %.1f m", c.x, c.z, c.y,
               L.height(c.x, c.z));
      warn(b);
      break;
    }
  auto near = [&](float x, float z) {
    float d = 1e9f;
    for (auto &c : eyes) d = min(d, hypotf(x - c.x, z - c.z));
    return d;
  };
  L.keepClear = [&](float x, float z) {
    for (auto &c : eyes) {
      const float dx = x - c.x, dz = z - c.z, ahead = dx * sinf(c.yaw) + dz * cosf(c.yaw), side = fabsf(dx * cosf(c.yaw) - dz * sinf(c.yaw));
      if (dx * dx + dz * dz < 30 || (ahead > 0 && ahead < 17 && side < 3 + ahead * .35f)) return true;
    }
    return false;
  };
  // trees
  std::map<std::string, int> types;
  for (auto &f : j["trees"].fields()) f.second.used = true, types[f.first] = 0;
  if (types.size() > 32) j["trees"].fail("32 kinds of trees at most");
  {
    int n = 0;
    for (auto &f : j["trees"].fields()) types[f.first] = read_tree(L, f.second, n++);
  }
  auto type = [&](const Json &t) {
    const std::string n = t.str();
    if (!types.count(n)) t.fail("there is no tree \"" + n + "\" under \"trees\"");
    return types[n];
  };
  // models: first everything that stands still, then one copy of everything that moves, lit where the camera comes closest
  const Json &models = j["models"];
  for (auto &f : models.fields()) f.second.used = true;
  std::map<std::string, Mesh> cache;
  auto model = [&](const Json &m) -> const Mesh & {
    const std::string n = m.str();
    if (!cache.count(n)) {
      if (!models && !named_model(cache[n], n)) m.fail("there is no model \"" + n + "\"");
      if (models) build_model(cache[n], n, models);
    }
    return cache[n];
  };
  auto place = [&](const Mesh &m, V at, float yaw, float scale, uint32_t dyn) {
    for (auto &o : m.o) { // keep its objects apart: they are culled one by one
      Mesh q;
      q.v.assign(m.v.begin() + o.v0, m.v.begin() + o.v1);
      for (int i = o.i0; i < o.i1; i++) q.ix.push_back(m.ix[i] - o.v0);
      L.mesh.begin(at, 0, 1, dyn);
      append(L.mesh, q, Turn(V(0, yaw, 0)), at, V(1, 1, 1), scale);
      L.mesh.end();
    }
  };
  struct Moving {
    uint32_t tag;
    float d;
    V at;
    const Mesh *m;
    float scale;
  };
  std::map<std::string, Moving> moving;
  for (auto &i : j["items"].list) {
    if (!i["model"]) continue;
    const float x = i["x"].num(128), z = i["z"].num(128), scale = i["scale"].num(1), yaw = i["yaw"].num(0);
    const float y = max(0.f, L.height(x, z)) + i["y"].num(0);
    if (scale <= 0) i.fail("scale must be above 0");
    const Json &m = i["move"];
    if (!m) {
      place(model(i["model"]), V(x, y, z), yaw, scale, 0);
      continue;
    }
    if (P.nmovers == 64) i.fail("64 moving things at most");
    const std::string key = i["model"].str() + "/" + std::to_string(scale);
    if (!moving.count(key)) moving[key] = {(uint32_t)moving.size() + 1, 1e9f, V(), &model(i["model"]), scale};
    Moving &q = moving[key];
    if (near(x, z) < q.d) q.d = near(x, z), q.at = V(x, y, z);
    const V d = m["drift"].vec(V()), c = m["light"].rgb(V(1, .55f, .2f));
    P.mover[P.nmovers++] = {q.tag,
                            x,
                            y,
                            z,
                            yaw * PI / 180,
                            d.x,
                            d.z,
                            m["bob"].num(0),
                            rad(m["spin"], 0),
                            rad(m["sway"], 0),
                            m["glow"].num(0),
                            m["glowY"].num(.5f) * scale,
                            u8(c.x),
                            u8(c.y),
                            u8(c.z),
                            0};
  }
  for (auto &m : moving) place(*m.second.m, m.second.at, 0, m.second.scale, m.second.tag);
  // planting
  for (auto &i : j["items"].list)
    if (i["tree"]) {
      const V tint = i["tint"] ? i["tint"].rgb(V()) * 1.f : V(1, 1, 1);
      L.place(type(i["tree"]), i["x"].num(128), i["z"].num(128), i["scale"].num(1), tint);
    } else if (!i["model"]) i.fail("an item needs a \"model\" or a \"tree\"");
  for (auto &p : j["plants"].list) {
    vector<int> t;
    for (auto &k : p["trees"].list) t.push_back(type(k));
    if (t.empty()) p.fail("plants need \"trees\": a list of names");
    const Json &a = p["area"], &h = p["height"], &s = p["scale"];
    const float den = p["density"].num(.5f), lo = h[0].num(.3f), hi = h[1].num(1000);
    const float x = a["x"].num(128), z = a["z"].num(128), r = a["r"].num(1000), rx = a["rx"].num(r), rz = a["rz"].num(r),
                in = a["inner"].num(0); // inner: 0..1, hollow
    L.plant((int)clamp(p["tries"].num(3000), 0, 20000), t, s[0].num(.8f), s[1].num(1.2f), max(1.f, p["gap"].num(5)), [=](float X, float Z, float H) {
      const float d = hypotf((X - x) / rx, (Z - z) / rz);
      return H >= lo && H <= hi && d <= 1 && d >= in ? den : 0.f;
    });
  }
  // grass follows the camera
  const Json &g = j["grass"];
  const float gd = g["density"].num(1);
  vector<float> dist(64 * 64);
  for (int i = 0; i < 4096; i++) dist[i] = near((i & 63) * 4 + 2, (i >> 6) * 4 + 2);
  L.grass.count = (int)clamp(g["count"].num(2400), 0, 4000);
  L.grass.density = [&](float x, float z, float) {
    const float d = dist[((int)z >> 2 & 63) * 64 + ((int)x >> 2 & 63)];
    return d < 2.5f ? 0 : gd * expf(-max(0.f, d - 5) * .08f);
  };
  L.grass.x0 = L.grass.z0 = 24, L.grass.x1 = L.grass.z1 = 232;
  L.grass.light = g["light"].num(1.35f), L.grass.size = g["size"].num(1), L.grass.tint = g["tint"].rgb(V(1, 1, 1));
  // materials
  const Json &m = j["ground"];
  const std::string style = m["style"].str("grass");
  const V a = m["a"].albedo(style == "snow" ? 0xe8eef6 : style == "sand" ? 0xc8b48a : style == "autumn" ? 0x6a7434 : 0x4d7a34);
  const V b = m["b"].albedo(style == "snow" ? 0xf6f8ff : style == "sand" ? 0xe0d0a8 : style == "autumn" ? 0xb59a48 : 0x9cb350);
  const V litter = m["litter"].albedo(style == "autumn" ? 0xd8602a : 0xf6bfd0);
  const float amount = m["litterAmount"].num(style == "autumn" ? .7f : 0);
  if (style != "snow" && style != "sand" && style != "autumn" && style != "grass") m.fail("ground.style is one of: grass autumn sand snow");
  L.ground = [=](const Spot &s) {
    V c = mix(a, b, clamp(s.fine * 1.5f - .25f));
    if (amount > 0)
      c = mix(c, litter * (.7f + .6f * vnoise(s.x * 1.3f, s.z * 1.3f, 18)),
              sstep(1 - amount, 1.05f - amount * .8f, vnoise(s.x * 2.7f, s.z * 2.7f, 8) * .6f + s.coarse * .6f) * .85f);
    if (style != "snow") return style == "sand" ? c : natural_ground(s, c);
    if (s.h < 0) return hexc(0x4a5864) * (.6f + .8f * s.fine);
    return mix(hexc(0x59606a), c, sstep(-.10f, .18f, s.h));
  };
  const Json &f = j["far"];
  const std::string fst = f["style"].str("hills");
  const float amp = f["height"].num(1100), snow = clamp(f["snow"].num(style == "snow" ? 1 : 0));
  const float az = rad(f["volcanoAt"], 8), fd = clamp(f["volcanoDistance"].num(15), 10, 24) * 1000;
  if (fst == "volcano") with_fuji(L, seed & 7, amp, sinf(az) * fd, cosf(az) * fd);
  else if (fst == "hills") L.far = [=](float X, float Z) { return ridges(seed & 7, amp, X, Z); };
  else if (fst != "none") f.fail("far.style is one of: hills volcano none");
  if (fst != "volcano") {
    const V fa = f["a"].albedo(style == "autumn" ? 0x7a4a2a : 0x3c5238), fb = f["b"].albedo(style == "autumn" ? 0xa8683a : 0x566a48);
    L.farGround = [=](const FarSpot &s) {
      return mix(mix(fa, fb, s.fine), V(.93f, .95f, 1), snow * (sstep(.35f, .62f, s.up + (s.fine - .5f) * .35f) * .9f + .05f));
    };
  }
  L.farHaze = f["haze"].num(L.farHaze * 1e6f) * 1e-6f;
  L.lampGlow = j["lampGlow"].num(L.lampGlow);
  j.unused("", warn);
  return L.write(dir);
}

bool bake_scene(const char *text, const char *name, const char *dir) {
  auto say = [&](const char *type, const std::string &s) {
    printf("@{\"type\":\"%s\",\"scene\":\"%s\",\"text\":\"%s\"}\n", type, name, escaped(s).c_str());
  };
  try {
    return build(Json::parse(text), name, dir, [&](std::string s) { say("warning", s); });
  } catch (const std::exception &e) {
    say("error", e.what());
    return false;
  }
}
} // namespace cinema::bake
