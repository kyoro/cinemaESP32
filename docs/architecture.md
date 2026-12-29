# Architecture

([日本語](ja/architecture.md))

```
components/cinema/   the engine, an ESP-IDF component; no ESP code outside src/esp
  include/cinema/    cinema.h (scenes), kit.h (particles), board.h, looks.h, format.h (data), core.h (internals)
  src/render.cpp     terrain, sky, water, triangles, sprites: one strip at a time
  src/submit.cpp     culling, level of detail, sorting into strips
  src/engine.cpp     shows, streaming, camera, transitions
  src/output.cpp     bloom, tone curve, dither, columns
  src/play.cpp       plays what a scene.json describes
  src/esp/           panel, touch, tasks, USB commands
bake/                the baker, plain C++20, also inside the editor
host/sim.cpp         runs the engine on a computer
tools/cinema.py      the command line
site/                the editor; site/wasm/api.cpp joins engine and baker
```

## Data

`assets.bin` is one flash partition: a directory page, then packs. The whole partition is mapped into memory. A landscape pack is copied to one of two 2800 KB slots in PSRAM, 48 KB per frame while the previous show is running, so there is no loading time.

A pack holds the height map with baked colour (512², five sizes, 4 × 4 tiles of one cache line), a 360° picture of the distant mountains, vertices with baked light, clusters of triangles, trees as clusters of leaves, pictures of far trees, grass, the title, and the `Play` record of a scene.json.

## A frame

1. **Scene** (core 0): camera, animation. **Trees** (core 1): culling and level of detail.
2. **Strips** (both cores): the picture is 40 strips of 8 columns. Each is drawn completely in internal RAM, front to back:
   terrain by marching a ray per column, sky, triangles with 2 × 2 samples per pixel, mirror, water, sprites.
3. **Resolve**: bloom of the previous frame, tone curve, blue noise dither, RGB565.
4. **Output**: DMA to the panel in its native row order, timed by reading back its scan position, so nothing tears.

Only every second column is drawn per frame. The others are rebuilt from the previous frame where it still fits, and interpolated where something moved.

## Decided at baking time

- Light: sun with soft shadows (also through leaves), sky light with ambient occlusion, lamps. The board does not compute light at all.
- Visibility: 40 minutes of the camera's flight are sampled, including the reach of a finger's drag. Triangles hidden by other triangles or by the land, facing away, or smaller than a sample are dropped.
- Merging: vertices are removed while the outline moves by less than 0.6 pixel and the colour by less than 14/255, seen from the nearest camera position.
- Clusters: triangles facing the same way are grouped with a cone, so that whole groups are rejected by one test.
- Order: vertices and triangles follow the vertex cache; leaves are sorted so that a prefix of the list is a coarser tree.

## Speaking to the board

Over USB, one command per line: `G<n>` show n, `S` send the picture, `V` compare the panel's memory, `T x0 y0 x1 y1 s` a finger, `H1` stay with the show (`H0` go on). Answers are `@{…}` lines; one of type `perf` every four seconds and at every change of show. `cinema.py` wraps all of them.
