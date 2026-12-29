"""Shrinks models made on the spot and compares the pack, as C reads it, with what went in.

  python3 light_models_test.py READER            READER is light_models_test.c, built
  python3 light_models_test.py --small small.pack       makes the pack that light_models_test.c is run on"""
import io, json, os, struct, subprocess, sys, tempfile
import numpy as np, trimesh
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.dirname(HERE))
import light_models as lm
from trimesh.visual.material import PBRMaterial
from trimesh.visual import TextureVisuals

BONES = [{'name': 'body', 'from': [0, 0.1, 0], 'to': [0, 0.9, 0], 'radius': 0.15}, {'name': 'arm', 'parent': 'body', 'from': [0.15, 0.6, 0], 'to': [0.6, 0.6, 0], 'mirror': True}, {'name': 'hand', 'parent': 'arm', 'from': [0.6, 0.6, 0], 'to': [0.7, 0.6, 0], 'mirror': True}]

def figure():
    """A ball of 80,000 triangles, red on its +x half and blue on the other, with a hidden ball inside; two green arms."""
    ball = trimesh.creation.icosphere(6); picture = np.zeros((64, 64, 3), np.uint8); picture[:, :32] = (0, 0, 200); picture[:, 32:] = (200, 0, 0)
    ball.visual = TextureVisuals(np.stack([np.where(ball.vertices[:, 0] > 0, 0.75, 0.25), np.full(len(ball.vertices), 0.5)], 1), PBRMaterial(baseColorTexture=Image.fromarray(picture)))
    inner = trimesh.creation.icosphere(4, radius=0.6); inner.visual = TextureVisuals(None, PBRMaterial(baseColorFactor=[255, 255, 255, 255]))
    arm = trimesh.creation.capsule(1.4, 0.2, count=[24, 24]); arm.visual = TextureVisuals(None, PBRMaterial(baseColorFactor=[0, 55, 0, 255])); scene = trimesh.Scene({'ball': ball, 'inner': inner})
    turn = trimesh.transformations.rotation_matrix(np.pi / 2, [0, 1, 0]); right = turn.copy(); right[0, 3] = 0.4; scene.add_geometry(arm, 'arm', transform=right)
    scene.add_geometry(arm, 'arm2', geom_name='arm2', transform=np.diag([-1.0, 1, 1, 1]) @ right); return scene      # a mirrored node turns every triangle inside out

def post():
    """A post through one block that hides the middle of its long triangles; it must stay."""
    post = trimesh.creation.box((0.2, 4, 0.2)); block = trimesh.creation.box((0.5, 1.5, 0.5)); return trimesh.Scene([post, block])

def painted_box():
    box = trimesh.creation.box((1, 2, 1)); box.visual.vertex_colors = np.tile([255, 128, 0, 255], (len(box.vertices), 1)).astype(np.uint8); return trimesh.Scene(box)

def manifest(folder, models, **more):
    path = os.path.join(folder, 'models.json')
    with open(path, 'w') as file: json.dump(dict(models=models, **more), file)
    return path

def run(*args): return subprocess.run([sys.executable, os.path.join(HERE, '..', 'light_models.py'), *args], capture_output=True, text=True)

def fails(folder, text, change, **more):
    k = dict(source='figure.glb', size=['y', 2]); k.update(change); r = run('pack', manifest(folder, {'figure': k}, **more), os.path.join(folder, 'bad.pack'))
    assert r.returncode == 1 and text in r.stderr and 'Traceback' not in r.stderr, (text, r.stderr); assert not os.path.exists(os.path.join(folder, 'bad.pack'))

def pictures(path):
    with open(path, 'rb') as file: data = file.read()
    count, = struct.unpack_from('<I', data, 12)
    return {(kind, layer): np.asarray(Image.open(io.BytesIO(data[at:at + size])).convert('RGB')) for kind, layer, at, size in (struct.unpack_from('<4I', data, 24 + 16 * i) for i in range(count))}

