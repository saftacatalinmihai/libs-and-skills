#!/usr/bin/env python3
"""Turns heavy sculpted or AI-generated models (GLB) into light ones for a game, all in one packed file.

  python3 light_models.py pack models.json models.pack [name ...]   shrink what changed, then write the pack
  python3 light_models.py look models.json look.png name            front and side view with a ruler, to place bones

models.json is described in README.md, the file it makes in light_models.h, which also reads it.
Setup: pip install -r requirements.txt"""
import argparse, hashlib, io, json, os, struct, sys, zlib
import numpy as np, trimesh, xatlas
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import distance_transform_edt
from scipy.spatial import cKDTree

LEVELS_MAX, BONES_MAX, MASKS_MAX, NAME_MAX, BONE_NAME_MAX = 4, 64, 3, 31, 15
COLOUR, MASK = 1, 2
MODEL_KEYS = {'source', 'size', 'turn', 'tris', 'tex', 'masks', 'drop', 'bones', 'hidden'}
BONE_KEYS = {'name', 'parent', 'from', 'to', 'radius', 'mirror'}
RULE_KEYS = {'hue', 'sat', 'val', 'strength'}


class Mistake(Exception):
    """Something the person who wrote models.json, or made the model, has to put right."""


def check(ok, text):
    if not ok: raise Mistake(text)


# ---- models.json ----

def numbers(value, count, what):
    check(isinstance(value, list) and len(value) == count and all(isinstance(x, (int, float)) and not isinstance(x, bool) and np.isfinite(x) for x in value), f'{what} must be {count} numbers')
    return [float(x) for x in value]

def number(value, what): return numbers([value], 1, what)[0]

def read_bones(given, where):
    """Names, parents, ends and radii, one entry for each bone; a mirrored one becomes a left (+x) and a right."""
    bones, sides = [], {}
    for b in given:
        check(isinstance(b, dict) and isinstance(b.get('name'), str) and b['name'], f'{where}: every bone needs a name')
        at = f'{where}, bone {b["name"]}'; check(not set(b) - BONE_KEYS, f'{at}: unknown {sorted(set(b) - BONE_KEYS)}')
        check(b['name'] not in sides, f'{at} is there twice'); start, end = numbers(b.get('from'), 3, f'{at}: from'), numbers(b.get('to'), 3, f'{at}: to')
        radius = number(b.get('radius', 0.08), f'{at}: radius'); check(radius > 0, f'{at}: radius must be above 0'); check(np.linalg.norm(np.array(end) - start) > 1e-6, f'{at} has no length')
        parent = b.get('parent'); check(parent is None or parent in sides, f'{at}: its parent {parent} must come before it')
        sides[b['name']] = ('_l', '_r') if b.get('mirror') else ('',)
        for side in sides[b['name']]:
            sign = -1 if side == '_r' else 1; up = -1
            if parent is not None:
                check(side or sides[parent] == ('',), f'{at}: its parent {parent} is mirrored, so it must be too')
                up = [q['name'] for q in bones].index(parent + (side if len(sides[parent]) == 2 else ''))
            name = b['name'] + side; check(name.isascii() and '\x00' not in name and len(name) <= BONE_NAME_MAX, f'{at}: at most {BONE_NAME_MAX} plain letters, with _l or _r')
            check(name not in [q['name'] for q in bones], f'{at}: {name} is there twice')
            bones.append(dict(name=name, parent=up, radius=radius, side=sign if side else 0, start=[start[0] * sign] + start[1:], end=[end[0] * sign] + end[1:]))
    check(len(bones) <= BONES_MAX, f'{where}: at most {BONES_MAX} bones'); return bones

