# scene.json

One file is one landscape. Put it into `scenes/` of a project and run `cinema.py bake`. The [editor](editor.md) writes the same format. Every field is optional. ([日本語](ja/scene-format.md))

This file is only the source. The baker turns it into a binary pack that the board reads straight from flash, so nothing in it costs time on the board.

```jsonc
{
  "cinema": 1,
  "title": "暁", "subtitle": "あかつき",
  "look": {"preset": "dawn"},
  "terrain": {"features": [{"kind": "lake", "x": 128, "z": 128, "rx": 80, "rz": 70, "h": 7}]},
  "trees": {"sakura": {"kind": "cherry"}},
  "plants": [{"trees": ["sakura"], "density": 0.5}],
  "items": [{"model": "torii", "x": 128, "z": 90, "scale": 1.5}],
  "camera": {"kind": "glide", "at": [128, 4, 50], "yaw": 0},
  "effects": [{"kind": "petals"}]
}
```

`//` comments and trailing commas are allowed. Misspelled fields give a warning, impossible values an error with the line number.

**Units.** The map is 256 × 256 m: `x` to the right, `z` ahead, `y` up, water at `y` = 0. It repeats beyond its border, so keep the camera between 24 and 232. Angles are in degrees; 0 looks along +z, 90 along +x. Colours are `"#rrggbb"` or `[r, g, b]` from 0 to 1; those of a look may exceed 1.

## Whole scene

| Field | Default | |
|---|---|---|
| `title`, `subtitle` | | shown for a few seconds. CJK runs downwards, Latin along the edge |
| `seconds` | 48 | how long it is shown |
| `wipe` | fog colour | colour that the previous scene dissolves into |
| `seed` | 5 | another land with the same settings |
| `optimize` | true | drop and merge triangles that nobody sees. Turn off only to compare |
| `lampGlow` | 0.01 | how far shining parts light their surroundings |

## `look`: light and air

`preset`: `dawn`, `day` (default), `golden`, `moonlight`, `snowlight`. Any of these replaces the value of the preset:

| Field | |
|---|---|
| `sunAz`, `sunEl` | direction and height of the sun or moon |
| `sun`, `amb` | light and shade colour, baked into the land |
| `sky` | four colours: horizon, low, middle, top |
| `fog`, `fogK` | colour and density of haze |
| `mist`, `mistTop`, `mistK` | ground mist: amount 0..1, height in metres, density |
| `deep`, `wave`, `clarity` | water: colour, slope of the waves (0.01 calm, 0.05 rough), clearness |
| `disc`, `discSize`, `discGain`, `moon` | the disc: colour, radius in pixels, brightness; `true` for a moon |
| `glow`, `glowK`, `glowAmp`, `rays` | halo and light shafts |
| `cloudAmt`, `cloudSpeed`, `cloudLit`, `cloudDark`, `shadow` | clouds, and their shadows on the ground (0..256) |
| `stars`, `bloom`, `grade`, `detail` | stars 0..1, glow of bright pixels, tint of the picture, ground texture |
| `mirror` | `false`: no reflections. Faster in scenes without open water |

## `terrain`

`base` 1.6 height, `rough` 2.2 bumps of about 30 m, `fine` 0.4 small bumps, `border` height at the edge of the map (all in metres), and `features`, applied in order:

| `kind` | `h` default | |
|---|---|---|
| `hill` | 12 | added to the ground |
| `island` | 4 | top height; stands out of water |
| `lake` | 7 | depth |
| `flat` | 3 | levels the ground to this height, for buildings |
| `mountains` | 42 | rises **outside** the ellipse: a ring around the scene |
| `river` | | from `x`, `z` to `x2`, `z2`; `r` is half the width |

All have `x`, `z`, a radius `r` or `rx` and `rz` (20), `rough` (0.3, how ragged the outline is); `flat` and `mountains` also `edge` (1, width of the slope as a part of the radius).

## `ground`, `far`

- `ground`: `style` `grass`, `autumn`, `sand` or `snow`; colours `a` and `b`; `litter` colour and `litterAmount` 0..1 of fallen leaves. Rock on slopes and sand at the shore come by themselves.
- `far`, the mountains beyond the map: `style` `hills`, `volcano` or `none`; `height` (1100 m), `snow` 0..1, colours `a`, `b`, `haze` (48), and `volcanoAt` (direction, 8), `volcanoDistance` (15 km).

