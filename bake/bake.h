// cinemaESP32 baker: describe a landscape in code, get a pack the firmware can draw.
//
// A project's bake.cpp defines one function per pack and ends in bake_main(). tools/cinema.py compiles and runs it.
// Everything expensive (light, shadows, ambient occlusion, distant mountains, pictures of far trees) happens here, on the computer.
#pragma once
#include "cinema/cinema.h"
#include "geometry.h"

namespace cinema::bake {

struct Spot {
  float x, z, h, up, fine, coarse;
}; // a point of the terrain: height, upward part of the normal, two noises in 0..1
struct FarSpot {
  float x, z, y, up, fine;
}; // the same for distant mountains; x and z in metres from the viewer

struct TreeShape { // a broad-leaved tree
  float len, rad;
  int depth;
  float spread, droop; // trunk length and radius, levels of branches, their angle, how much they hang
  V bark;
  float leafr;
  int perTip;
  float jit; // leaf clusters: radius, number per twig, distance from the twig
  std::function<V(Random &)> col;
};
struct Leaf {
  V p;
  float r;
  V c;
};
struct Tree {
  vector<TSplat> s;
  vector<TBranch> b;
  float h, r;
  int spr;
  float sway;
  V cen, rad;
};

struct Grass {                                             // tufts near the camera's path; drawn up to 42 m away
  std::function<float(float x, float z, float h)> density; // probability 0..1
  int count = 2600;
  float x0 = 60, x1 = 196, z0 = 30, z1 = 186;
  float low = .02f, light = 1.35f, size = 1;
  V tint = V(1, 1, 1);
};

struct Land {
  // 1. begin(): the terrain. height(x, z) in metres for 0..256, water below 0. It repeats, so fade it out with edge_fade().
  void begin(const char *name, const Look &look, int seed, std::function<float(float x, float z)> height);
  // 2. trees. Each call adds a type and returns its number; 7 types or fewer get 4 pictures for the distance instead of 2.
  int broad(int seed, const TreeShape &shape, int sprite, int leaves, float sway, bool snow = false);
  int conifer(int seed, float height, float radius, V colour, int leaves, bool snow = false);
  int pine(int seed, float height, int leaves);
  // 3. buildings: mesh.begin(), quads, boxes, cylinders and grids, mesh.end(). See japan.h.
  Mesh mesh;
  // 4. planting
  std::function<bool(float x, float z)> keepClear; // true where the camera passes
  void place(int type, float x, float z, float scale, V tint = V(1, 1, 1));
  void plant(int tries, vector<int> types, float smin, float smax, float gap, std::function<float(float x, float z, float h)> density);
  Grass grass;
  // 5. materials: linear albedo
  std::function<V(const Spot &)> ground = [](const Spot &s) { return mix(hexc(0x4d7a34), hexc(0x9cb350), s.fine); };
  std::function<float(float x, float z)> far = [](float, float) { return 0.f; };
  std::function<V(const FarSpot &)> farGround = [](const FarSpot &s) { return mix(hexc(0x3c5238), hexc(0x566a48), s.fine); };
  float farHaze = .000048f, lampGlow = .010f;
  V lampFill; // light of lamps on the ground and, as a constant, on buildings
  // 6. the camera of the scene, the same function the firmware uses. With it the baker drops every triangle, tree and tuft that is never seen
  // and merges triangles as long as the picture changes by less than `pixels` and `colours` (steps of 255).
  std::function<Camera(float t)> camera;
  float yawLimit = 0, pixels = .6f, colours = 14;
  bool optimize = true;
  static bool draft;          // a tenth of the work for a quick look while editing
  const Play *play = nullptr; // what a scene.json does; stored in the pack
  // 7. write(): traces the light and saves <dir>/<name>.pack with preview pictures next to it
  bool write(const char *dir);

  float height(float x, float z) const;
  bool clearOf(float x, float z, float margin) const; // no static building nearby
  Random R{1};

  struct Tri {
    V a, e1, e2;
  };

private:
  struct Inst {
    V p;
    float s;
    int type;
    V tint;
  };
  const char *name = "";
  const Look *look = nullptr;
  V toSun;
  vector<float> hm;
  vector<Tree> trees;
  vector<Inst> insts;
  vector<Scatter> scat;
  vector<Tri> tris;
  float Hs(int x, int z) const;
  int add(Tree t);
  Tree finish(vector<Leaf> &L, vector<TBranch> &B, int spr, float sway, int keep, Random &R, bool snow);
  struct Node {
    V lo, hi;
    int a, b, right;
  };
  vector<Node> bvh;
  vector<int> order;
  void build_bvh();
  bool meshOcc(V o, V d, float tm, bool frontOnly = false) const;
  bool terrOcc(V o, V d, float tm);
  float treeTrans(V o, V d);
};

float edge_fade(float x, float z);                                         // 0 at the border of the map, 1 from 26 m inwards
float segment(float px, float pz, float ax, float az, float bx, float bz); // distance from a point to a line
V natural_ground(const Spot &s, V base);                                   // rock on slopes, sand at the shore, mud under water

struct RawPack { // anything a scene without a look reads by itself; one per run of the baker
  RawPack();
  void add(const char *blob, const void *p, size_t bytes, uint32_t w = 0, uint32_t h = 0);
  template <class A> void add(const char *blob, const vector<A> &v, uint32_t w = 0, uint32_t h = 0) {
    add(blob, v.data(), v.size() * sizeof(A), w, h);
  }
  bool write(const char *dir, const char *name);

private:
  vector<RawBlob> blobs;
};

void ppm(const std::string &file, int w, int h, const vector<V> &pixels); // preview picture

struct Pack {
  const char *name;
  std::function<bool(const char *name, const char *dir)> bake;
};
bool bake_scene(const char *json, const char *name, const char *dir); // a landscape described by a scene.json; docs/scene-format.md
// Parts of it for the editor. They throw std::runtime_error with the line of a mistake.
void scene_play(const char *json, Play &play);               // look, camera and effects
void scene_heights(const char *json, float *heights, int n); // n x n heights
// Runs the packs given here and every scenes/*.json of the project.
int bake_main(int argc, char **argv, std::initializer_list<Pack> packs);

} // namespace cinema::bake
