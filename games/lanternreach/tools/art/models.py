"""What every sculpted model becomes: how many triangles near and far, how big its picture is, how it stands.

tris/far: triangles of the near and the far shape. tex: side of its square picture. turn: degrees about y so that it
faces +z. size: metres along the given axis (x, y or z after turning); foot: the lowest point stands at y 0 unless given.
cut: (height, half width) as shares of the body: what is above and inside is the head, and goes.
tint: which colours the game may change (cloth: blues; hair and skin on faces). glow: which colours shine."""

def biped(size, tex=512, tris=4500, far=900, **more): return dict(rig='biped', size=('y', size), tex=tex, tris=tris, far=far, **more)
def giant(size, tex=512, tris=5000, far=1000, **more): return dict(rig='biped', size=('y', size), tex=tex, tris=tris, far=far, **more)
def quad(size, tex=512, tris=4000, far=800, **more): return dict(rig='quad', size=('z', size), tex=tex, tris=tris, far=far, **more)
def thing(axis, size, tris, far, tex=256, **more): return dict(rig=None, size=(axis, size), tris=tris, far=far, tex=tex, **more)

MODELS = {
    # heroes and townsfolk: bodies without a head
    'bulwark':    biped(1.80, 1024, 5600, 1100, cut=(0.838, 0.085), tint='cloth'),
    'duelist':    biped(1.80, 1024, 5600, 1100, cut=(0.872, 0.075), tint='cloth'),
    'mage':       biped(1.80, 1024, 5600, 1100, cut=(0.872, 0.060), tint='cloth'),
    'healer':     biped(1.80, 1024, 5600, 1100, cut=(0.872, 0.070), tint='cloth'),
    'worker':     biped(1.78, 512, 4600, 900, cut=(0.862, 0.075), tint='cloth'),
    'herbalist':  biped(1.74, 512, 4600, 900, cut=(0.862, 0.095), tint='cloth'),
    'head0': thing('y', 0.36, 2500, 450, 512, tint='head'), 'head1': thing('y', 0.36, 2500, 450, 512, tint='head'),
    'head2': thing('y', 0.37, 2600, 450, 512, tint='head'), 'head3': thing('y', 0.41, 2600, 450, 512, tint='head'),
    'head4': thing('y', 0.41, 2600, 450, 512, tint='head'), 'head5': thing('y', 0.48, 2600, 450, 512, tint='head'),
    'helm':  thing('y', 0.36, 1300, 260, 256), 'hat': thing('x', 0.62, 1100, 220, 256, tint='cloth', glow='red'), 'hood': thing('x', 0.50, 1300, 260, 256, tint='cloth'),
    # what they hold
    'maul': thing('y', 1.30, 1100, 240), 'knife': thing('y', 0.62, 800, 200), 'staff': thing('y', 1.85, 1300, 280, glow='warm'), 'bellmace': thing('y', 0.86, 1300, 260),
    'door': thing('y', 1.10, 1100, 240), 'lantern': thing('y', 0.42, 1500, 260, glow='warm'),
    # creatures
    'snuffer': biped(1.75), 'whisperer': biped(1.85, glow='teal'), 'sporeling': biped(1.35, glow='teal'), 'saltwalker': biped(1.85, glow='teal'), 'ringer': biped(1.85, tris=5000, glow='amber'),
    'captain': biped(1.95, glow='blue'), 'keeper': biped(1.95, 1024, 6000, 1100, glow='amber'),
    'boar': quad(1.55), 'hare': quad(1.25, tris=3000), 'cat': quad(2.2, glow='teal'), 'hound': quad(2.1, glow='warm'), 'stag': quad(2.05, 1024, 5000),
    'briarback': giant(2.15, glow='magenta'), 'kiln': giant(2.15, glow='warm'), 'hushmaw': giant(2.2, glow='teal'), 'warden': giant(2.2), 'glasswright': giant(2.2),
    'choirless': dict(rig='ghost', size=('y', 1.8), tex=512, tris=4200, far=800), 'hushling': dict(rig='ghost', size=('y', 1.55), tex=512, tris=4000, far=800),
    'knell': dict(rig='ghost', size=('y', 2.0), tex=512, tris=5000, far=900),
    'moth': dict(rig='wings', size=('x', 2.6), tex=512, tris=2600, far=500), 'gull': dict(rig='wings', size=('x', 2.6), tex=512, tris=3000, far=500, glow='teal'),
    'crab': thing('x', 1.9, 2600, 500, 512),
    'eel': dict(rig='chain', size=('z', 2.2), tex=512, tris=2200, far=450, glow='gold'),
    # places
    'house': thing('y', 9.4, 6500, 900, 1024, turn=-90, glow='window'), 'inn': thing('y', 11.5, 7000, 1000, 1024, glow='window'),
    'tower': thing('y', 87, 8000, 1500, 1024), 'greatlamp': thing('y', 9.8, 3200, 500, 512, glow='glass'), 'stall': thing('z', 4.3, 3600, 500, 512, turn=90),
    'tent': thing('z', 5.6, 4200, 600, 512), 'forge': thing('y', 5.4, 2800, 450, 512, glow='warm'), 'well': thing('x', 2.7, 1100, 220, 256), 'gate': thing('y', 8.0, 2800, 500, 512, glow='teal'),
    'beacon': thing('y', 5.6, 3200, 500, 512), 'belltower': thing('y', 17.5, 3600, 600, 512), 'wreck': thing('z', 21, 4600, 700, 512), 'goods': thing('x', 2.0, 1900, 300, 256),
    'chest': thing('x', 1.4, 1900, 300, 256), 'lamppost': thing('y', 3.4, 900, 200, 256, turn=180), 'pillar': thing('y', 5.6, 1300, 260, 256),
    'rock': thing('x', 2.6, 900, 160, 256), 'crystal': thing('y', 1.45, 1100, 220, 256, glow='crystal'), 'oak': thing('y', 7.0, 2600, 450, 256),
    'thistle': thing('y', 13, 3000, 450, 512, glow='magenta'), 'mushroom': thing('y', 2.2, 1000, 200, 256, glow='teal'), 'stone': thing('y', 3.0, 700, 160, 256, glow='gold'),
}
