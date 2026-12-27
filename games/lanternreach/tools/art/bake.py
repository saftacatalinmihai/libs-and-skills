"""Turns sculpted models (GLB with one picture each) into light ones for the game: fewer triangles, a new unwrapping,
the picture baked over from the original, soft shade in every corner, joints and weights where it has to move.

  python3 bake.py SOURCE_DIR OUT_DIR [name ...]      writes name.npz and name.png, name_mask.png, name_shine.png
Needs numpy, pillow, scipy, trimesh, embreex, pymeshlab, xatlas."""
import sys, os, colorsys
import numpy as np, trimesh, pymeshlab, xatlas
from PIL import Image, ImageFilter
from scipy.spatial import cKDTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from models import MODELS
import rigs

def load(path):
    scene = trimesh.load(path, force='scene'); parts = []
    for node in scene.graph.nodes_geometry:
        turn, name = scene.graph[node]; m = scene.geometry[name]; mat = m.visual.material
        picture = getattr(mat, 'baseColorTexture', None) or getattr(mat, 'image', None)
        parts.append((trimesh.transform_points(m.vertices, turn), np.asarray(m.faces), np.asarray(m.visual.uv), np.asarray(picture.convert('RGB'))))
    assert len(parts) == 1, 'one mesh, one picture'
    return parts[0]

