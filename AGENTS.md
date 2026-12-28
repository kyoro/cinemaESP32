# Instructions for AI agents

You are working on a real-time 3D engine that has about 50 ms per frame on a microcontroller. The rules below were paid for with failed attempts. ([日本語](docs/ja/agents.md))

## The loop

```
python3 tools/cinema.py new ../myproject     # once
python3 tools/cinema.py -C ../myproject bake     # seconds
python3 tools/cinema.py -C ../myproject sheet    # LOOK at build/sheet.png
python3 tools/cinema.py -C ../myproject check    # must end with "ok"
python3 tools/cinema.py -C ../myproject flash
python3 tools/cinema.py -C ../myproject perf     # the only true frame rate
python3 tools/cinema.py -C ../myproject verify   # wrong must be 0
```

Results are lines that start with `@` and hold one JSON object. The exit code is 0 only if everything is fine. `error` lines name the line of the scene.json.

1. Never flash what `check` rejects. It runs the same renderer with memory checking, on your computer.
2. Open the pictures. A number cannot tell you that a pagoda floats above the ground. Use `shot <show> --at 20 --frames 6` for details and compare before and after.
3. Change one thing, bake, look. A whole cycle takes a few seconds.

## Which tool for which job

| Job | Do this |
|---|---|
| A new landscape | Write `scenes/<name>.json`: [docs/scene-format.md](docs/scene-format.md). Copy the nearest one from `site/templates/` and change it. No C++, no firmware build. |
| A new object | A `models` entry made of 5 to 40 parts, or an `.obj` through the [modeler](docs/editor.md). |
| Something that reacts, or a new kind of motion | A `Scene` in C++: [docs/cpp-scenes.md](docs/cpp-scenes.md) |
| A picture that is not a landscape | `render()` with your own renderer: [docs/cpp-scenes.md](docs/cpp-scenes.md#drawing-everything-yourself) and `examples/four_seasons/main/koi.cpp` |
| It is too slow | [docs/performance.md](docs/performance.md): the list of what worked and what did not |
| Another board | [docs/porting.md](docs/porting.md) |

## Making it look good

- Decide on one light and one subject. Put the subject at a third of the picture, 15 to 45 m from the camera, with something near and something far.
- Start from a `look.preset`. Change `sunAz` so that the light comes from the side or from behind the subject. Light from behind the camera is flat.
- Water in front of the subject doubles it for a small price.
- Woods hide the edge of the map. Leave a clearing where the camera is.
- The camera must never stop: `check` fails if more than 30 % of the picture stands still for 40 s, because LCDs keep images.

## Budgets

| | good | limit |
|---|---|---|
| triangles drawn per frame | < 1500 | 6000 per scene after baking |
| lowest predicted frame rate | > 15 | `check` fails below 12 |
| pack | | 2800 KB |
| moving things | < 30 | 64 |
| kinds of trees | ≤ 7 (sharper far trees) | 32 |

If a scene is too slow, in this order: fewer trees within 40 m of the camera, camera farther from the largest building, `faces` without the ones nobody sees, `"mirror": false` if there is no open water.

## Rules for engine code

- `examples/four_seasons` is the reference: `golden save` before you start, `golden diff` after every step. An optimisation that changes pixels is a different change; do it separately and look at it.
- Measure on the board, two runs, whole scenes (`perf --long`). Short runs vary by 5 %. The computer's own time says nothing; the `work` counters of `shot` do.
- Keep internal RAM: `moved` in the boot message must be 0. The renderer needs one block of 169 KB.
- No float division, no `sqrtf`, no `double` in per-pixel or per-triangle code. Use `rcp()` and `rsq()`.
- Keep each stage in a function of its own (`STAGE`, `PRAM`). Stack frames above 1 KB make every spill three instructions.
- PIE vector loads ignore the low 4 address bits without an error. Align to 16 bytes.
- Editing the firmware does not change the assets, and editing a scene.json does not change the firmware. Only `format.h` changes both: rebuild everything.

## What you cannot decide by yourself

Read [docs/automation-limits.md](docs/automation-limits.md) before you report success. In short: `verify` proves what is in the panel's memory, not what a person sees. Say so, and ask a person to look at the board and touch it.

## Style

English in code and docs, with a Japanese copy in `docs/ja`. Comments say why, not what. `clang-format -i` with the file in the repository. Never commit absolute paths, names, e-mail addresses or serial numbers.