def read_manifest(path):
    try:
        with open(path, encoding='utf-8') as file: top = json.load(file)
    except (OSError, ValueError) as e: raise Mistake(f'{path}: {e}')
    check(isinstance(top, dict) and isinstance(top.get('models'), dict) and top['models'], f'{path}: needs "models"')
    check(not set(top) - {'layer', 'quality', 'models'}, f'{path}: unknown {sorted(set(top) - {"layer", "quality", "models"})}')
    layer, quality = top.get('layer', 1024), top.get('quality', 80); models = {}
    check(layer in (256, 512, 1024, 2048, 4096), 'layer must be 256, 512, 1024, 2048 or 4096'); check(type(quality) is int and 1 <= quality <= 95, 'quality must be 1 to 95')
    for name, k in top['models'].items():
        check(name.isascii() and '\x00' not in name and 0 < len(name) <= NAME_MAX, f'{name}: a name has 1 to {NAME_MAX} plain letters'); check(isinstance(k, dict), f'{name}: must be an object')
        check(not set(k) - MODEL_KEYS, f'{name}: unknown {sorted(set(k) - MODEL_KEYS)}'); check(isinstance(k.get('source'), str), f'{name}: needs a source')
        size = k.get('size'); check(isinstance(size, list) and len(size) == 2 and size[0] in ('x', 'y', 'z') and number(size[1], f'{name}: size') > 0, f'{name}: size must be like ["y", 1.8]')
        tris = k.get('tris', [4000, 800]); check(isinstance(tris, list) and 1 <= len(tris) <= LEVELS_MAX and all(type(t) is int and t >= 4 for t in tris) and all(a > b for a, b in zip(tris, tris[1:])), f'{name}: tris must be 1 to {LEVELS_MAX} whole numbers, the largest first')
        tex = k.get('tex', 512); check(tex in (64, 128, 256, 512, 1024, 2048, 4096) and tex <= layer, f'{name}: tex must be a power of two from 64 to {layer}')
        masks = k.get('masks', []); check(isinstance(masks, list) and len(masks) <= MASKS_MAX, f'{name}: at most {MASKS_MAX} masks'); rules = []
        for m in masks:
            m = [] if m is None else m if isinstance(m, list) else [m]
            for r in m:
                check(isinstance(r, dict) and not set(r) - RULE_KEYS, f'{name}: a mask rule has only {sorted(RULE_KEYS)}')
                for key in ('hue', 'sat', 'val'):
                    if key in r: a, b = numbers(r[key], 2, f'{name}: {key}'); check(a != b, f'{name}: {key} needs two different numbers')
                number(r.get('strength', 1), f'{name}: strength')
            rules.append(m)
        drop = k.get('drop', []); check(isinstance(drop, list) and all(isinstance(d, list) and len(d) == 2 for d in drop), f'{name}: drop must be a list of boxes [[x, y, z], [x, y, z]]')
        check(isinstance(k.get('hidden', False), bool), f'{name}: hidden must be true or false')
        models[name] = dict(source=os.path.join(os.path.dirname(path), k['source']), axis='xyz'.index(size[0]), size=float(size[1]), turn=number(k.get('turn', 0), f'{name}: turn'), tris=tris, tex=tex, masks=rules, hidden=k.get('hidden', False),
                            drop=[[numbers(p, 3, f'{name}: drop') for p in d] for d in drop], bones=read_bones(k.get('bones', []), name))
    return layer, quality, models


# ---- the original ----

def to_linear(c): return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
def to_srgb(c): return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - 0.055)

def load(k):
    """Every mesh of the file as one: corners, triangles, which part each triangle is of, and how each part is coloured.
    It is turned, scaled and stands on y 0 with its middle on the y axis."""
    try: scene = trimesh.load(k['source'], force='scene')
    except Exception as e: raise Mistake(f'{k["source"]}: {e}')
    vs, fs, part, paints, base = [], [], [], [], 0
    for node in scene.graph.nodes_geometry:
        place, name = scene.graph[node]; m = scene.geometry[name]
        if not isinstance(m, trimesh.Trimesh) or not len(m.faces): continue
        v, f = trimesh.transform_points(m.vertices, place), np.asarray(m.faces)
        if np.linalg.det(place[:3, :3]) < 0: f = f[:, ::-1]
        material = getattr(m.visual, 'material', None); picture = getattr(material, 'baseColorTexture', None); uv = getattr(m.visual, 'uv', None); factor = getattr(material, 'baseColorFactor', None)
        if picture is None: picture = getattr(material, 'image', None)
        corner = m.visual.vertex_colors if m.visual.kind == 'vertex' else getattr(m.visual, 'vertex_attributes', {}).get('color')
        corner = None if corner is None else np.asarray(corner, np.float64)[:, :3] / (255.0 if np.asarray(corner).dtype == np.uint8 else 1.0)
        if getattr(material, 'alphaMode', None) in ('MASK', 'BLEND'): print(f'  note: {name} has see-through parts, which become solid')
        if factor is None:
            factor_rgb = np.ones(3)
        else:
            f_arr = np.asarray(factor)
            factor_rgb = np.asarray(f_arr, np.float64)[:3] / (255.0 if np.issubdtype(f_arr.dtype, np.integer) or np.nanmax(f_arr[:3]) > 1.0 else 1.0)
        uv_arr = None if uv is None or picture is None else np.asarray(uv)
        check(uv_arr is None or np.isfinite(uv_arr).all(), f'{k["source"]}: broken texture coordinates')
        paints.append(dict(f=f, uv=uv_arr, picture=None if picture is None or uv is None else np.asarray(picture.convert('RGB')), factor=factor_rgb, corner=corner))
        vs.append(v); fs.append(f + base); part.append(np.full(len(f), len(paints) - 1)); base += len(v)
    check(vs, f'{k["source"]}: no triangles in it'); v, f, part = np.concatenate(vs), np.concatenate(fs), np.concatenate(part); check(np.isfinite(v).all(), f'{k["source"]}: broken coordinates')
    inner = np.concatenate([p['f'] for p in paints])        # the same triangles, counted within their own part
    a = np.radians(k['turn']); c, s = np.cos(a), np.sin(a); v = np.stack([v[:, 0] * c + v[:, 2] * s, v[:, 1], -v[:, 0] * s + v[:, 2] * c], 1)
    used = v[np.unique(f)]; lo, hi = used.min(0), used.max(0); check(hi[k['axis']] > lo[k['axis']], f'{k["source"]}: flat along {"xyz"[k["axis"]]}, so size cannot be set there')
    v = (v - [(lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2]) * k['size'] / (hi[k['axis']] - lo[k['axis']])
    keep = area2(v, f) > 1e-14 * k['size'] ** 2
    for lo, hi in k['drop']:
        at = v[f].mean(1) / k['size']; keep &= ~((at >= np.minimum(lo, hi)) & (at <= np.maximum(lo, hi))).all(1)
    check(keep.any(), f'{k["source"]}: nothing is left of it'); return v, f[keep], part[keep], inner[keep], paints

def cross(v, f): e = v[f]; return np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0])
def area2(v, f): return np.linalg.norm(cross(v, f), axis=1)
def unit(n): return n / (np.linalg.norm(n, axis=-1, keepdims=True) + 1e-20)

