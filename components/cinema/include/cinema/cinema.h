// cinemaESP32: real-time 3D landscapes on an ESP32-S3.
//
// A demo is a list of shows. Each show is a Scene plus the asset pack the baker made for it. The engine draws terrain, water, sky,
// trees, buildings and the light; a scene moves the camera and adds whatever is alive.
#pragma once
#include "format.h"

namespace cinema {

struct Input {
  bool down;
  float x, y;
}; // touch, in pixels
struct Camera {
  float x, y, z, yaw, tilt;
}; // metres; yaw in radians from +z towards +x; tilt moves the horizon down, in pixels

struct Scene {
  const Look *look = nullptr; // null: this scene draws the whole picture itself, in render()
  int shot = 0;               // which of its shots is shown, from Show::shot. Set by the engine before enter()
  float age = 0;              // seconds since this shot began; unlike t it starts again with every shot
  float yawLimit = 0;         // how far a drag may turn the camera, in radians; 0 = all the way round
  virtual ~Scene() {}
  virtual void enter(const uint8_t *pack) {} // the pack is loaded. Raw packs stay in flash: copy what is read per pixel to PSRAM
  virtual void camera(float t, Camera &c) {} // keep it gliding: slow sums of sines with unrelated periods never repeat
  virtual void update(float t, float dt) {}  // once per frame, before any drawing
  virtual void animate(float t, float dt) {} // draw moving things with sprite() and mesh(). Runs on core 0 while core 1 draws trees
  virtual void tap(float dx, float dz) {}    // a tap that hit no water; (dx, dz) is the ground direction under the finger
  virtual void render(float t, float dt, uint16_t *fb, const Input &in) {}        // only without a look
  bool cue(float when, float dt) const { return age >= when && age - dt < when; } // true in one frame: when the shot is that old
};

// Show::scene = nullptr: the pack was made from a scene.json and needs no code.
struct Show {
  Scene *scene;
  const char *pack;
  uint8_t wipe[3];
  float seconds = 48; // from one change of show to the next
  int shot = 0;       // several shows may share a scene and a pack: each is another shot of it. The title appears with shot 0
  float cut = 0;      // above 0: the previous picture dissolves straight into this one, in so many seconds, without the colour
}; // wipe: colour the previous show dissolves into
// n = 0: every scene.json landscape in the assets, in order.
struct ShowList {
  const Show *show;
  int n;
};
ShowList cinema_shows(); // provided by the project; used by the firmware and by the simulator

// ---- running the engine. On supported boards use cinema::run() in board.h instead.
bool engine_init(const uint8_t *assets, ShowList shows);                          // false: no valid assets
void engine_frame(float dt, uint16_t *fb, const uint16_t *prev, const Input &in); // prev: the last frame. Pixels are byte-swapped RGB565
void engine_goto(int show);
void engine_hold(bool on);      // stay with the current show; short shots start again. For measuring and for pictures
ShowList engine_shows();        // what engine_init found
void engine_interlace(bool on); // draw half the columns per frame and rebuild the others; what the device does

// ---- for Scene::animate
// Billboard at a world position. alpha 0..255, size = radius in metres, gain 16 = the plain colour (more glows and feeds the bloom).
enum : int { SPRITE_ADD = 1, SPRITE_NO_MIRROR = 2 };
void sprite(float x, float y, float z, float size, int r, int g, int b, int alpha, int spr, int gain, int flags = 0);
void screen_sprite(float px, float py, float w, float radius, int r, int g, int b, int alpha, int spr, int gain,
                   int flags = 0);                                      // w: 1 = behind everything
const MeshObj *find_mesh(uint32_t tag, const MeshObj *after = nullptr); // meshes the baker marked as movable
void mesh(const MeshObj &o, float x, float y, float z, float yaw);
float ground_height(float x, float z); // below 0 is under water
float view_x();
float view_z(); // where the camera is

// ---- for Scene::update
void ripple(float x, float z, float strength); // rings on the water, at most 6 at a time
int ripple_count();
void gust(float strength); // the wind that bends trees and carries particles; decays by itself
float gust();

// ---- raw packs
const RawBlob *raw_find(const uint8_t *pack, const char *name);
template <class T> const T *raw_data(const uint8_t *pack, const char *name) {
  const RawBlob *b = raw_find(pack, name);
  return b ? (const T *)(pack + b->off) : nullptr;
}

struct Rng { // xorshift
  uint32_t s = 0x12345u;
  uint32_t u() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float f() { return (u() >> 8) * (1.f / 16777216.f); }
  float r(float a, float b) { return a + (b - a) * f(); }
};
extern Rng g_rng;

} // namespace cinema
