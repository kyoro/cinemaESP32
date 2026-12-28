// Data layouts shared by the offline baker, the host simulator and the firmware.
#pragma once
#include <stdint.h>

namespace cinema {

// The picture. Landscape; memory is column-major, which is the native row order of a portrait panel.
constexpr int SW = 320, SH = 240;
constexpr int STW = 8, NST = SW / STW; // rendered as 40 strips of 8 columns
constexpr float FOCAL = 266.f;         // focal length in pixels (62 degrees horizontally)

// The world: a 256 x 256 m height field that repeats, half a metre per cell.
constexpr float CELL = .5f;
constexpr int MAP_SHIFT = 9, MAP_N = 1 << MAP_SHIFT, MAP_MIPS = 5;
constexpr float H_SCALE = 1.f / 128.f;
constexpr int PANO_W = 2048, PANO_H = 96; // distant mountains, all the way round

struct V3f {
  float x, y, z;
};

// Art direction of one landscape. The baker lights the world with it, the engine shades with it.
struct Look {
  float sunAz, sunEl; // degrees; azimuth from +z towards +x
  V3f sun, amb;       // linear light used by the baker
  V3f sky[4];         // display colours at slope 0, .12, .40 and 1.1 above the horizon
  V3f fog;
  float fogK;                 // display colour, density per metre
  float mist, mistTop, mistK; // ground mist: amount, height in metres, density
  V3f deep;
  float wave, clarity; // water: colour of the deep, slope of the waves, clearness
  V3f glow;
  float glowK, glowAmp; // halo around the sun or moon
  V3f cloudLit, cloudDark;
  float cloudAmt, cloudSpeed;
  float discSize;
  V3f disc; // radius in pixels; brightness may exceed 1
  float stars, bloom, rays;
  V3f grade;
  float detail;                     // detail: strength of the fine ground texture
  float shadow = 90, discGain = 46; // cloud shadows on the ground (0..256); disc brightness (17 = plain, 46 = blazing)
  bool moon = false, mirror = true; // draw maria on the disc; draw reflections (off = faster, for scenes without open water)
};

// ---- landscape pack
struct Texel {
  int16_t h;
  uint16_t c;
}; // stored as 4x4 tiles: one 64 B cache line
struct MeshV {
  float x, y, z;
  uint8_t r, g, b, e;
}; // baked colour; e = emissive boost
struct MeshObj { // a cluster of triangles facing the same way
  uint32_t v0, nv, i0, ni;
  float cx, cy, cz, rad;
  uint32_t dyn;                      // 0: static, drawn by the engine; otherwise the tag a scene finds it by
  float ax, ay, az, cut, px, py, pz; // facing cone: invisible when dot(normalize(p - eye), a) >= cut
};
struct TSplat {
  int16_t x, y, z;
  uint8_t r, g, b, size;
}; // leaf cluster: position 1/256 m, size 1/64 m
struct TBranch {
  int16_t a[3], b[3];
  uint8_t ra, rb, r, g, bl, lvl;
}; // radii 1/128 m
struct TreeType {
  uint32_t s0, ns, b0, nb;
  float height, radius;
  uint32_t sprite;
  float sway;
  uint32_t imp, nview;
  float ihalf, icy;
  uint8_t ir, ig, ib, pad; // impostor: distant trees are one pre-rendered picture
};
constexpr int IMP_EXT = 112;                                               // first and last visible row of every column ...
constexpr int IMP_BYTES = IMP_EXT * 2 + (64 * 64 + 32 * 32 + 16 * 16) * 2; // ... then 64, 32 and 16 px versions (alpha << 8 | brightness)
struct TreeInst {
  float x, y, z, scale;
  uint32_t type;
  uint8_t r, g, b, pad;
}; // tint 128 = 1.0
struct Scatter {
  float x, y, z, size;
  uint8_t r, g, b, sprite;
};
struct LandHdr {
  uint32_t magic, size;
  uint32_t map[MAP_MIPS], pano;
  uint32_t verts, idx, objs, splats, branches, types, insts, scatter, title;
  uint32_t nverts, nidx, nobjs, nsplats, nbranches, ntypes, ninsts, nscatter;
  uint32_t title_w, title_h;
  float hmax;
  uint32_t play; // offset of a Play; 0 = this landscape is brought to life by a C++ scene
};

// ---- what a landscape made from a scene.json does
enum CameraKind : uint32_t { CAM_GLIDE = 0, CAM_ORBIT = 1, CAM_PATH = 2 };
enum EffectKind : uint32_t { FX_PETALS = 0, FX_MAPLE = 1, FX_SNOW = 2, FX_FIREFLIES = 3, FX_FIREWORKS = 4, FX_FISH = 5 };
struct CameraKey {
  float x, y, z, yaw, tilt;
};
struct CameraPlan {
  uint32_t kind, nkeys;
  float speed, radius, angle, loop; // orbit: radians per second, metres, start; path: seconds per round
  CameraKey at, sway;               // glide: middle and amplitudes; orbit: at.x and at.z are the centre
  CameraKey key[16];                // path: a closed smooth curve
};
struct EffectPlan {
  uint32_t kind;
  float amount, x, z, w, d;
};
struct MoverPlan {
  uint32_t tag;
  float x, y, z, yaw, driftx, driftz, bob, spin, sway, glow, glowy;
  uint8_t r, g, b, pad;
};
struct Play {
  Look look;
  float seconds, yawLimit;
  uint8_t wipe[4];
  CameraPlan cam;
  uint32_t neffects, nmovers;
  EffectPlan effect[8];
  MoverPlan mover[64];
};

// ---- raw pack: named blobs for scenes that draw themselves
struct RawBlob {
  char name[12];
  uint32_t off, size, w, h;
};
struct RawHdr {
  uint32_t magic, size, n, pad;
  RawBlob blob[1];
};

// ---- common pack: textures every scene uses
constexpr int NSPR = 20;
enum Sprite : uint8_t {
  SPR_GLOW = 0,
  SPR_BLOSSOM = 1,
  SPR_MAPLE = 2,
  SPR_NEEDLES = 3,
  SPR_GRASS = 4,
  SPR_BOKEH = 5,
  SPR_STAR = 6,
  SPR_LEAVES = 7,
  SPR_PETAL = 8 /* 8 frames */,
  SPR_MAPLE_LEAF = 16 /* 3 frames */,
  SPR_DISC = 19
};
struct CommonHdr {
  uint32_t magic, size, cloud, wave, sprites[3], noise, detail;
};

// ---- assets.bin: a directory page, then the packs
constexpr uint32_t MAGIC = 0x314e4943; // "CIN1"
constexpr uint32_t MAGIC_COMMON = MAGIC + 0x01000000, MAGIC_LAND = MAGIC + 0x02000000, MAGIC_RAW = MAGIC + 0x03000000;
constexpr int MAXPACK = 32;
struct PackRef {
  char name[16];
  uint32_t off, size;
};
struct Directory {
  uint32_t magic, n;
  PackRef pack[MAXPACK];
};
constexpr uint32_t SLOT = 2800 * 1024; // PSRAM reserved per landscape; two are resident

} // namespace cinema
