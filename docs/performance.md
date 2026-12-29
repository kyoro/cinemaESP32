# Performance

What made the engine fast, and what did not. Read this before you optimise: most of the obvious ideas are here already. ([日本語](ja/performance.md))

## Where the time goes

`cinema.py perf --long`, whole scenes of `examples/four_seasons`, one measurement each, cycles in millions per frame summed over both cores (480 M per second):

| Show | fps | lowest (4 s) | terrain | sky, water, mirror | sprites, trees | triangles | geometry |
|---|---:|---:|---:|---:|---:|---:|---:|
| spring | 18.9 | 15.6 | 7.4 | 8.9 | 2.1 | 0.8 | 2.1 |
| koi | 23.5 | 22.5 | 3.2 | 10.4 | 0.0 | 0.0 | 0.0 |
| summer | 16.8 | 15.9 | 6.5 | 8.6 | 2.2 | 2.0 | 4.7 |
| autumn | 16.9 | 14.4 | 6.8 | 3.3 | 5.3 | 3.8 | 5.2 |
| winter | 16.2 | 15.2 | 7.6 | 3.2 | 3.1 | 6.2 | 5.2 |

The table is from v0.1.0, when each landscape was one scene of 48 s. The 15 shots of 4 s that the demo plays now, measured with `soak` in the real order, with the next landscape loading (fps, two to three rounds):

| | shot 0 | shot 1 | shot 2 |
|---|---:|---:|---:|
| spring | 18.7 | 21.1 | 17.6 |
| koi | 21.8 | 23.1 | 22.3 |
| summer | 19.2 | 16.9 | 20.5 |
| autumn | 14.4 | 18.4 | 18.6 |
| winter | 16.1 | 15.6 | 15.8 |

The koi pond has a renderer of its own; its cycles are counted under the same headings.

There is no GPU and no divide instruction. The SPI bus needs 32 ms for a full picture and runs beside the drawing, so it never decides here: **the processor does**. About 30 ms of a frame go to sky, output and overhead whatever the scene is. The rest follows this rule, fitted to measurements in `tools/cost_model.json`:

| Work | Time |
|---|---|
| a triangle set up for a strip | 5.8 µs |
| a step of a terrain ray | 0.7 µs |
| a sample inside a triangle | 0.12 µs |
| a pixel of a sprite | 0.09 µs |
| a pixel of water | 0.03 µs |

A triangle costs as much as 50 of its samples. **Few large triangles are cheap, many small ones are not.** That is why the baker works so hard on removing and merging them.

## What worked

**Do it before.** Light, shadows, far mountains, far trees and visibility are computed by the baker. In the autumn scene the mesh goes from 4858 to 3063 triangles with no difference one could see.

**Half the columns.** Each frame draws every second column. A missing pixel takes the old value, limited to the range of its new neighbours, so moving edges do not turn into combs.

**Internal RAM.** The loops and the 169 KB that they write to are in internal RAM. PSRAM is read in order and in cache lines: height map tiles are 4 × 4 texels = 64 bytes. Nothing per pixel is read from flash.

- `moved` in the boot message is the number of bytes that did not fit. It must be 0.
- `sdkconfig.defaults` moves everything it can out of internal RAM, such as drivers and heap functions.

**Two cores without waiting.** Strips are jobs that either core takes. Geometry is done by two producers, one per core.

**The instruction set.** 128-bit PIE instructions for filling, resolving and sprites (`simd.h`). Reciprocals start from the chip's `recip0.s` with two Newton steps; the compiler would call a routine.

**Registers.** The Xtensa window has 16. Packing red and blue into one word and filling 2 × 2 blocks kept the inner loop of triangles free of memory. Winter went from 7.1 to 5.7 M cycles for triangles, and from 14.6 to 15.7 fps.

**Small stack frames.** Load and store reach 1 KB from the stack pointer. A larger frame turns each spill into three instructions, so every stage is a function of its own that must not be inlined.

**Rejecting groups.** Triangles that face the same way share a cone. One test drops the back half of a building.

**Leaves in order.** The list of leaves is sorted so that the first quarter already looks like the tree. Level of detail is just a smaller count. Beyond that, a tree is one picture.

## What did not work

| Idea | Result |
|---|---|
| Skipping hidden terrain steps with a table of maximum heights, in PSRAM or in 4 KB of internal RAM | 5 to 25 % fewer steps, the same or more cycles. Removed. |
| 80 MHz for the panel | Dropped pixels. 40 MHz is the limit of the tested panel. |
| Judging by nine seconds of measurement | Results move by 5 % between runs. |
| Judging by the time on the computer | No relation. Count the work instead. |

## Traps

- PIE loads and stores ignore the low four address bits. An unaligned row gives a wrong picture, not a crash.
- Reading the flash through many small mappings is slower than one mapping of the whole partition, and mappings can run out.
- `float` divisions and `sqrtf` are calls. `double` is far worse and comes in by accident: write `.5f`.
- A frame time is the sum of its parts only on average. The slowest moment decides how it feels. Look at `lowest` and `worst_ms`.

## How to try an idea

```
cinema.py golden save
# change the code
cinema.py golden diff            # must be 0 for a pure optimisation
cinema.py check                  # sanitizers
cinema.py flash --app && cinema.py perf --long    # twice, before and after
cinema.py verify
```

`cinema.py bake --no-optimize` bakes without removal and merging, to compare pictures and triangle counts.

## Fixed limits

6000 mesh triangles and 32 kinds of trees per landscape, 12 000 vertices per frame, 900 sprites per strip, 32 packs of up to 2800 KB each, 64 movers and 8 effects per scene.json. On the computer an overflow stops the check; on the board the surplus is not drawn.