def bilinear(picture, uv):
    h, w = picture.shape[:2]; x = np.mod(uv[:, 0], 1) * w - 0.5; y = (1 - np.mod(uv[:, 1], 1)) * h - 0.5; x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int); fx, fy = (x - x0)[:, None], (y - y0)[:, None]
    at = lambda i, j: to_linear(picture[j % h, i % w] / 255.0)
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy

def samples(v, f, part, inner, paints, count):
    """Points all over the surface with their normal and colour (0 to 255)."""
    area = area2(v, f); rng = np.random.default_rng(1); which = np.searchsorted(np.cumsum(area) / area.sum(), rng.random(count)).clip(0, len(f) - 1)
    r = rng.random((count, 2)); over = r.sum(1) > 1; r[over] = 1 - r[over]; w = np.stack([1 - r.sum(1), r[:, 0], r[:, 1]], 1)[:, :, None]; colour = np.empty((count, 3))
    for i, p in enumerate(paints):
        mine = part[which] == i; corners, share = inner[which[mine]], w[mine]; c = np.ones((len(share), 3)) * p['factor']
        if p['uv'] is not None: c *= bilinear(p['picture'], (p['uv'][corners] * share).sum(1))
        if p['corner'] is not None: c *= (p['corner'][corners] * share).sum(1)
        colour[mine] = to_srgb(c.clip(0, 1)) * 255
    return (v[f[which]] * w).sum(1), unit(cross(v, f))[which], colour.astype(np.float32)

def seen(v, f):
    """Returns (show, wrong): which triangles can be seen from outside, and which appear wound inside-out.
    Generated models are full of dark inner walls, and some triangles come inside out."""
    solid = trimesh.Trimesh(v, f, process=False); n = unit(cross(v, f)); size = np.ptp(v[f].reshape(-1, 3), axis=0).max(); rays = unit(np.random.default_rng(5).normal(size=(40, 3)))
    def look_out(tris, share):      # from one place on each of these triangles, on both sides: how many rays get away
        at, out = (v[f[tris]] * np.array(share)[:, None]).sum(1), np.zeros((2, len(tris)), int)
        for d in rays:
            for side, turn in enumerate((n[tris], -n[tris])): out[side] += ~solid.ray.intersects_any(at + turn * size * 0.0006, np.where((turn @ d)[:, None] < 0, -d, d))
        return out
    out = look_out(np.arange(len(f)), (1 / 3, 1 / 3, 1 / 3)); long = np.linalg.norm(np.ptp(v[f], axis=1), axis=1) > 0.03 * size
    for share in ((0.8, 0.1, 0.1), (0.1, 0.8, 0.1), (0.1, 0.1, 0.8)):       # the middle of a long one may be covered while its ends are not
        again = np.flatnonzero((out.max(0) <= 1) & long)
        if len(again): out[:, again] = look_out(again, share)
    wrong = (out[0] <= 1) & (out[1] > 5); return out.max(0) > 1, wrong


# ---- the light shapes ----

def lighter(v, f, count, border):
    if len(f) <= count: return v, f
    try: import pymeshlab
    except ModuleNotFoundError: raise Mistake('pymeshlab is not installed; run: pip install -r requirements.txt')
    ms = pymeshlab.MeshSet(); check(hasattr(ms, 'meshing_decimation_quadric_edge_collapse'), 'pymeshlab could not load its filters; on Linux without a desktop: sudo apt-get install libgl1 libopengl0')
    ms.add_mesh(pymeshlab.Mesh(v, f))
    ms.meshing_decimation_quadric_edge_collapse(targetfacenum=max(4, int(count)), qualitythr=0.4, preserveboundary=border > 1, boundaryweight=border, preservenormal=True, planarquadric=True, planarweight=0.002, optimalplacement=True)
    ms.meshing_remove_unreferenced_vertices(); m = ms.current_mesh(); return m.vertex_matrix(), m.face_matrix()