def main(reader):
    with tempfile.TemporaryDirectory() as folder:
        figure().export(os.path.join(folder, 'figure.glb')); painted_box().export(os.path.join(folder, 'box.glb')); post().export(os.path.join(folder, 'post.glb')); pack = os.path.join(folder, 'out.pack')
        models = {'figure': dict(source='figure.glb', size=['y', 2], tris=[3000, 400], tex=256, masks=[None, {'hue': [345, 15], 'sat': [0.4, 0.6]}], bones=BONES), 'box': dict(source='box.glb', size=['y', 1], tris=[200], tex=64), 'post': dict(source='post.glb', size=['y', 4], tris=[200], tex=64)}
        r = run('pack', manifest(folder, models, layer=512), pack); assert r.returncode == 0, r.stderr
        with open(pack, 'rb') as file: first = file.read()
        dump = subprocess.run([reader, pack, 'dump'], capture_output=True, text=True); assert dump.returncode == 0, dump.stderr; rows = [l.split() for l in dump.stdout.splitlines()]; sheet = pictures(pack)
        for level, count in ((0, 3000), (1, 400)):
            c = np.array([x[2:] for x in rows if x[0] == 'figure' and x[1] == str(level)], float); p, n, light = c[:, :3], c[:, 3:6], c[:, 6]; assert count * 0.8 < len(c) / 3 < count * 1.1, len(c) / 3
            t = p.reshape(-1, 3, 3); facing = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); assert ((facing * n.reshape(-1, 3, 3).sum(1)).sum(1) > 0).mean() > 0.98, 'wound the wrong way'
            far = np.linalg.norm(p - [0, 1, 0], axis=1); assert far[np.hypot(p[:, 1] - 1, p[:, 2]) > 0.25].min() > 0.9, 'the hidden ball is still there'; ball = np.abs(far - 1) < 0.02
            uv = (c[:, 7:9].reshape(-1, 3, 2).mean(1) / 65535 * 512).astype(int); middle = t.mean(1); colour = sheet[lm.COLOUR, 0][uv[:, 1], uv[:, 0]].astype(int); mask = sheet[lm.MASK, 0][uv[:, 1] // 2, uv[:, 0] // 2].astype(int)
            whole = ball.reshape(-1, 3).all(1); red, blue, arm = whole & (middle[:, 0] > 0.15) & (np.hypot(middle[:, 1] - 1, middle[:, 2]) > 0.3), whole & (middle[:, 0] < -0.15) & (np.hypot(middle[:, 1] - 1, middle[:, 2]) > 0.3), np.abs(middle[:, 0]) > 1.15
            for which, want in ((red, (200, 0, 0)), (blue, (0, 0, 200)), (arm, (0, 128, 0))): assert which.sum() > 5 and (np.abs(colour[which] - want).max(1) < 40).mean() > 0.93, (level, want, colour[which].mean(0))     # 55 linear is 128 in the picture
            assert mask[red][:, 1].mean() > 225 and mask[blue][:, 1].mean() < 20 and np.percentile(mask[:, 0], 99) < 20
            hand = np.abs(p[:, 0]) > 1.25; assert set(c[hand & (p[:, 0] > 0), 9]) <= {1, 3} and set(c[hand & (p[:, 0] < 0), 9]) <= {2, 4}, 'a mirrored bone moves the other side'
            pit = ball & (np.hypot(p[:, 1] - 1, p[:, 2]) < 0.35); assert not pit.any() or light[pit].mean() < light[ball & (p[:, 1] > 1.8)].mean()
        box = np.array([x[2:9] for x in rows if x[0] == 'box'], float); assert len(box) == 36 and np.allclose([box[:, :3].min(0), box[:, :3].max(0)], [[-.25, 0, -.25], [.25, 1, .25]], atol=1e-3)
        ends = np.array([x[2:5] for x in rows if x[0] == 'post'], float); assert len(ends) >= 60 and np.ptp(ends[:, 1]) > 3.99, 'the post is gone'
        r = run('pack', os.path.join(folder, 'models.json'), pack)
        with open(pack, 'rb') as file: assert r.stdout.count('as before') == 3 and file.read() == first
        again = os.path.join(folder, 'again.pack'); r = run('pack', os.path.join(folder, 'models.json'), again)
        with open(again, 'rb') as file: assert file.read() == first, 'the same models make another pack'
        r = run('look', os.path.join(folder, 'models.json'), os.path.join(folder, 'look.png'), 'figure'); assert r.returncode == 0 and Image.open(os.path.join(folder, 'look.png')).size == (1800, 900), r.stderr

        fails(folder, 'unknown', dict(trsi=[3])); fails(folder, 'No such file', dict(source='none.glb')); fails(folder, 'nothing is left', dict(drop=[[[-9, -9, -9], [9, 9, 9]]])); fails(folder, 'must come before', dict(bones=BONES[1:]))
        fails(folder, 'is mirrored', dict(bones=BONES[:2] + [dict(BONES[2], mirror=False)])); fails(folder, 'power of two', dict(tex=300)); fails(folder, 'largest first', dict(tris=[5, 500])); fails(folder, 'must be 3 numbers', dict(bones=[{'name': 'a', 'from': [0, 0], 'to': [0, 0, 1]}]))
        with open(os.path.join(folder, 'junk.glb'), 'wb') as file: file.write(b'glTF' + bytes(40))
        fails(folder, 'junk.glb', dict(source='junk.glb'))

    spots, layers, mask_layers = lm.places({f'm{i}': dict(tex=[64, 128, 256, 512, 1024][i * 7 % 5], masks=[[{}]] if i % 3 == 0 else []) for i in range(60)}, 1024); used = np.zeros((layers, 16, 16), int)
    for name, (l, x, y) in spots.items(): i = int(name[1:]); side = [64, 128, 256, 512, 1024][i * 7 % 5] // 64; used[l, y // 64:y // 64 + side, x // 64:x // 64 + side] += 1; assert i % 3 or l < mask_layers
    assert used.max() == 1, 'two pictures share a place'
    print('light_models: shrinking, colours, masks, bones, repeats and mistakes are as they should be')

def small(target):
    with tempfile.TemporaryDirectory() as folder:
        figure().export(os.path.join(folder, 'figure.glb')); painted_box().export(os.path.join(folder, 'box.glb'))
        r = run('pack', manifest(folder, {'figure': dict(source='figure.glb', size=['y', 2], tris=[300, 80], tex=128, masks=[{'hue': [345, 15]}], bones=BONES), 'box': dict(source='box.glb', size=['y', 1], tris=[12], tex=64)}, layer=256), target, '--work', os.path.join(folder, 'work')); print(r.stdout, r.stderr)

if __name__ == '__main__': small(sys.argv[2]) if sys.argv[1] == '--small' else main(sys.argv[1])
