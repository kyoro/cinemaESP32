# cinemaESP32

**Real-time 3D landscapes on an ESP32-S3.** Terrain, water with reflections, forests, buildings, sky, light and weather at 320 × 240 and 14 to 23 frames per second. Not a video: every frame is computed on the microcontroller.

[日本語](README.ja.md) · **[Open the editor in your browser](https://kyoro.github.io/cinemaESP32/)** · [For AI agents](AGENTS.md)

[![The demo running on the real board](docs/images/demo.webp)](https://kyoro.github.io/cinemaESP32/demo/)

**[▶ Watch the full demo with sound](https://kyoro.github.io/cinemaESP32/demo/)** (56 seconds, filmed on the real board)

![Four seasons, rendered by the same code that runs on the board](docs/images/four_seasons.jpg)

## Try it without hardware

The [editor](https://kyoro.github.io/cinemaESP32/) runs the real renderer as WebAssembly. Drag mountains, plant woods, build models, fly the camera, and see the predicted frame rate of the board while you work.

![The editor](docs/images/editor.jpg)

## Put it on a board

You need a [Freenove FNK0104B](https://github.com/Freenove/Freenove_ESP32_S3_Display) (ESP32-S3, 16 MB flash, 8 MB PSRAM, 2.8" ILI9341, touch), [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) 5.5, Python 3 and clang or g++. Other boards: [porting](docs/porting.md).

```
git clone https://github.com/kyoro/cinemaESP32
cd cinemaESP32
python3 tools/cinema.py new ../myproject
python3 tools/cinema.py -C ../myproject bake
python3 tools/cinema.py -C ../myproject flash
```

This shows a lake with a hut. Save scenes from the editor into `myproject/scenes/`, bake and flash again; only what changed is written. `examples/four_seasons` is the full demo.

## How it is made

```
scene.json ──► baker (your computer or browser) ──► assets.bin ──► engine (ESP32-S3)
 or C++         light, shadows, far trees,            binary,         terrain, water, triangles,
                removal of unseen triangles           read in place   sprites, bloom, dither
```

- **Everything that can be computed before is computed before.** The baker flies the camera's whole path, drops every triangle, tree and tuft that is never seen, merges the rest as long as the picture does not change, and orders the data for the cache.
- **The renderer is written for this chip.** 40 strips on two cores, vector instructions, hot loops in internal RAM, half the columns per frame with a rebuild of the others, and an output that follows the scan line, so nothing tears.
- **The same code runs on the computer.** Pictures, memory checks and frame rate predictions take seconds and need no board. That makes it practical to develop with an AI agent.

## Documentation

| | |
|---|---|
| [Editor and modeler](docs/editor.md) | making scenes with the mouse |
| [scene.json](docs/scene-format.md) | making scenes as text |
| [Scenes in C++](docs/cpp-scenes.md) | reactions, own animation, own renderers |
| [Architecture](docs/architecture.md) | how a frame is made |
| [Performance](docs/performance.md) | what worked, what did not, with numbers |
| [Limits of automation](docs/automation-limits.md) | what a person has to look at |
| [Porting](docs/porting.md), [Troubleshooting](docs/troubleshooting.md) | |

## State

Version 0.1. Tested on one board model. The interfaces may still change.

[MIT](LICENSE). No third-party assets: every texture, tree and building is computed.