def shape(v, f, count, share, border, hidden):
    """About `count` triangles that can be seen; `share` is the fraction (0 to 1] of the original's that can."""
    def cut(goal):
        q, tri = lighter(v, f, goal, border)
        if not len(tri): return q, tri
        if not hidden:
            show, wrong = seen(q, tri); tri = np.where(wrong[:, None], tri[:, ::-1], tri)
            if show.any(): tri = tri[show]
        return q, tri[area2(q, tri) > 0]
    goal, best = count / share, None
    for _ in range(4):      # what cannot be seen is only known afterwards, so aim again
        q, tri = cut(goal); miss = abs(len(tri) - count)
        if best is None or miss < best[0]: best = miss, q, tri
        if miss < count * 0.04 or not len(tri) or (goal >= len(f) and len(tri) < count): break
        goal *= count / len(tri)
    _, q, tri = best; check(len(tri), 'nothing is left of the shape; give it more triangles'); m = trimesh.Trimesh(q, tri, process=False); m.remove_unreferenced_vertices(); return np.asarray(m.vertices), np.asarray(m.faces)

def openness(p, n, solid, reach):
    """How much open sky every point sees within `reach`: 0 in a deep corner, 1 in the open."""
    lit, total = np.zeros(len(p)), np.zeros(len(p))
    for d in unit(np.random.default_rng(3).normal(size=(48, 3))):
        slope = n @ d; far = np.full(len(p), np.inf); hit, who, _ = solid.ray.intersects_location(p + n * reach * 0.012, np.where(slope[:, None] < 0, -d, d), multiple_hits=False)
        if len(who): far[who] = np.linalg.norm(hit - p[who], axis=1)
        lit += np.abs(slope) * np.clip(far / reach, 0, 1); total += np.abs(slope)
    return lit / (total + 1e-9)

def unwrap(v, f, side):
    atlas = xatlas.Atlas(); atlas.add_mesh(v.astype(np.float32), f.astype(np.uint32), trimesh.Trimesh(v, f, process=False).vertex_normals.astype(np.float32))
    chart = xatlas.ChartOptions(); chart.max_iterations = 2; chart.normal_deviation_weight = 1.2
    pack = xatlas.PackOptions(); pack.resolution = side; pack.padding = 3 if side > 256 else 2; pack.bilinear = True; pack.create_image = False
    atlas.generate(chart, pack); link, tri, uv = atlas[0]; return v[link], tri.astype(np.int64), np.asarray(uv, np.float64).clip(0, 1)

def rasterize(uv, f, side):
    """For every texel its triangle (-1: none) and its place inside it. Texels just outside an edge count as inside."""
    who = np.full((side, side), -1, np.int32); inside = np.zeros((side, side, 3), np.float32); p = uv * side - 0.5
    for i, (a, b, c) in enumerate(p[f]):
        lo = np.floor(np.minimum(np.minimum(a, b), c) - 1).astype(int).clip(0, side - 1); hi = np.ceil(np.maximum(np.maximum(a, b), c) + 1).astype(int).clip(0, side - 1); d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(d) < 1e-9: continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1)); w1 = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / d; w2 = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / d; w = np.stack([1 - w1 - w2, w1, w2], -1)
        slack = 0.75 * max(abs(c[1] - a[1]) + abs(c[0] - a[0]), abs(b[1] - a[1]) + abs(b[0] - a[0])) / abs(d); ok = (w > -slack).all(-1); core = (w >= 0).all(-1)
        yy, xx = y[ok], x[ok]; free = (who[yy, xx] < 0) | core[ok]; who[yy[free], xx[free]] = i; inside[yy[free], xx[free]] = w[ok][free]
    return who, inside

def borrow_uv(v, f, near_v, near_f, near_uv, size):
    """A lighter level uses the picture of the first one: each of its triangles picks the nearest island there, and its
    corners take the coordinates of the closest point on that island."""
    normal = lambda a, b: np.hstack([a[b].mean(1), unit(cross(a, b)) * size * 0.05])
    island = trimesh.graph.connected_component_labels(trimesh.graph.face_adjacency(near_f), node_count=len(near_f))
    label = np.repeat(island[cKDTree(normal(near_v, near_f)).query(normal(v, f))[1]], 3); corner = v[f].reshape(-1, 3); uv = np.zeros((len(corner), 2))
    for l in np.unique(label):
        mine = np.flatnonzero(label == l); tri = near_f[island == l]; near = cKDTree(near_v[tri].mean(1)).query(corner[mine], k=min(8, len(tri)))[1].reshape(len(mine), -1); best = np.full(len(mine), np.inf)
        for column in near.T:
            t = near_v[tri[column]]; p = trimesh.triangles.closest_point(t, corner[mine]); d = np.linalg.norm(p - corner[mine], axis=1); w = trimesh.triangles.points_to_barycentric(t, p).clip(0, 1)
            s = w.sum(1, keepdims=True); w = np.where(s > 0, w / np.where(s > 0, s, 1.0), 1.0 / 3.0)
            better = d < best; best[better] = d[better]; uv[mine[better]] = (near_uv[tri[column]] * w[:, :, None]).sum(1)[better]
    key = np.hstack([f.reshape(-1, 1), np.round(uv * 4096)]); _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
    return corner[first], back.reshape(-1, 3), uv[first]


