# Limits of automation

What the tools prove, what they only suggest, and what a person has to do. Agents: do not report more than this. ([日本語](ja/automation-limits.md))

| Question | Tool | How far it goes |
|---|---|---|
| Does the renderer read or write outside its memory? | `check` | Proven for the frames it draws, about a dozen moments per scene. Not for every camera position. |
| Is the picture the one I meant? | `sheet`, `shot` | Someone has to look. An agent sees composition, missing or floating parts. It overlooks flicker and small seams. |
| Does it move well? | nothing | Judder, rhythm and shimmer exist only in motion, on the board. |
| How fast is it? | `check`, editor | Prediction. Within about 10 % for the scenes it was fitted to; unusual scenes may be worse. |
| | `perf --long` | Measured. |
| Does the panel receive the right data? | `verify` | Proven for the frames compared. It reads the panel's memory. |
| Does the panel *show* the right data? | nothing | Colours, viewing angle, tearing and flicker of the glass need eyes. A camera is a poor witness: its shutter makes bands that are not there. |
| Does touch work? | `touch` | Tests the software behind the touch chip. Not the chip, not the feel. |
| Will it burn in? | `check` | Looks for parts that stay the same for 40 s. It is a warning sign, not a guarantee over years. |
| Is it stable? | `soak` | For as long as you let it run, at this temperature. |
| Is it beautiful? | nothing | |

## A division of labour that works

1. **Person**: the idea in one or two sentences, perhaps a sketch in the editor.
2. **Agent**: scene.json, models, bake, look, correct; `check` until it is ok.
3. **Person**: opens the file in the [editor](editor.md), moves what feels wrong, saves.
4. **Agent**: `flash`, `perf --long`, `verify`, `soak`; removes what is too slow.
5. **Person**: watches the board for a few minutes, at the place where it will stand, and touches it. Describes in words what is wrong: "the far trees shimmer when the camera turns" is enough.

## Things agents got wrong here

These happened while this library was made.

- Raising the panel clock to 80 MHz. The log looked fine, and the panel dropped pixels. Since then there is `verify`.
- Trusting an average over nine seconds. The next run was 5 % faster without any change.
- Assuming that less work is less time. Skipping a quarter of the terrain steps with an extra table saved nothing, because the table cost a cache miss.
- A person's video of the display showed bands. It was the camera's shutter, and at the same time there was a real fault. Only reading back the panel's memory separated the two.