def samples(v, f, uv, picture, count, seed=1):
    """Points all over the surface with their colour and normal."""
    t = v[f]; n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); area = np.linalg.norm(n, axis=1); n /= area[:, None] + 1e-20
    rng = np.random.default_rng(seed); which = np.searchsorted(np.cumsum(area) / area.sum(), rng.random(count)).clip(0, len(f) - 1)
    r = rng.random((count, 2)); flip = r.sum(1) > 1; r[flip] = 1 - r[flip]; w = np.stack([1 - r.sum(1), r[:, 0], r[:, 1]], 1)[:, :, None]
    p = (t[which] * w).sum(1); q = (uv[f][which] * w).sum(1); h, wd = picture.shape[:2]
    x = np.mod(q[:, 0], 1) * wd - 0.5; y = (1 - np.mod(q[:, 1], 1)) * h - 0.5; x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = (x - x0)[:, None]; fy = (y - y0)[:, None]
    at = lambda i, j: picture[np.clip(j, 0, h - 1), np.clip(i, 0, wd - 1)].astype(np.float32)
    c = (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy
    return p, n[which], c

def weld(v, f):
    m = trimesh.Trimesh(v, f, process=False); m.merge_vertices(merge_tex=True, merge_norm=True); return m

def lighter(v, f, count, edges=2.0):
    if len(f) <= count: return v, f
    ms = pymeshlab.MeshSet(); ms.add_mesh(pymeshlab.Mesh(v, f))
    ms.meshing_decimation_quadric_edge_collapse(targetfacenum=int(count), qualitythr=0.4, preserveboundary=edges > 1, boundaryweight=edges, preservenormal=True, planarquadric=True, planarweight=0.002, optimalplacement=True)
    ms.meshing_remove_unreferenced_vertices(); m = ms.current_mesh(); return m.vertex_matrix(), m.face_matrix()

def corner_shade(p, n, solid, reach):
    """How much open sky a point sees within `reach`."""
    rng = np.random.default_rng(3); rays = 48; d = rng.normal(size=(rays, 3)); d /= np.linalg.norm(d, axis=1, keepdims=True)
    lit = np.zeros(len(p)); total = np.zeros(len(p))
    for k in range(rays):
        dirs = np.where((n @ d[k])[:, None] < 0, -d[k], d[k]); cos = np.abs(n @ d[k])
        far = np.full(len(p), np.inf); loc, idx, _ = solid.ray.intersects_location(p + n * reach * 0.012, dirs, multiple_hits=False)
        if len(idx): far[idx] = np.linalg.norm(loc - p[idx], axis=1)
        lit += cos * np.clip(far / reach, 0, 1); total += cos
    return lit / total

def seen(v, f):
    """The triangles that can be seen from anywhere outside; the models are full of dark inner walls."""
    m = trimesh.Trimesh(v, f, process=False); e = v[f]; n = np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-20; c = e.mean(1); size = np.ptp(v, axis=0).max()
    rng = np.random.default_rng(5); d = rng.normal(size=(40, 3)); d /= np.linalg.norm(d, axis=1, keepdims=True); out = np.zeros((2, len(f)), int)
    for side, turn in enumerate((n, -n)):
        for k in d: dirs = np.where((turn @ k)[:, None] < 0, -k, k); out[side] += ~m.ray.intersects_any(c + turn * size * 0.0006, dirs)
    wrong = (out[0] <= 1) & (out[1] > 5); f = np.where(wrong[:, None], f[:, ::-1], f); return f[out.max(0) > 1]     # some come wound inside out

def hsv(c):
    c = c / 255.0; hi = c.max(-1); lo = c.min(-1); d = hi - lo + 1e-9
    h = np.where(hi == c[..., 0], ((c[..., 1] - c[..., 2]) / d) % 6, np.where(hi == c[..., 1], (c[..., 2] - c[..., 0]) / d + 2, (c[..., 0] - c[..., 1]) / d + 4)) * 60
    return h, d / (hi + 1e-9), hi
def ramp(x, a, b): return np.clip((x - a) / (b - a), 0, 1)
def between(h, a, b, soft=12): return ramp(h, a - soft, a) * (1 - ramp(h, b, b + soft))

def glow_of(rule, c):
    h, s, v = hsv(c)
    if rule is None: return np.zeros(h.shape)
    if rule == 'teal': return between(h, 160, 200) * ramp(s, 0.35, 0.6) * ramp(v, 0.55, 0.8)
    if rule == 'crystal': return between(h, 165, 200) * ramp(s, 0.3, 0.5) * ramp(v, 0.5, 0.95) * 0.35
    if rule == 'warm': return between(h, 0, 52) * ramp(s, 0.6, 0.8) * ramp(v, 0.62, 0.85)
    if rule == 'amber': return between(h, 18, 52) * ramp(s, 0.55, 0.75) * ramp(v, 0.72, 0.9)
    if rule == 'gold': return between(h, 34, 58) * ramp(s, 0.5, 0.7) * ramp(v, 0.7, 0.88)
    if rule == 'red': return between(h, 0, 24) * ramp(s, 0.7, 0.85) * ramp(v, 0.6, 0.85)
    if rule == 'blue': return between(h, 185, 215) * ramp(s, 0.4, 0.6) * ramp(v, 0.6, 0.85)
    if rule == 'magenta': return between(h, 275, 325) * ramp(s, 0.4, 0.6) * ramp(v, 0.55, 0.8) * 0.7
    if rule == 'window': return between(h, 32, 58) * ramp(s, 0.62, 0.8) * ramp(v, 0.72, 0.88)
    if rule == 'glass': return between(h, 24, 56) * ramp(s, 0.25, 0.4) * ramp(v, 0.72, 0.88)
    raise ValueError(rule)

def rasterize(uv, f, size):
    """For every texel its triangle and place inside it (-1 where there is none)."""
    who = np.full((size, size), -1, np.int32); inside = np.zeros((size, size, 3), np.float32); p = uv * size - 0.5
    for i, t in enumerate(f):
        a, b, c = p[t]; lo = np.floor(np.minimum(np.minimum(a, b), c) - 1).astype(int).clip(0, size - 1); hi = np.ceil(np.maximum(np.maximum(a, b), c) + 1).astype(int).clip(0, size - 1)
        d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(d) < 1e-9: continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1), np.arange(lo[1], hi[1] + 1)); w1 = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / d; w2 = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / d; w0 = 1 - w1 - w2
        slack = 0.75 * max(abs(c[1] - a[1]) + abs(c[0] - a[0]), abs(b[1] - a[1]) + abs(b[0] - a[0])) / abs(d); ok = (w0 > -slack) & (w1 > -slack) & (w2 > -slack)
        core = (w0 >= 0) & (w1 >= 0) & (w2 >= 0); yy, xx = y[ok], x[ok]; free = (who[yy, xx] < 0) | core[ok]
        who[yy[free], xx[free]] = i; inside[yy[free], xx[free]] = np.stack([w0, w1, w2], -1)[ok][free]
    return who, inside

def spread(picture, known):
    """Colours run out over the edges of the islands, so that smaller copies of the picture stay clean."""
    from scipy.ndimage import distance_transform_edt
    near = distance_transform_edt(~known, return_distances=False, return_indices=True); return picture[near[0], near[1]]

