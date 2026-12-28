"""Puts everything the game draws with into one file, art.pack.

  python3 pack.py BAKED_DIR TILES_DIR art.pack

The file: 'LRA2', the count of entries, then for each 16 letters of name and seven numbers (kind, layer, offset, size,
three more), then the data. Pictures are JPEG, shapes are zlib streams of plain arrays (see art.h)."""
import sys, io, struct, zlib, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from models import MODELS

TILE, CARD, CARD_SHAPE, SKIN, SHINE, MASK, NEAR, FAR = range(1, 9)
TILES = ['grass', 'heath', 'forest', 'cobble', 'cliff', 'salt', 'ash', 'marsh', 'flag', 'block', 'shingle', 'plank', 'plaster', 'bark', 'steel', 'cloth']
CARDS = ['l_autumn', 'l_green', 'l_fir', 'l_grass', 'l_heather', 'l_fern', 'l_meadow', 'l_ivy']

def jpeg(picture, quality):
    out = io.BytesIO(); picture.save(out, 'JPEG', quality=quality, optimize=True, subsampling=0 if quality >= 90 else 2); return out.getvalue()

def seamless(picture):
    """Fades the picture into itself, shifted by half, near its borders."""
    a = np.asarray(picture).astype(np.float32); n = a.shape[0]; b = np.roll(a, (n // 2, n // 2), (0, 1)); x = np.minimum(np.arange(n), np.arange(n)[::-1]) / (n * 0.09); w = np.minimum(x[:, None], x[None, :]).clip(0, 1)[:, :, None]
    w = w * w * (3 - 2 * w); return Image.fromarray((a * w + b * (1 - w)).clip(0, 255).astype(np.uint8))

def edges(a): return max(np.abs(a[0].astype(int) - a[-1]).mean() / (np.abs(np.diff(a.astype(int), axis=0)).mean() + 1e-3), np.abs(a[:, 0].astype(int) - a[:, -1]).mean() / (np.abs(np.diff(a.astype(int), axis=1)).mean() + 1e-3))

def main(baked, tiles, target):
    entries = []; add = lambda name, kind, layer, data, *more: entries.append((name, kind, layer, data, (list(more) + [0, 0, 0])[:3]))
    for i, name in enumerate(TILES):
        picture = Image.open(f'{tiles}/t_{name}.png').convert('RGB').resize((512, 512), Image.LANCZOS)
        if edges(np.asarray(picture)) > 1.8: picture = seamless(picture); print('made seamless:', name)
        add(name, TILE, i, jpeg(picture, 82))
    for i, name in enumerate(CARDS):
        rgba = Image.open(f'{tiles}/{name}.png').convert('RGBA'); a = np.asarray(rgba); solid = a[..., 3] > 128
        from scipy.ndimage import distance_transform_edt
        near = distance_transform_edt(~solid, return_distances=False, return_indices=True); rgb = Image.fromarray(a[..., :3][near[0], near[1]]).resize((512, 512), Image.LANCZOS)
        add(name, CARD, i, jpeg(rgb, 80)); add(name, CARD_SHAPE, i, jpeg(Image.fromarray(a[..., 3]).resize((512, 512), Image.LANCZOS), 70))
    # what can be tinted comes first, so that the masks need few layers
    names = [n for n in MODELS if os.path.exists(f'{baked}/{n}.npz')]; place = {}; layer = 0
    for tinted in (True, False):
        for side in (1024, 512, 256):
            mine = [n for n in names if bool(MODELS[n].get('tint')) == tinted and MODELS[n]['tex'] == side and n not in place]
            if tinted and side == 256: mine += [n for n in names if MODELS[n]['tex'] == 256 and n not in mine][:14]
            per = 1024 // side
            for i, n in enumerate(mine): place[n] = (layer + i // (per * per), i % per * side, i // per % per * side, side)
            layer += (len(mine) + per * per - 1) // (per * per)
            if tinted: masks = layer
    skins = [Image.new('RGB', (1024, 1024)) for _ in range(layer)]; shines = [Image.new('L', (1024, 1024)) for _ in range(layer)]; tints = [Image.new('RGB', (1024, 1024)) for _ in range(masks)]
    for n, (l, x, y, side) in place.items():
        skins[l].paste(Image.open(f'{baked}/{n}.png'), (x, y)); shines[l].paste(Image.open(f'{baked}/{n}_shine.png'), (x, y))
        if os.path.exists(f'{baked}/{n}_mask.png'): tints[l].paste(Image.open(f'{baked}/{n}_mask.png'), (x, y))
    for l in range(layer): add(f'skin{l}', SKIN, l, jpeg(skins[l], 76)); add(f'shine{l}', SHINE, l, jpeg(shines[l].resize((512, 512), Image.BOX), 70))
    for l in range(masks): add(f'mask{l}', MASK, l, jpeg(tints[l].resize((512, 512), Image.BOX), 85))
    for n in names:
        d = np.load(f'{baked}/{n}.npz'); l, x, y, side = place[n]
        for kind, tag in ((NEAR, 'near'), (FAR, 'far')):
            v, f, nn, uv, ao = (d[f'{tag}_{k}'] for k in ('v', 'f', 'n', 'uv', 'ao')); order = f.reshape(-1); _, first = np.unique(order, return_index=True); rank = order[np.sort(first)]; new = np.zeros(len(v), int); new[rank] = np.arange(len(rank)); f = new[f]; pick = rank   # corners in the order of use, which packs and draws better
            lo, span = v.min(0), np.ptp(v, axis=0) + 1e-6; q = (np.round((v[pick] - lo) / span * 4095) * 16).astype(np.uint16); where = np.round((np.array([x, y]) + uv[pick].clip(0, 1) * side) / 1024 * 4095).clip(0, 4095).astype(np.uint16) * 16
            bones = d['joints'] if 'joints' in d else np.zeros((0, 2, 3), np.float32); delta = lambda a: np.diff(a.astype(np.int64), axis=0, prepend=0).astype(np.uint16)
            split = lambda a: (a & 255).astype(np.uint8).T.tobytes() + (a >> 8).astype(np.uint8).T.tobytes()
            data = struct.pack('<4I6f', len(pick), f.size, len(bones), l, *lo, *span) + bones.astype('<f4').tobytes() + split(delta(q)) + split(delta(where)) + (np.round(nn[pick] * 63) * 2).astype(np.int8).T.tobytes() + (np.round(ao[pick] * 31) * 8).clip(0, 255).astype(np.uint8).tobytes() + split(delta(f.reshape(-1, 1)))
            if len(bones): w = np.round(d[f'{tag}_weight'][pick] * 15) * 17; w[:, 0] += 255 - w.sum(1); data += d[f'{tag}_bone'][pick].T.tobytes() + w.astype(np.uint8).T.tobytes()
            add(n, kind, l, zlib.compress(data, 9), len(data), len(pick), f.size)
    out = b'LRA2' + struct.pack('<I', len(entries)); at = len(out) + len(entries) * 44; body = b''; sums = {}
    for name, kind, l, data, more in entries:
        out += name.encode().ljust(16, b'\0') + struct.pack('<7I', kind, l, at + len(body), len(data), *more); body += data + b'\0' * (-len(data) % 4); sums[kind] = sums.get(kind, 0) + len(data)
    open(target, 'wb').write(out + body); print(len(out + body), 'bytes', {k: v // 1024 for k, v in sums.items()}, 'skin layers', layer, 'mask layers', masks)

if __name__ == '__main__': main(*sys.argv[1:4])
