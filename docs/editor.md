# Editor and modeler

**<https://kyoro.github.io/cinemaESP32/>** runs in any current desktop browser. Nothing is uploaded: baking and rendering happen on your computer, and your work stays in the browser until you save it. ([日本語](ja/editor.md))

## The way of working

1. **New from…** a template that resembles what you want.
2. **Light & sky**: choose a mood. It decides more about the picture than anything else.
3. **Land**: drag hills, lakes and mountains on the map. Square handles change the size.
4. **Trees** and **Things**: spread woods, place buildings, turn them with the round handle.
5. **Camera**: drag the camera (◎) or the points of its path. The blue line is its whole way.
6. Watch the four meters and the messages under the picture. **show** jumps to the slowest moment.
7. **Save scene** into `scenes/` of your project and run `cinema.py bake`, `check`, `flash`.

After a change you see a draft within about half a second. When you pause, the real light is computed, which takes 5 to 20 seconds. Light, camera and effects change at once.

Work is kept in the browser and survives a reload, but it is one scene in one browser: save files.

## The meters

- **on the board now, slowest moment**: predicted from the work of the frame, about 10 % exact. Only `cinema.py perf` measures.
- **triangles** drawn in this frame, **data**: the size of the pack. The limit is 2800 KB.

## Modeler

Add shapes, drag the handles (**Move**, **Size**, **Turn**), set the colours. Handles snap to 0.1 m, with Alt to 0.01 m. Drag the background to turn the view, right-drag or Shift-drag to move it, wheel to zoom. The figure is 1.7 m tall. **Place in scene** puts the model on the map.

**Import OBJ…** takes an `.obj` with its `.mtl` (choose both, or drop both on the page). Only plain colours are used, no textures. Keep it below about 2000 triangles; in Blender use *Decimate*. Large or tiny models are scaled to 4 m.

What keeps models fast:

- Few sides on round things, and no parts that nobody sees. The baker drops unseen triangles, but parts that are never drawn are better still.
- **mirror** and **repeat** save work for you, not for the board.
- **fineness of light** gives large walls finer shadows. Where the light is even, the triangles are merged again.

## Together with an AI agent

The **JSON** tab holds the whole scene. Copy it to an agent, let it change something, paste the result, **Apply**. Undo brings the old one back. An agent with access to the files edits `scenes/*.json` itself; open the file here to look at it and to correct it by hand. Its instructions are in [AGENTS.md](../AGENTS.md).

## Without installing ESP-IDF

**Put on the board… → Download assets.bin** saves the finished data. The [releases page](https://github.com/kyoro/cinemaESP32/releases) has the player firmware for the Freenove FNK0104B. Both together need only `esptool`. Titles are missing this way, because `cinema.py` draws them.

## Building it yourself

`site/build.sh` needs [emscripten](https://emscripten.org/). Then serve the folder: `python3 -m http.server -d site`. `node site/test/wasm.js` tests the WebAssembly part, `site/test/ui.js` clicks through the page when you run it in the browser's console.
