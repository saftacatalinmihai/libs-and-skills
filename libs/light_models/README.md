# Light Models (shrinker + single-header C reader)

Turns heavy sculpted or AI-generated models (GLB) into light game models, all in
one packed file, and reads that file from C.

- `light_models.py` runs on your machine while you build the game. It cuts each
  model down to up to four levels of detail, throws away the walls nobody can see,
  bakes the picture onto a new unwrapping, keeps the shading of the original, and
  attaches bones you describe in a few lines.
- `light_models.h` is all the game needs: strict C89 and C++, **only the C standard
  library**, no allocation, and every read checked.

![A model of 27,188 triangles as 4,497, 907 and 200](media/levels.jpg)

Six generated models (70,959 triangles, 9.5 MB of GLB) become a pack of 513 KB,
each with a near and a far level (the one above has a third). A model takes about 5 to 15 seconds, once.

## Shrink

```sh
pip install -r requirements.txt        # Python 3.12 or newer; a Linux server also needs: apt-get install libgl1 libopengl0
python3 light_models.py pack models.json models.pack
```

`models.json`, with paths relative to it:

```json
{
  "models": {
    "bell":  { "source": "bell.glb", "size": ["y", 0.5], "tris": [1200, 200], "tex": 256 },
    "robot": {
      "source": "robot.glb", "size": ["y", 1.8], "tris": [4500, 900],
      "masks": [{ "hue": [30, 55], "sat": [0.4, 0.6] }],
      "bones": [
        { "name": "hips",  "from": [0, 0.5, -0.1], "to": [0, 0.6, -0.1], "radius": 0.16 },
        { "name": "thigh", "parent": "hips", "from": [0.13, 0.47, -0.12], "to": [0.18, 0.29, -0.12], "mirror": true }
      ]
    }
  }
}
```

| Setting | Meaning | Default |
| :--- | :--- | :--- |
| `source`, `size` | the GLB, and how long it is along an axis, in your units. It then stands on y 0, centred on x and z | needed |
| `tris` | triangles of each level, finest first, 1 to 4 levels | `[4000, 800]` |
| `tex` | side of its square picture, power of two from `64` to `4096` (and `<= layer`) | `512` |
| `turn` | degrees about y; models should face +z | `0` |
| `masks` | up to three rules that pick colours: what glows, what can be tinted. They become the red, green and blue of a mask picture | none |
| `bones` | see below | none |
| `drop` | boxes `[[x, y, z], [x, y, z]]` in shares of the size; triangles with their middle inside go | none |
| `hidden` | `true` keeps what cannot be seen from outside, such as rooms | `false` |

At the top level, `layer` (`256`, `512`, `1024`, `2048` or `4096`, default `1024`) is the side of the shared picture layers and `quality` (`1` to `95`, default `80`) is that of the colour JPEGs (mask layers are always half side and quality `>= 90`).

A mask rule has `hue` (degrees, from the first round to the second), `sat` and `val` (0 at the first number, full at
the second; swap them to pick what is grey or dark) and `strength`. A mask can be a list of rules (the best one counts) or `null`.

Shrunk models are kept in `models.pack.work/`, so the next run only does those whose
file or settings changed. Unknown settings and broken files stop with a message.

## Place the bones

Generated models have no skeleton, and guessing one goes wrong on anything that is
not a plain human. So you say where the joints are, and the tool gives you a ruler to
read them off:

```sh
python3 light_models.py look models.json look.png robot
```

![Front and side view with a ruler and the bones drawn in](media/look.jpg)

Numbers are shares of the size, so they survive a change of scale. `mirror` makes a
left (`_l`, +x) and a right (`_r`) bone from one. `radius` says how thick the limb is.
Write a few, look again, correct. A bone turns about its `from` and carries its children.

## Read

```c
#define LIGHT_MODELS_IMPLEMENTATION
#include "light_models.h"

LmPack pack; LmModel robot; LmU32 at;
if (!lm_open(&pack, file, file_size)) return 0;             /* the file stays yours */
at = lm_find(&pack, "robot"); if (at == LM_NONE || !lm_model(&pack, at, &robot)) return 0;

LmVertex *verts = malloc(robot.level[0].verts * sizeof *verts);
LmU16 *indices = malloc(robot.level[0].indices * sizeof *indices);
void *scratch = malloc(robot.level[0].scratch);
lm_level_read(&pack, &robot, 0, verts, indices, scratch, robot.level[0].scratch);
```

- `LmVertex` is 28 bytes and goes into a vertex buffer as it is: position, normal, how open the place is (soft shade
  in corners), texture coordinates, three bones and weights.
- `lm_picture` hands out JPEG bytes, to decode with stb_image, raylib or a browser. All colour layers have the same side, so
  they fit one array texture and a whole street draws without changing textures. Every level of a model shares its picture.
- `lm_bones` and `lm_pose` turn one quaternion per bone into matrices for a shader; `lm_bend` does the shader's part on the processor.

[examples/viewer.c](examples/viewer.c) shows every model of a pack with raylib 5.5: `make models-viewer`, then
`build/light_models_viewer models.pack`.

For AI agents there is a skill that walks through all of this: [skills/light-models](../../skills/light-models/SKILL.md).

## Limits

- Colour only: normal maps, metal and roughness are not kept. See-through parts become solid, and you are told.
- Skins and animations in the GLB are ignored; bones come from `models.json`.
- Seen from outside only, one side of a thin sheet may go. Use `hidden` for interiors.
- Positions have 4,096 steps along each axis and a level at most 65,535 corners, so a landscape does not fit.
- Very low levels merge limbs that touch. Look at them in the viewer.

## Tests

`make test` reads a small pack with ASan and UBSan and then 6,000 damaged copies of it. `make models-test`
needs the Python packages: it shrinks models made on the spot and compares colours, masks, bones and winding as C reads them.
