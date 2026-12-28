// A sheet of water seen from above: a 160 x 128 wave equation that refracts whatever you draw beneath it, with caustics, a reflected
// canopy and glints. Use it from a Scene without a look:
//   surface_step();                       two time steps, on one core
//   plat_parallel(NST, under);            your picture of the bed and everything in the water, into surface_under()
//   plat_parallel(NST, over);             for every column: surface_column(), then whatever floats, then overlay_column()
#pragma once
#include "core.h"

namespace cinema {

constexpr int GW = 160, GH = 128;          // cells of 2 x 2 pixels; wraps around
void surface_init(const uint16_t *canopy); // 256 x 256 RGB565, row-major, tileable
void surface_reset();
void surface_begin(float scrollx, float scrolly, float t);         // once per frame: world position of the screen's corner, in pixels
void surface_drop(float wx, float wy, float radius, int strength); // world pixels; strength -2600 .. 2600
int surface_height(int cx, int cy);                                // cell coordinates
void surface_step();
uint16_t *surface_under();                           // SW x SH, column-major, native RGB565, internal SRAM
void surface_column(uint16_t *dst, int x, int core); // writes byte-swapped RGB565

} // namespace cinema
