# Scenes in C++

A scene.json covers still land with moving things. Write C++ when something should react, follow its own rules, or look different. `examples/four_seasons` has all of it. ([日本語](ja/cpp-scenes.md))

## A project

```
main/shows.cpp     cinema_shows(): the list of shows
main/cameras.h     camera functions, used by the firmware and the baker
main/looks.h       light
bake/bake.cpp      one function per pack, ends in bake_main()
scenes/*.json      may be mixed in
titles.json        {"spring": ["春暁", "しゅんぎょう"]}
```

## The baking side

```cpp
#include "../main/cameras.h"
#include "bake.h"
#include "japan.h"
using namespace cinema; using namespace cinema::bake;

static bool lake(const char *name, const char *dir) {
  Land L;
  L.begin(name, MY_LOOK, 5, [](float x, float z) {
    const float d = hypotf(x - 128, z - 128) / 70;
    return mix(1.2f, (d - 1) * 8, edge_fade(x, z)); // metres; water is below 0
  });
  const int pine = L.pine(5, 7, 700);
  torii(L.mesh, V(128, -.2f, 96), 0, 1.5f);
  L.plant(4000, {pine}, .8f, 1.2f, 5, [](float, float, float h) { return h > 1 ? .6f : 0.f; });
  L.camera = [](float t) { Camera c; lake_camera(t, c); return c; };
  L.yawLimit = 1;
  return L.write(dir);
}
int main(int c, char **v) { return bake_main(c, v, {{"lake", lake}}); }
```

**Always set `L.camera`** to the function the firmware uses. The removal of unseen triangles depends on it. If you change the camera, bake again: things it did not see before may be missing.

`bake.h` describes every field. `L.mesh.begin(centre, radius, 1, tag)` with a tag above 0 makes a mesh that the scene moves.

## The board side

```cpp
struct Lake : Scene {
  Drift petals;
  Lake() { look = &MY_LOOK; yawLimit = 1; }
  void enter(const uint8_t *) override { petals.enter(PETALS); }
  void camera(float t, Camera &c) override { lake_camera(t, c); }
  void update(float, float dt) override { if (g_rng.f() < dt * .2f) ripple(120, 90, .5f); }
  void animate(float t, float dt) override {
    petals.draw(t, dt);
    if (const MeshObj *o = find_mesh(1)) mesh(*o, o->cx, .04f * sinf(t), o->cz, .1f * t);
  }
  void tap(float dx, float dz) override { gust(1); }
};
static Lake s_lake;
static const Show SHOWS[] = {{&s_lake, "lake", {200, 180, 190}}, {nullptr, "village", {20, 30, 50}}}; // the second is a scene.json
cinema::ShowList cinema::cinema_shows() { return {SHOWS, 2}; }
```

- `camera()` must be a function of `t` alone and never stand still: sums of slow sines with unrelated periods.
- `animate()` runs beside the drawing of trees and has about 1 ms. `kit.h` has petals, leaves, snow, fireflies and fireworks.
- Do not allocate in `update()` or `animate()`. Allocate in `enter()` with `plat_big()`; memory is not given back, so keep the pointer.
- Everything used per pixel goes to PSRAM or internal RAM, not flash.

## Many short shots

Several shows may share one scene and one pack. `examples/four_seasons` shows 15 shots of 4 s this way, from four landscapes and a pond:

```cpp
//                              scene      pack    wipe             seconds shot cut
static const Show SHOWS[] = {{&s_lake,    "lake",    {200, 180, 190}, 4, 0, .5f},
                             {&s_village, "village", {20, 30, 50},    4, 0, .5f},
                             {&s_lake,    "lake",    {200, 180, 190}, 4, 1, .5f}};
```

- `shot` tells the scene which of its shots runs, `age` how many seconds ago it began. Fly the camera by `age`, not by `t`. The title appears with shot 0 only.
- `cut` above 0 lets the previous picture dissolve straight into the new one, in that many seconds. The new shot already moves underneath.
- `if (cue(1.2f, dt)) gust(1);` does something once, when the shot is 1.2 s old.
- Give each shot **one subject and one movement that leads to it**, and cut while the camera moves. What takes time must have begun before the cut: `works.launch(x, z, 1.3f)` is a rocket that has been flying for 1.3 s.
- After its last second a shot must go on: a finger on the panel keeps it on the screen. Let the camera come to rest and sway.
- `L.camera` must visit **every** shot, or the baker removes what only one of them sees. See `all_shots()` in `examples/four_seasons/main/cameras.h`.
- Change the landscape with every shot if you like. A pack of 2.6 MB comes from flash within the 4 s, a part with each frame.
- `sheet`, `shot`, `check` and `perf` stay with one shot and repeat it. Shots are called `lake`, `lake.1`, `lake.2`. `soak` plays the real order.

## Drawing everything yourself

Leave `look` null and override `render()`. You get a frame buffer of 320 columns × 240 rows, **column by column**, in byte-swapped RGB565. `plat_parallel(n, fn)` runs jobs on both cores. `examples/four_seasons/main/koi.cpp` with `surface.h` is a pond with waves, refraction and caustics at 23 fps. Its data comes from a `RawPack`.