# ---- the picture ----

def spread(picture, known):
    """Colours run out over the edges of the islands, so that smaller copies of the picture stay clean."""
    near = distance_transform_edt(~known, return_distances=False, return_indices=True); return picture[near[0], near[1]]

def ramp(x, a, b): return np.clip((x - a) / (b - a), 0, 1)

def mask_of(rules, colour):
    """0 to 1 for every texel: how well it fits the best of the rules."""
    c = colour / 255.0; hi, lo = c.max(-1), c.min(-1); d = hi - lo + 1e-9; best = np.zeros(hi.shape)
    hue = np.where(hi == c[..., 0], ((c[..., 1] - c[..., 2]) / d) % 6, np.where(hi == c[..., 1], (c[..., 2] - c[..., 0]) / d + 2, (c[..., 0] - c[..., 1]) / d + 4)) * 60
    for r in rules:
        fit = np.full(hi.shape, float(r.get('strength', 1)))
        if 'hue' in r:      # round the circle from the first to the second, fading out over 12 degrees more
            a, b = r['hue']; wide = (b - a) % 360 or 360; past = (hue - a) % 360; fit *= np.maximum(np.where(past <= wide, 1, 1 - (past - wide) / 12), 1 - (360 - past) / 12).clip(0, 1)
        if 'sat' in r: fit *= ramp(d / (hi + 1e-9), *r['sat'])
        if 'val' in r: fit *= ramp(hi, *r['val'])
        best = np.maximum(best, fit)
    return best.clip(0, 1)


# ---- bones ----

def weights(v, f, bones, size):
    """The three bones that matter most to each corner: by distance, then softened over the surface so that joints bend
    without a crease. A mirrored bone only moves its own side."""
    q = v / size; w = np.zeros((len(q), len(bones)))
    for i, b in enumerate(bones):
        a, d = np.array(b['start']), np.array(b['end']) - b['start']; t = np.clip((q - a) @ d / (d @ d), 0, 1); w[:, i] = 1 / (0.02 + (np.linalg.norm(q - a - t[:, None] * d, axis=1) / b['radius']) ** 2) ** 3
        if b['side']: w[:, i] *= 1 / (1 + np.exp(np.clip(-b['side'] * q[:, 0] / 0.012, -60, 60)))
    w /= w.sum(1, keepdims=True); _, first, back = np.unique(np.round(q * 4000).astype(np.int64), axis=0, return_index=True, return_inverse=True); back = back.reshape(-1); u = w[first]     # corners split by the picture move as one
    e = np.sort(back[f][:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2), 1); e = np.unique(e[e[:, 0] != e[:, 1]], axis=0); degree = np.bincount(e.ravel(), minlength=len(u))[:, None]
    for _ in range(3):
        s = np.zeros_like(u); np.add.at(s, e[:, 0], u[e[:, 1]]); np.add.at(s, e[:, 1], u[e[:, 0]]); u = np.where(degree > 0, 0.5 * u + 0.5 * s / np.maximum(degree, 1), u)
    w = u[back]; top = np.argsort(-w, 1, kind='stable')[:, :3]; best = np.take_along_axis(w, top, 1); best[best < 0.04 * best[:, :1]] = 0
    if len(bones) < 3: top = np.pad(top, ((0, 0), (0, 3 - len(bones)))); best = np.pad(best, ((0, 0), (0, 3 - len(bones))))
    return top.astype(np.uint8), (best / best.sum(1, keepdims=True)).astype(np.float32)


# ---- one model ----

