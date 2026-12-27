---
name: light-models
description: >-
  Turn heavy sculpted or AI-generated 3D models (GLB from Meshy, Tripo, SAM 3D,
  Hunyuan and the like) into light game models with levels of detail, baked
  pictures, colour masks and bones, packed in one file, and read that file from C
  or C++ with the single-header light_models.h. Use when a GLB has too many
  triangles or is too large for a game, when making LODs, when giving a generated
  model a simple skeleton by placing joints, when making tint or glow masks, or
  when loading, drawing and posing models from a .pack file in raylib, OpenGL or
  WebGL.
---

# Light Models Skill

Two parts, both in [`libs/light_models`](https://github.com/saftacatalinmihai/libs-and-skills/tree/main/libs/light_models):

- **`light_models.py`** runs while the game is built: `models.json` + GLB files in, one `models.pack` out.
- **`light_models.h`** runs in the game: strict C89/C++, libc only, allocates nothing, checks every read.

This skill holds instructions only. If the project has no copy of those files, clone the repository and copy
`light_models.py`, `light_models.h` and `requirements.txt` into it.

## Core Principles

1. **`models.json` is the source of truth.** Change it and pack again. Never edit a pack or the `.pack.work/` cache.
2. **Look at pictures, do not guess.** Joints come from the ruler in `look`, quality from the viewer or the game. A run without errors says nothing about how a model looks.
3. **Everything is in shares of `size`.** Bones, radii and `drop` boxes are fractions of the length given in `size`, not metres. `["y", 1.8]` with a knee at 0.29 puts it at 0.52 m.
4. **The caller owns memory.** The pack bytes must stay in memory as long as the `LmPack` is used; each level says how much room it needs.

## Workflow

### 1. Set up

```sh
pip install -r requirements.txt     # Python 3.12 or newer
sudo apt-get install -y libgl1 libopengl0     # only on a Linux without a desktop
```

### 2. Describe the models

Paths are relative to `models.json`.

```json
{
  "models": {
    "bell":  { "source": "bell.glb", "size": ["y", 0.5], "tris": [1200, 200], "tex": 256 },
    "robot": { "source": "robot.glb", "size": ["y", 1.8], "tris": [4500, 900], "tex": 512 }
  }
}
```

Where to start:

| Model | `tris` | `tex` |
| :--- | :--- | :--- |
| hero, seen close | `[5600, 1100]` | 1024 |
| creature, townsfolk | `[4500, 900]` | 512 |
| prop held or lying about | `[1200, 240]` | 256 |
| house | `[6500, 900]` | 1024 |

The model must face **+z**; set `turn` (degrees about y) if it does not. Use `"hidden": true` for anything the
player goes inside, or its inner walls are thrown away. Every setting is in [the reference](./references/settings-and-api.md).

### 3. Place the bones (only for what has to bend)

1. Draw it without bones: `python3 light_models.py look models.json look.png robot`, then **open `look.png`**.
   The front view gives x and y, the side view z and y. In the front view +x, the model's left, is on the right.
2. Read off the joints and write them down, parents first, `mirror` for limbs:
   ```json
   "bones": [
     { "name": "hips",  "from": [0, 0.50, -0.10], "to": [0, 0.60, -0.10], "radius": 0.16 },
     { "name": "chest", "parent": "hips",  "from": [0, 0.60, -0.10], "to": [0, 0.88, -0.08], "radius": 0.20 },
     { "name": "thigh", "parent": "hips",  "from": [0.13, 0.47, -0.12], "to": [0.18, 0.29, -0.12], "radius": 0.09, "mirror": true },
     { "name": "shin",  "parent": "thigh", "from": [0.18, 0.29, -0.12], "to": [0.21, 0.08, -0.14], "radius": 0.09, "mirror": true }
   ]
   ```
3. Run `look` again. The bones are drawn in: yellow in the middle, blue left, pink right. Each must run **inside** its limb in **both** views. Correct and repeat.
4. `radius` is about half the limb's thickness. If a limb drags its neighbour along, make its radius smaller or the neighbour's larger.

A mirrored bone `thigh` becomes `thigh_l` (+x) and `thigh_r`. Its children must be mirrored too.

### 4. Pack and check

```sh
python3 light_models.py pack models.json models.pack
```

It prints the triangles of each level. Then look at every level, in the game or with `examples/viewer.c`
(raylib 5.5; in the repository `make models-viewer`):

```sh
build/light_models_viewer models.pack                  # window; W shows triangles
build/light_models_viewer models.pack out.png robot    # one picture, for an agent to open; needs a display or xvfb-run
```

Check for holes, limbs grown together in the far levels, and joints that tear when bent. Only changed models are made again.
`pack models.json models.pack robot` writes a pack with **only** `robot` in it: good for a try, wrong for the game.

### 5. Read it in the game

[examples/load_model.c](./examples/load_model.c) is a complete program: open, find, read a level, pose, bend. In short:

```c
#define LIGHT_MODELS_IMPLEMENTATION     /* in exactly one file */
#include "light_models.h"

LmPack pack; LmModel robot; LmU32 at;
if (!lm_open(&pack, file, file_size)) return 0;
at = lm_find(&pack, "robot"); if (at == LM_NONE || !lm_model(&pack, at, &robot)) return 0;
/* room for level[i].verts LmVertex, level[i].indices LmU16 and level[i].scratch bytes, then: */
if (!lm_level_read(&pack, &robot, 0, verts, indices, scratch, robot.level[0].scratch)) return 0;
```

- **Pictures:** go through `lm_picture`, decode the JPEG bytes, and use the one of kind `LM_PICTURE_COLOUR` whose `layer` is `model.layer`.
- **Upload** `LmVertex` as it is (28 bytes): position float3 at 0, normal byte4 normalized at 12, uv ushort2 normalized at 16, bones ubyte4 at 20, weights ubyte4 normalized at 24.
- **Pose:** one quaternion per bone into `lm_pose`; give the matrices to the vertex shader, or use `lm_bend` for a few models on the processor.
- **Distance:** draw `level[0]` near and the last level far. All levels share picture and bones.

## Common Mistakes

| What you see | Why |
| :--- | :--- |
| Picture upside down or scrambled | v 0 is the first row of the picture: do not flip it on loading |
| Bones far outside the model | metres were written instead of shares of `size` |
| Rooms or the inside of a cave missing | needs `"hidden": true` |
| Mask picks too much | narrow `hue`, raise `sat`; check the mask picture |
| `pymeshlab could not load its filters` | install `libgl1 libopengl0` |
| `lm_open` gives 0 | wrong length, cut-off file, or a pack of another format version: pack again |

## When NOT to Use It

- **Shiny or finely bumped surfaces:** only colour is kept, no normal, metal or roughness maps.
- **Models that already have animations you need:** skins and clips in the GLB are ignored.
- **Glass, leaves on cards, hair:** see-through parts become solid.
- **Landscapes:** 4,096 steps along each axis and 65,535 corners for each level.

## Additional References

- [All settings, the C API and gotchas](./references/settings-and-api.md)
- [Complete C89 example](./examples/load_model.c)