def bake(name, source, out):
    k = MODELS[name]; v, f, uv, picture = load(f'{source}/m_{name}.glb')
    a = np.radians(k.get('turn', 0)); c, s = np.cos(a), np.sin(a); v = np.stack([v[:, 0] * c + v[:, 2] * s, v[:, 1], -v[:, 0] * s + v[:, 2] * c], 1)
    axis = 'xyz'.index(k['size'][0]); lo, hi = v.min(0), v.max(0); scale = k['size'][1] / (hi[axis] - lo[axis]); mid = (lo + hi) / 2; v = (v - [mid[0], lo[1], mid[2]]) * scale
    if name == 'captain': hat = v[:, 1] > 0.892 * k['size'][1]; v[hat] += np.array([0, -0.065, -0.085]) * k['size'][1]      # the hat came out floating before the face
    if name == 'briarback': picture = np.where((picture[..., 2:] > picture[..., 1:2] * 1.3) & (picture[..., 2:] > picture[..., :1] * 1.6), (picture @ np.array([[0.2, 0.3, 0.1], [0.3, 0.5, 0.2], [0.25, 0.36, 0.1]])).astype(np.uint8), picture)  # a blue stone on its shoulder becomes moss
    if 'cut' in k:
        tall = v[:, 1].max(); centre = v[f].mean(1); neck = np.abs(v[:, 1] - k['cut'][0] * tall) < 0.02 * tall; near = neck & (np.abs(v[:, 0]) < k['cut'][1] * tall); mid_z = np.median(v[near, 2])
        gone = (centre[:, 1] > k['cut'][0] * tall) & (np.hypot(centre[:, 0], (centre[:, 2] - mid_z) * 0.8) < k['cut'][1] * tall * (1 + 3.0 * np.clip(centre[:, 1] / tall - k['cut'][0], 0, 1)))
        f = f[~gone]
    shown = seen(v, f); share = len(shown) / len(f); solid = weld(v, f); parts = trimesh.graph.connected_components(solid.face_adjacency, nodes=np.arange(len(solid.faces)), min_len=1)
    keep = np.concatenate([q for q in parts if len(q) > 0.0015 * len(solid.faces) and not ('cut' in k and solid.vertices[solid.faces[q]][..., 1].mean() > (k['cut'][0] + 0.03) * tall and np.abs(solid.vertices[solid.faces[q]][..., 0]).max() < 0.12 * tall)]); solid.update_faces(keep); solid.remove_unreferenced_vertices(); v2, f2 = solid.vertices.copy(), solid.faces.copy()
    p, pn, pc = samples(v, shown, uv, picture, 900000 if k['tex'] < 1024 else 1800000); size_all = np.linalg.norm(v2.max(0) - v2.min(0)); tree = cKDTree(np.hstack([p, pn * size_all * 0.02]))
    whole_v, whole_f = v2, f2
    def shape(count, edges):
        q, tri = lighter(whole_v, whole_f, count / share, edges); tri = seen(q, tri)
        if len(tri) > count * 1.12: q, tri = lighter(whole_v, whole_f, count / share * count / len(tri), edges); tri = seen(q, tri)
        m = trimesh.Trimesh(q, tri, process=False); m.remove_unreferenced_vertices(); return np.asarray(m.vertices), np.asarray(m.faces)
    nv, nf = shape(k['tris'], 2.0); fv, ff = shape(k['far'], 0.4)
    # one unwrapping for the near shape; the far one looks up its colours on it
    atlas = xatlas.Atlas(); m = trimesh.Trimesh(nv, nf, process=False); atlas.add_mesh(nv.astype(np.float32), nf.astype(np.uint32), m.vertex_normals.astype(np.float32))
    chart = xatlas.ChartOptions(); chart.max_iterations = 2; chart.normal_deviation_weight = 1.2; pack = xatlas.PackOptions(); pack.resolution = k['tex']; pack.padding = 3 if k['tex'] > 256 else 2; pack.bilinear = True; pack.create_image = False
    atlas.generate(chart, pack); link, nf, nuv = atlas[0]; nv = nv[link]
    who, w = rasterize(nuv, nf, k['tex']); known = who >= 0; t = nf[who[known]]; b = w[known][:, :, None]; tp = (nv[t] * b).sum(1); e = nv[nf]; fn = np.cross(e[:, 1] - e[:, 0], e[:, 2] - e[:, 0]); fn /= np.linalg.norm(fn, axis=1, keepdims=True) + 1e-20; tn = fn[who[known]]
    _, near = tree.query(np.hstack([tp, tn * size_all * 0.02]), k=3, workers=4); colour = pc[near].mean(1); full = np.zeros((k['tex'], k['tex'], 3), np.float32); full[known] = colour
    full = spread(full, known); body = np.asarray(Image.fromarray(full.clip(0, 255).astype(np.uint8)).filter(ImageFilter.UnsharpMask(1.0, 60, 2))).astype(np.float32)
    # what shines like metal: grey or brassy and bright; what glows: by the rule of the model
    h, sat, val = hsv(body); metal = np.maximum((1 - ramp(sat, 0.10, 0.22)) * ramp(val, 0.25, 0.55), between(h, 34, 52, 6) * ramp(sat, 0.35, 0.5) * ramp(val, 0.35, 0.65)); glow = glow_of(k.get('glow'), body); shine = np.where(glow > 0.06, 128 + 127 * glow, 110 * metal)
    mask = None
    if k.get('tint') == 'cloth':
        cloth = between(h, 205, 245, 14) * ramp(sat, 0.42, 0.62) * ramp(val, 0.06, 0.16); skin = between(h, 4, 34, 8) * ramp(sat, 0.2, 0.32) * (1 - ramp(sat, 0.70, 0.80)) * ramp(val, 0.50, 0.62); where = np.zeros((k['tex'], k['tex'], 3), np.float32); where[known] = tp; where = spread(where, known)
        hands = ramp(np.abs(where[..., 0]), 0.68 * np.abs(nv[:, 0]).max(), 0.76 * np.abs(nv[:, 0]).max()) if k['rig'] else 0; mask = np.stack([cloth, skin * hands, np.zeros_like(cloth)], -1)
    if k.get('tint') == 'head':
        hair = between(h, 5, 40, 8) * (1 - ramp(val, 0.42, 0.56)) * ramp(sat, 0.32, 0.45); grey = 1 - ramp(sat, 0.10, 0.18); mask = np.stack([np.zeros_like(hair), (1 - hair) * (1 - grey) * ramp(val, 0.22, 0.34) * between(h, 0, 45, 10), hair], -1)
        mask = np.stack([np.asarray(Image.fromarray((mask[..., i] * 255).astype(np.uint8)).filter(ImageFilter.MedianFilter(5)).filter(ImageFilter.GaussianBlur(1.0))) / 255.0 for i in range(3)], -1)
    Image.fromarray(body.clip(0, 255).astype(np.uint8)).save(f'{out}/{name}.png'); Image.fromarray(shine.clip(0, 255).astype(np.uint8)).save(f'{out}/{name}_shine.png')
    if mask is not None: Image.fromarray((mask * 255).clip(0, 255).astype(np.uint8)).save(f'{out}/{name}_mask.png')
    # normals and shade come from the original, which knows more than the light shape
    whole = cKDTree(v2); vn = solid.vertex_normals
    def finish(q, tri, coords):
        m = trimesh.Trimesh(q, tri, process=False); base = m.vertex_normals; near = whole.query(q, k=6)[1]; n = vn[near]; agree = (n * base[:, None]).sum(2) > 0.3; n = (n * agree[:, :, None]).sum(1) + base * 0.5; n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
        return dict(v=q.astype(np.float32), f=tri.astype(np.uint32), n=n.astype(np.float32), uv=coords.astype(np.float32), ao=corner_shade(q, n, solid, size_all * 0.16).astype(np.float32))
    near_shape = finish(nv, nf, nuv)
    # the far shape: every corner takes the place on the picture of the nearest point of the near one, triangle by triangle
    fc = fv[ff].mean(1); fe = fv[ff]; ffn = np.cross(fe[:, 1] - fe[:, 0], fe[:, 2] - fe[:, 0]); ffn /= np.linalg.norm(ffn, axis=1, keepdims=True) + 1e-20
    nc = nv[nf].mean(1); pick = cKDTree(np.hstack([nc, fn * size_all * 0.05])).query(np.hstack([fc, ffn * size_all * 0.05]))[1]
    chart_of = trimesh.graph.connected_component_labels(trimesh.Trimesh(nv, nf, process=False).face_adjacency if len(nf) else [], node_count=len(nf)); corner = fv[ff].reshape(-1, 3); fuv = np.zeros((len(corner), 2)); label = np.repeat(chart_of[pick], 3)
    for l in np.unique(label):
        mine = label == l; tri = nf[chart_of == l]; ids = np.unique(tri); d, i = cKDTree(nv[ids]).query(corner[mine], k=min(3, len(ids))); d = d.reshape(len(d), -1); i = i.reshape(len(i), -1); ww = 1 / (d + 1e-6) ** 2; fuv[mine] = (nuv[ids][i] * ww[:, :, None]).sum(1) / ww.sum(1, keepdims=True)
    key = np.hstack([np.repeat(np.arange(len(ff)), 3)[:, None] * 0, ff.reshape(-1, 1), np.round(fuv * 2048)]); _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True); far_shape = finish(corner[first], back.reshape(-1, 3), fuv[first])
    joints = rigs.joints(name, k, v2) if k['rig'] else None; data = {}
    for tag, q in (('near', near_shape), ('far', far_shape)):
        for key, value in q.items(): data[f'{tag}_{key}'] = value
        if joints is not None: data[f'{tag}_bone'], data[f'{tag}_weight'] = rigs.weights(name, k['size'][1], q['v'], q['f'], joints)
    if joints is not None: data['joints'] = joints
    np.savez(f'{out}/{name}.npz', **data); print(name, 'near', len(nf), 'far', len(ff), 'vertices', len(nv), len(far_shape['v']), 'metres', (v2.max(0) - v2.min(0)).round(2), flush=True)

if __name__ == '__main__':
    source, out = sys.argv[1:3]
    for name in sys.argv[3:] or MODELS: bake(name, source, out)