def shrink(k):
    """Everything the pack needs of one model, as plain arrays."""
    v, f, part, inner, paints = load(k); had = len(f); show = np.ones(len(f), bool)
    if not k['hidden']:
        show, wrong = seen(v, f); f = np.where(wrong[:, None], f[:, ::-1], f); inner = np.where(wrong[:, None], inner[:, ::-1], inner)
        if not show.any(): show[:] = True
    side = k['tex']; p, pn, pc = samples(v, f[show], part[show], inner[show], paints, min(1800000, max(300000, side * side * 3)))
    solid = trimesh.Trimesh(v, f, process=False); solid.merge_vertices(merge_tex=True, merge_norm=True)
    bits = trimesh.graph.connected_components(solid.face_adjacency, nodes=np.arange(len(solid.faces)), min_len=1); reach = lambda b: np.linalg.norm(np.ptp(solid.vertices[solid.faces[b]].reshape(-1, 3), axis=0))
    keep = [b for b in bits if len(b) > 0.0015 * len(solid.faces) or reach(b) > 0.05 * reach(np.arange(len(solid.faces)))]     # crumbs are few triangles and small
    share = show.mean(); solid.update_faces(np.concatenate(keep) if keep else np.arange(len(solid.faces))); solid.remove_unreferenced_vertices(); ov, of = np.asarray(solid.vertices), np.asarray(solid.faces); size = np.linalg.norm(np.ptp(ov, axis=0))
    nv, nf = shape(ov, of, k['tris'][0], share, 2.0, k['hidden']); nv, nf, nuv = unwrap(nv, nf, side)

    who, w = rasterize(nuv, nf, side); known = who >= 0; check(known.any(), 'its picture came out empty; give it a larger tex'); t = nf[who[known]]; at = (nv[t] * w[known][:, :, None]).sum(1); turn = unit(cross(nv, nf))[who[known]]
    near = cKDTree(np.hstack([p, pn * size * 0.02])).query(np.hstack([at, turn * size * 0.02]), k=3, workers=-1)[1]; full = np.zeros((side, side, 3), np.float32); full[known] = pc[near].mean(1)
    picture = Image.fromarray(spread(full, known).clip(0, 255).astype(np.uint8)).filter(ImageFilter.UnsharpMask(1.0, 60, 2)); data = {'colour': np.asarray(picture)}
    if any(k['masks']):
        c = data['colour'].astype(np.float32); m = [mask_of(k['masks'][i], c) if i < len(k['masks']) else np.zeros((side, side)) for i in range(MASKS_MAX)]; data['mask'] = (np.stack(m, -1) * 255).round().astype(np.uint8)

    whole = cKDTree(ov); on = solid.vertex_normals; counts = []        # normals and shade come from the original, which knows more than the light shape
    for i, count in enumerate(k['tris']):
        q, tri, uv = (nv, nf, nuv) if i == 0 else borrow_uv(*shape(ov, of, count, share, 0.4, k['hidden']), nv, nf, nuv, size)
        base = trimesh.Trimesh(q, tri, process=False).vertex_normals; n = on[whole.query(q, k=min(6, len(ov)))[1].reshape(len(q), -1)]; n = unit((n * ((n * base[:, None]).sum(2) > 0.3)[:, :, None]).sum(1) + base * 0.5)
        check(len(q) < 65536, f'level {i} has {len(q)} corners; at most 65535 fit'); counts.append(len(tri))
        for key, value in dict(v=q.astype(np.float32), f=tri.astype(np.uint32), n=n.astype(np.float32), uv=uv.astype(np.float32), open=openness(q, n, solid, size * 0.16).astype(np.float32)).items(): data[f'{key}{i}'] = value
        if k['bones']: data[f'bone{i}'], data[f'weight{i}'] = weights(q, tri, k['bones'], k['size'])
    print(f'  {had} triangles became {", ".join(map(str, counts))}; {" x ".join(f"{x:.2f}" for x in np.ptp(ov, axis=0))}', flush=True); return data

def shrunk(name, k, work):
    """The model as it was made last time, unless its file, its settings or this tool changed since."""
    key = hashlib.sha256(json.dumps({a: b for a, b in k.items() if a != 'source'}, sort_keys=True).encode())
    for path in (k['source'], os.path.abspath(__file__)):
        try:
            with open(path, 'rb') as file: key.update(hashlib.sha256(file.read()).digest())
        except OSError as e: raise Mistake(str(e))
    path = os.path.join(work, f'{hashlib.sha256(name.encode()).hexdigest()[:16]}.npz'); key = key.hexdigest()
    if os.path.exists(path):
        try:
            with np.load(path) as old:
                if str(old['key']) == key: print(f'{name}: as before'); return {a: old[a] for a in old.files}
        except Exception: pass      # half written or damaged: make it again
    print(name, flush=True); data = shrink(k); part = path + '.part'
    try:
        os.makedirs(work, exist_ok=True)
        with open(part, 'wb') as file: np.savez(file, key=key, **data)
        os.replace(part, path)
    except OSError as e:
        if os.path.exists(part): os.unlink(part)
        raise Mistake(f'{path}: {e}')
    return data


# ---- the pack ----

