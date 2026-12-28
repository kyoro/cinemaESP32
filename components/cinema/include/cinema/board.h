// Boards. A new board with the same two chips needs nothing but its pins; see docs/porting.md for other panels.
#pragma once
#include "cinema.h"

namespace cinema {

struct Board {
  int mosi, miso, sclk, cs, dc, backlight; // ILI9341 on SPI. miso is needed for tear-free output: the scan position is read back
  int touchSda, touchScl, touchRst;        // FT6336U on I2C; touchSda = -1: no touch
  int lcdMHz;                              // 40 is the tested maximum: at 80 the panel drops whole pixels
};
constexpr Board FREENOVE_FNK0104B = {11, 13, 12, 10, 46, 45, 16, 15, 18, 40};

void run(const Board &board, ShowList shows); // never returns, unless the assets are missing

} // namespace cinema