## `trees`, `plants`, `grass`

`trees` names the kinds, at most 32. With 7 or fewer, distant trees are sharper.

```json
"trees": {"red": {"kind": "maple", "seed": 3, "colors": ["#c8281a", "#ff9a3a"], "height": 7}}
```

`kind`: `cherry` `maple` `broad` `willow` `bush` `bare` `pine` `cedar`. Also `leaves` (number of clusters, 60..3000), `snow` (true: snow on top), `width` (cedar).

`plants` spreads them: `trees` (names, repeat one to get more of it), `density` 0..1 (0.5), `gap` metres between trees (5), `scale` [0.8, 1.2], `height` [0.3, 1000]: only where the ground is in this range, `tries` (3000), `area` {`x`, `z`, `r` or `rx` and `rz`, `inner` 0..1 for a ring}. The view of the camera is kept free.

`grass` near the camera: `count` (2400, at most 4000), `density`, `size`, `light` (1.35), `tint`.

## `items`

`{"model": name}` or `{"tree": name}` with `x`, `z`, `y` (above the ground or the water), `yaw`, `scale`; `tint` for trees.

Ready models: `torii` `pagoda` `stone_lantern` `farmhouse` `arched_bridge` `boat` `lantern_boat` `floating_lantern`.

With `move` a model is alive; at most 64: `drift` [x, 0, z] metres, `bob` metres, `sway` degrees, `spin` degrees per second, `glow` radius of a warm light, `glowY` its height, `light` its colour.

## `models`

```json
"models": {"hut": {"parts": [
  {"shape": "box", "at": [0, 0, 0], "size": [4, 2.4, 3], "color": "#8a6a4a", "faces": "nswe"},
  {"shape": "gable", "at": [0, 2.4, 0], "size": [5, 1.6, 4], "color": "#4a4038", "side": "#8a6a4a"},
  {"shape": "box", "at": [0, 0.8, -1.52], "size": [0.9, 0.8, 0.05], "color": "#ffc070", "glow": 20, "faces": "s"}
]}}
```

A part stands on `at`, centred. `size` is width, height, depth.

| Field | |
|---|---|
| `shape` | `box`, `cylinder` (`size`: width below, height, width above), `cone`, `sphere`, `gable`, `hip`, `wedge` (roofs), `mesh` |
| `turn` | degrees about y, or [x, y, z] |
| `color`, `glow` | `glow` 20 is a window, 80 a lantern. It lights the ground |
| `sides` | of round shapes: 10. 6 to 8 are enough for posts |
| `faces` | of a box: letters of `n` (back, +z) `s` (front) `w` `e` `t` `b` |
| `div` | 1. More rows of vertices for finer baked shadows. Flat areas are merged again |
| `cap`, `bottom`, `side` | `false`: no lid on a cylinder. `true`: a floor under a roof. Colour of the gable walls |
| `mirror` | `x`, `z` or `xz`: 2 or 4 copies |
| `repeat` | {`n`, `step` [x, y, z], `turn`} |
| `verts`, `tris`, `colors` | of a `mesh`: flat lists of numbers, one colour per triangle. The modeler makes them from `.obj` files |

The seed of good models: few parts, clear outline, colours a little darker than they should look in the sun.

## `camera`

| `kind` | |
|---|---|
| `glide` | hovers around `at` [x, y, z] looking to `yaw`, `tilt`. A drag turns it by up to `turnLimit` (57) |
| `orbit` | circles `at` [x, z] at `radius` (44) and `height` (11), one round in `seconds` (110, negative: the other way), from angle `start` (200) |
| `path` | a closed smooth curve through 3 to 16 `points` [x, y, z, yaw, tilt] in `seconds` (60) |

`tilt` moves the horizon down the picture, in pixels: positive looks up. `sway` {`x`, `y`, `z`, `yaw`, `tilt`} is how far the camera wanders; the periods never line up, so the picture never repeats. The baker warns if the camera touches the ground.

## `effects`

At most 8: `petals`, `maple_leaves`, `snow` (around the camera), `fireflies`, `fish` (rings on the water), `fireworks` (in the area `x`, `z`, `w`, `d`). `amount` 0..2.