def places(models, layer):
    """Returns (spots, layers, mask_layers), where spots maps each name to (layer, x, y).
    Models with masks are packed first along a Z-curve, then unmasked models, so a gap can appear at the boundary."""
    at, spots = 0, {}
    for masked in (True, False):
        for name in sorted((n for n in models if any(models[n]['masks']) == masked), key=lambda n: -models[n]['tex']):
            step = (models[name]['tex'] // 64) ** 2; at = (at + step - 1) // step * step; cell = at % (layer // 64) ** 2
            spots[name] = (at // (layer // 64) ** 2, *(sum((cell >> (2 * b + odd) & 1) << b for b in range(6)) * 64 for odd in (0, 1))); at += step
        if masked: mask_layers = max((s[0] + 1 for s in spots.values()), default=0)
    return spots, max(s[0] + 1 for s in spots.values()), mask_layers

def jpeg(array, quality): out = io.BytesIO(); Image.fromarray(array).save(out, 'JPEG', quality=quality, optimize=True, subsampling=0 if quality >= 90 else 2); return out.getvalue()

def level_bytes(d, i, lo, span, spot, side, layer):
    """Differences between neighbours, low bytes and high bytes apart: that is what zlib packs best."""
    split = lambda a: (lambda x: (x & 255).astype(np.uint8).T.tobytes() + (x >> 8).astype(np.uint8).T.tobytes())(np.diff(a.astype(np.int64), axis=0, prepend=0).astype(np.uint16))
    f = d[f'f{i}'].reshape(-1); _, first = np.unique(f, return_index=True); pick = f[np.sort(first)]; new = np.zeros(len(d[f'v{i}']), np.int64); new[pick] = np.arange(len(pick)); f = new[f]     # corners in the order of use
    v = np.round((d[f'v{i}'][pick] - lo) / span * 4095).clip(0, 4095) * 16; uv = np.round((np.array(spot[1:]) + d[f'uv{i}'][pick] * side) / layer * 65535).clip(0, 65535)
    raw = split(v) + split(uv) + (np.round(d[f'n{i}'][pick] * 63) * 2).astype(np.int8).T.tobytes() + (np.round(d[f'open{i}'][pick] * 31) * 4).clip(0, 127).astype(np.uint8).tobytes() + split(f.reshape(-1, 1))
    if f'bone{i}' in d: w = np.round(d[f'weight{i}'][pick] * 15) * 17; w[:, 0] += 255 - w.sum(1); raw += d[f'bone{i}'][pick].T.tobytes() + w.astype(np.uint8).T.tobytes()
    return raw, len(pick), len(f)

def write_pack(target, models, data, layer, quality):
    spots, layers, mask_layers = places(models, layer); body, pictures, table = bytearray(), [], b''
    check(len(models) <= 65535 and layers + mask_layers <= 65535, 'too many models or picture layers for pack format')
    head = 24 + 16 * (layers + mask_layers) + 160 * len(models)
    def add(x): at = head + len(body); body.extend(x + b'\0' * (-len(x) % 4)); return at, len(x)
    sheets = np.zeros((layers, layer, layer, 3), np.uint8); masks = np.zeros((mask_layers, layer, layer, 3), np.uint8)
    for name, (l, x, y) in spots.items():
        side = models[name]['tex']; sheets[l, y:y + side, x:x + side] = data[name]['colour']
        if 'mask' in data[name]: masks[l, y:y + side, x:x + side] = data[name]['mask']
    for l in range(layers): pictures.append((COLOUR, l, *add(jpeg(sheets[l], quality))))
    for l in range(mask_layers): pictures.append((MASK, l, *add(jpeg(np.asarray(Image.fromarray(masks[l]).resize((layer // 2, layer // 2), Image.BOX)), max(quality, 90)))))
    shapes = 0
    try:
        for name, k in models.items():
            d = data[name]; count = len(k['tris']); every = np.concatenate([d[f'v{i}'] for i in range(count)]); lo, span = every.min(0), np.maximum(np.ptp(every, axis=0), 1e-6); levels = b''
            check(np.abs(lo).max() < 1e9 and span.max() < 1e9, f'{name}: coordinates exceed pack format limits')
            bones = b''.join(struct.pack('<16si6f', b['name'].encode(), b['parent'], *(np.array(b['start'] + b['end']) * k['size'])) for b in k['bones']); bones_at = add(bones)[0] if bones else 0
            for i in range(count):
                raw, verts, indices = level_bytes(d, i, lo, span, spots[name], k['tex'], layer)
                check(indices <= 0x3fffffff, f'{name}: level {i} has too many indices')
                at, size = add(zlib.compress(raw, 9)); shapes += size; levels += struct.pack('<5I', at, size, len(raw), verts, indices)
            table += struct.pack('<32s4I6f', name.encode(), spots[name][0], count, len(k['bones']), bones_at, *lo, *span) + levels.ljust(20 * LEVELS_MAX, b'\0') + struct.pack('<2I', int('mask' in d), 0)
        check(head + len(body) <= 0xffffffff, 'pack exceeds 4 GiB format limit')
        out = struct.pack('<4s5I', b'LMP1', head + len(body), layer, len(pictures), len(models), 0) + b''.join(struct.pack('<4I', *p) for p in pictures) + table; assert len(out) == head
    except struct.error as e: raise Mistake(f'{target}: {e}')
    part = target + '.part'
    try:
        with open(part, 'wb') as file: file.write(out + body)
        os.replace(part, target)
    except OSError as e:
        if os.path.exists(part): os.unlink(part)
        raise Mistake(f'{target}: {e}')
    print(f'{target}: {len(models)} models, {(head + len(body)) / 1024:.0f} KB: shapes {shapes / 1024:.0f} KB, pictures {sum(p[3] for p in pictures) / 1024:.0f} KB in {layers} + {mask_layers} layers')


# ---- looking ----

def look(k, target, side=900):
    """Front and side view with a ruler in shares of the size, which is what bones and boxes to drop are given in."""
    v, f, part, inner, paints = load(k); p, n, c = samples(v, f, part, inner, paints, 1500000); p = p / k['size']; lo, hi = p.min(0), p.max(0); scale = (side - 80) / max(hi - lo); sheet = Image.new('RGB', (side * 2, side), (24, 26, 30))
    for view, (across, depth, flip, title) in enumerate(((0, 2, 1, 'front: x across, y up'), (2, 0, -1, 'side: z across, y up'))):
        mid = (lo[across] + hi[across]) / 2; left = side * view
        spot = lambda a, y: (left + side / 2 + (a - mid) * scale, side - 40 - (y - lo[1]) * scale)      # +x is on the right although it is the model's left: the ruler reads like a graph
        order = np.argsort(p[:, depth] * flip, kind='stable'); x, y = spot(p[order, across], p[order, 1]); half = np.full((side // 2, side // 2, 3), (24, 26, 30), np.uint8)       # half as large, so that the points close up
        half[(y / 2).astype(int).clip(0, side // 2 - 1), ((x - left) / 2).astype(int).clip(0, side // 2 - 1)] = 255 * (c[order] / 255 * (0.55 + 0.45 * np.abs(n[order, depth]))[:, None]) ** 0.75
        sheet.paste(Image.fromarray(half).filter(ImageFilter.MedianFilter(3)).resize((side // 2 * 2, side // 2 * 2), Image.BICUBIC), (left, 0)); draw = ImageDraw.Draw(sheet, 'RGBA')
        for i in range(int(np.ceil(lo[across] * 10)), int(np.floor(hi[across] * 10)) + 1): a = spot(i / 10, 0)[0]; draw.line((a, 24, a, side - 24), (255, 255, 255, 90 if i % 5 == 0 else 34)); draw.text((a + 2, side - 20), f'{i / 10:g}', (220, 220, 220))
        for i in range(0, int(np.floor(hi[1] * 10 + 0.01)) + 1): b = spot(0, i / 10)[1]; draw.line((left + 24, b, left + side - 8, b), (255, 255, 255, 90 if i % 5 == 0 else 34)); draw.text((left + 4, b - 6), f'{i / 10:g}', (220, 220, 220))
        for b in k['bones']:
            a, e = spot(b['start'][across], b['start'][1]), spot(b['end'][across], b['end'][1]); ink = {0: (255, 214, 64), 1: (64, 220, 255), -1: (255, 110, 170)}[b['side']]; draw.line((*a, *e), ink, 3); draw.ellipse((a[0] - 5, a[1] - 5, a[0] + 5, a[1] + 5), ink)
            if b['side'] >= 0: draw.text(((a[0] + e[0]) / 2 + 6, (a[1] + e[1]) / 2 - 6), b['name'], ink, stroke_width=2, stroke_fill=(0, 0, 0))
        draw.text((left + 40, 6), title, (255, 255, 255))
    try: sheet.save(target)
    except OSError as e: raise Mistake(f'{target}: {e}')
    print(target)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); sub = a.add_subparsers(dest='what', required=True)
    p = sub.add_parser('pack', help='shrink what changed and write the pack'); p.add_argument('manifest'); p.add_argument('pack'); p.add_argument('names', nargs='*', help='only these models'); p.add_argument('--work', help='where shrunk models are kept between runs (PACK.work)')
    p = sub.add_parser('look', help='draw one model with a ruler and its bones'); p.add_argument('manifest'); p.add_argument('picture'); p.add_argument('name'); a = a.parse_args()
    try:
        layer, quality, models = read_manifest(a.manifest); names = a.names if a.what == 'pack' else [a.name]
        for name in names: check(name in models, f'{name} is not in {a.manifest}')
        if a.what == 'look': look(models[a.name], a.picture); return
        models = {n: models[n] for n in (names or models)}; data = {}
        for name, k in models.items():
            try: data[name] = shrunk(name, k, a.work or a.pack + '.work')
            except Mistake as e: raise Mistake(f'{name}: {e}')
        write_pack(a.pack, models, data, layer, quality)
    except Mistake as e: sys.exit(f'light_models: {e}')

if __name__ == '__main__': main()
