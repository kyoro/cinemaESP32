# Porting

([日本語](ja/porting.md)). Only the Freenove FNK0104B has been tested. Everything below is derived from the code, not tried.

## What is needed

- **ESP32-S3 with octal PSRAM, 8 MB.** Two packs, pictures and buffers take about 7 MB. The vector code exists only for the S3. An ESP32 or a C3 will not do.
- **16 MB flash** for several scenes. One scene needs about 5 MB: 2 MB for the program area and shared textures, and up to 2.8 MB for the pack. Change `partitions.csv` and `CONFIG_ESPTOOLPY_FLASHSIZE` in your project's `sdkconfig.defaults`.

## Same chips, other pins

```cpp
constexpr cinema::Board MINE = {.mosi = 11, .miso = 13, .sclk = 12, .cs = 10, .dc = 46, .backlight = 45,
                                .touchSda = -1, .touchScl = -1, .touchRst = -1, .lcdMHz = 40};
extern "C" void app_main() { cinema::run(MINE, cinema::cinema_shows()); }
```

Run `cinema.py verify`: it reads the panel's memory back and compares every pixel. If `wrong` is not 0, lower `lcdMHz`. On the tested board 80 MHz looked almost right and dropped whole pixels.

## Another panel or touch chip

Replace `src/esp/ili9341.cpp` or `ft6336.cpp` behind `src/esp/display.h`. The engine delivers columns, which are rows of a portrait panel. If the panel's scan position cannot be read, use its TE pin, or accept tearing.

## Another size

320 × 240 is a compile-time constant (`SW`, `SH` in `format.h`). Other sizes need more than this number: the depth and colour buffers of a strip are fitted into 169 KB of internal RAM, and the time per frame grows with the pixels.

## Your own `main`

The component does not own the program. Call `engine_init()` and `engine_frame()` yourself, implement the four `plat_` functions of `core.h`, and send the picture wherever you like. `host/sim.cpp` does this in 94 lines.
