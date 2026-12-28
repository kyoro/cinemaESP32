# Troubleshooting

([日本語](ja/troubleshooting.md)). Start with `python3 tools/cinema.py -C myproject doctor`.

| Symptom | Cause and remedy |
|---|---|
| `no board found` | Use a USB cable with data lines. Several boards: `ESPPORT=/dev/…`. On Linux your user must be in the group `dialout`. |
| The port is there, but nothing answers | The USB unit of the chip hangs, usually after flashing was interrupted. Unplug it, or hold BOOT, press RESET, release BOOT and flash again. On a Mac this does the same without touching the board: `clang tools/usb_reset.c -framework IOKit -framework CoreFoundation -o build/usb_reset && build/usb_reset` |
| `ESP-IDF not found` | Set `IDF_PATH`. Tested with 5.5. |
| Black screen, `boot` appears | Backlight pin or panel pins; see [porting](porting.md). |
| Boot message complains about assets | `flash` without `--app`, after `bake`. |
| Stripes, wrong pixels | `verify`. If `wrong` is above 0, lower `lcdMHz`. If it is 0, the data is right; look at the wiring of the panel or at your camera's shutter. |
| Everything is slow | `perf` reports `moved` above 0: something of yours took internal RAM, and the renderer's buffers went to PSRAM. Allocate your buffers in PSRAM, make task stacks smaller. |
| Things are missing at the edge when I drag | The baker did not know the camera. Set `L.camera` and `L.yawLimit` to what the firmware uses, and bake again. |
| A model is black or has holes | Its triangles face away: the winding of the imported mesh is inverted. Flip the normals in the modelling program. |
| `too many …` in `check` | A buffer of the engine is full. The board would leave things out. Fewer trees or triangles in this view. |
| No titles | `pip install pillow`, or install `uv`. For other fonts `CINEMA_FONT=/path/to/font.ttf`. |
| The editor shows an old version | Reload with Shift. |
| Strange pictures after changing `format.h` | Bake everything and flash both parts. |
