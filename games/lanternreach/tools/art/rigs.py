"""Where the joints of every model are, read off its front and side view by hand, as shares of its size (metres/size).
Limbs are given for one side and mirrored. A bone is a start and an end; weights fall off with the distance to it."""
import numpy as np, trimesh

#            shoulder            elbow               wrist               fingers             hip                 knee                ankle               toe                 neck          head          waist
B = {
 'bulwark':   ((.17,.79,-.01),(.25,.66,-.02),(.33,.55,.03),(.37,.48,.07),(.08,.50,0),(.11,.29,0),(.13,.07,-.02),(.15,.02,.08),(.86,-.01),(1.0,.02),.60),
 'duelist':   ((.12,.80,-.01),(.21,.68,0),(.30,.57,.03),(.34,.51,.04),(.06,.52,0),(.09,.27,0),(.10,.07,-.03),(.13,.02,.06),(.87,0),(1.0,.02),.63),
 'mage':      ((.14,.80,-.03),(.22,.67,-.01),(.30,.58,.01),(.35,.49,.03),(.06,.50,-.01),(.09,.27,0),(.11,.07,-.02),(.13,.02,.07),(.87,0),(1.0,.03),.61),
 'healer':    ((.13,.80,-.01),(.20,.68,0),(.28,.62,.04),(.36,.54,.06),(.06,.50,-.01),(.09,.27,-.01),(.12,.07,-.03),(.14,.02,.06),(.87,0),(1.0,.02),.61),
 'worker':    ((.14,.80,-.03),(.22,.68,0),(.29,.59,.04),(.34,.48,.07),(.06,.50,-.02),(.09,.27,-.02),(.12,.07,-.04),(.14,.02,.07),(.86,0),(1.0,.02),.58),
 'herbalist': ((.09,.77,-.01),(.17,.67,0),(.25,.57,.02),(.31,.50,.02),(.05,.52,-.02),(.06,.28,-.02),(.07,.07,-.03),(.08,.02,.06),(.84,0),(1.0,.02),.59),
 'snuffer':   ((.15,.78,-.06),(.26,.62,-.04),(.33,.48,-.03),(.36,.36,-.01),(.08,.47,-.07),(.13,.25,-.07),(.18,.07,-.10),(.21,.02,.02),(.80,0),(.95,.08),.56),
 'whisperer': ((.14,.78,-.02),(.22,.64,0),(.31,.53,.03),(.33,.44,.05),(.07,.48,-.02),(.10,.27,-.02),(.13,.06,-.04),(.14,.02,.05),(.83,0),(1.0,.04),.60),
 'sporeling': ((.16,.52,-.02),(.25,.42,0),(.31,.33,.12),(.32,.24,.17),(.09,.22,-.01),(.12,.13,0),(.14,.06,0),(.17,.02,.12),(.60,0),(.95,0),.32),
 'saltwalker':((.14,.76,-.01),(.21,.61,0),(.23,.49,.05),(.22,.37,.09),(.06,.47,0),(.10,.26,.02),(.12,.07,-.05),(.13,.02,.06),(.77,.06),(.98,.09),.56),
 'ringer':    ((.16,.72,-.01),(.27,.58,0),(.34,.45,.05),(.37,.32,.09),(.08,.42,-.01),(.16,.22,.01),(.18,.07,-.03),(.20,.02,.08),(.76,.04),(.98,.10),.52),
 'captain':   ((.14,.74,-.01),(.20,.60,0),(.26,.50,.06),(.27,.41,.08),(.06,.46,-.01),(.10,.25,0),(.13,.07,-.02),(.16,.02,.08),(.79,.03),(.95,.06),.54),
 'keeper':    ((.16,.80,-.01),(.23,.66,0),(.26,.53,.03),(.25,.41,.05),(.06,.50,0),(.10,.27,0),(.12,.07,-.03),(.15,.02,.07),(.84,.04),(1.0,.08),.60),
 'briarback': ((.28,.80,0),(.38,.58,0),(.42,.38,.02),(.36,.20,.06),(.13,.42,-.07),(.20,.25,-.06),(.24,.08,-.13),(.26,.03,.04),(.80,.16),(.66,.27),.50),
 'kiln':      ((.25,.80,-.03),(.40,.64,0),(.48,.45,.08),(.48,.22,.15),(.12,.38,-.06),(.20,.22,0),(.22,.07,-.12),(.23,.02,.03),(.84,.08),(.76,.16),.48),
 'hushmaw':   ((.27,.77,0),(.38,.58,.06),(.44,.40,.14),(.40,.20,.18),(.14,.38,-.05),(.19,.24,0),(.20,.08,-.12),(.21,.02,.04),(.85,.13),(.78,.23),.36),
 'warden':    ((.26,.82,-.07),(.36,.62,-.07),(.42,.46,-.02),(.41,.30,.03),(.10,.47,-.12),(.18,.28,-.12),(.21,.08,-.15),(.22,.02,0),(.91,.02),(1.0,0),.54),
 'glasswright':((.22,.75,-.02),(.35,.58,.02),(.40,.42,.08),(.36,.24,.14),(.10,.42,-.03),(.18,.25,.03),(.22,.07,-.07),(.22,.02,.04),(.76,.09),(.73,.17),.47),
 'choirless': ((.12,.80,-.02),(.24,.73,0),(.34,.71,.04),(.43,.68,.05),(.04,.50,-.01),(.07,.28,-.01),(.06,.10,-.03),(.04,.02,0),(.84,.02),(1.0,.05),.60),
 'hushling':  ((.11,.76,-.02),(.20,.69,0),(.28,.64,.06),(.31,.54,.14),(.04,.50,-.03),(.06,.30,-.05),(.04,.12,-.09),(.01,.02,-.11),(.78,.04),(1.0,.04),.58),
 'knell':     ((.12,.69,.03),(.27,.65,.03),(.42,.60,.05),(.54,.50,.07),(.04,.48,.04),(.04,.25,.04),(.04,.10,.04),(.04,.05,.06),(.72,.05),(.98,.06),.52),
}
#          front: shoulder, knee height | hind: hip, hock height | neck, head, muzzle (y, z) | tail (y, z) x3 | back (y, z)
Q = {
 'boar':  ((.09,.34,.10),.14, (.08,.33,-.30),.15, (.40,.18),(.36,.30),(.25,.48), (.38,-.39),(.33,-.44),(.27,-.48), .42),
 'hare':  ((.09,.36,.20),.16, (.11,.38,-.22),.18, (.50,.26),(.60,.32),(.60,.49), (.35,-.35),(.36,-.40),(.40,-.47), .48),
 'cat':   ((.08,.32,.22),.15, (.07,.33,-.10),.15, (.40,.28),(.42,.36),(.38,.49), (.35,-.17),(.23,-.32),(.50,-.42), .35),
 'hound': ((.10,.32,.20),.16, (.10,.28,-.08),.13, (.38,.27),(.38,.35),(.30,.48), (.33,-.16),(.25,-.32),(.36,-.46), .33),
 'stag':  ((.09,.52,.14),.27, (.09,.54,-.30),.28, (.62,.20),(.80,.32),(.74,.48), (.62,-.37),(.58,-.42),(.52,-.46), .58),
}
W = {'moth': ((.05,.30,-.02),(.25,.32,-.02),(.48,.40,-.02),(.10,-.02)), 'gull': ((.08,.42,-.02),(.25,.52,0),(.48,.58,-.04),(.12,-.24))}

def joints(name, k, v):
    """One row for each bone: start and end in metres."""
    s = k['size'][1]; bones = []
    both = lambda a, b: [((side * a[0], a[1], a[2]), (side * b[0], b[1], b[2])) for side in (1, -1)]
    if name in B:
        shoulder, elbow, wrist, tip, hip, knee, ankle, toe, neck, head, waist = B[name]; middle = (hip[2] + neck[1]) / 2
        bones = [((0, hip[1], hip[2]), (0, waist, middle)), ((0, waist, middle), (0, neck[0], neck[1])), ((0, neck[0], neck[1]), (0, head[0], head[1]))]
        bones += both(shoulder, elbow) + both(elbow, tip) + both(hip, knee) + both(knee, ankle) + both(ankle, toe)
        wrists = both(wrist, tip)
    elif name in Q:
        fore, fore_knee, hind, hock, neck, head, muzzle, t0, t1, t2, back = Q[name]; q = v / s
        def slice_at(side, y, z, reach):
            near = (np.sign(q[:, 0]) == side) & (np.abs(q[:, 1] - y) < 0.02) & (np.abs(q[:, 2] - z) < reach) & (np.abs(q[:, 0]) < 0.22); return tuple((q[near].min(0) + q[near].max(0)) / 2) if near.sum() > 3 else None
        mid = (fore[2] + hind[2]) / 2; bones = [((0, back, hind[2]), (0, back, mid)), ((0, back, mid), (0,) + neck), ((0,) + neck, (0,) + head), ((0,) + head, (0,) + muzzle), ((0,) + t0, (0,) + t1), ((0,) + t1, (0,) + t2)]
        upper, lower = [], []
        for root, joint_y, reach in ((fore, fore_knee, 0.13), (hind, hock, 0.17)):
            for side in (1, -1):
                foot = slice_at(side, 0.03, root[2] + (0.02 if root is fore else 0), reach + 0.05); knee = slice_at(side, joint_y, (root[2] * 0.4 + foot[2] * 0.6), 0.09) or ((root[0] + foot[0]) / 2 * side, joint_y, (root[2] + foot[2]) / 2)
                upper.append(((side * root[0], root[1], root[2]), knee)); lower.append((knee, (foot[0], 0.02, foot[2])))
        bones += upper[:2] + lower[:2] + upper[2:] + lower[2:]
    elif name in W:
        root, mid, tip, tail = W[name]; bones = [((0, root[1], root[2]), (0, tail[0], tail[1])), ((0, root[1], root[2]), (0, root[1] + 0.02, root[2] + 0.12))] + both(root, mid) + both(mid, tip) + [((0, tail[0], tail[1]), (0, tail[0] - 0.03, tail[1] - 0.12))]
    else:
        z = np.linspace(0.5, -0.5, 9); bones = [((0, 0.11, z[i]), (0, 0.11, z[i + 1])) for i in range(8)]
    return (np.array(bones, dtype=np.float64) * s).astype(np.float32)

def radii(name, count):
    if name in B:
        fat = {'briarback': 1.8, 'kiln': 1.8, 'hushmaw': 1.8, 'warden': 1.7, 'glasswright': 1.7, 'sporeling': 1.6}.get(name, 1.0)
        return np.array([.13, .14, .09, .055, .055, .05, .05, .075, .075, .06, .06, .05, .05]) * fat
    if name in Q: return np.array([.15, .15, .11, .10, .04, .05, .06, .06, .045, .045, .075, .075, .05, .05])
    if name in W: return np.array([.10, .08, .10, .10, .12, .12, .06])
    return np.full(count, 0.09)

def weights(name, size, v, f, bones):
    """The three bones that matter most to each corner, softened over the surface so that joints bend without a crease."""
    q = v / size; a, b = bones[:, 0] / size, bones[:, 1] / size; r = radii(name, len(bones)); w = np.zeros((len(q), len(bones)))
    for i in range(len(bones)):
        d = b[i] - a[i]; t = np.clip(((q - a[i]) @ d) / (d @ d), 0, 1); w[:, i] = 1 / (0.02 + (np.linalg.norm(q - a[i] - t[:, None] * d, axis=1) / r[i]) ** 2) ** 3
    side = 1 / (1 + np.exp(-q[:, 0] / 0.012))
    limb = {**{i: 1 if i % 2 else -1 for i in range(3, 13)}} if name in B else {**{i: 1 if i % 2 == 0 else -1 for i in range(6, 14)}} if name in Q else {2: 1, 3: -1, 4: 1, 5: -1} if name in W else {}
    for i, s in limb.items(): w[:, i] *= side if s > 0 else 1 - side
    if name in B:
        if name in ('briarback', 'kiln', 'hushmaw', 'warden', 'glasswright'):      # great hands hang beside the knees and are not theirs
            w[:, 7:13] *= np.clip((0.33 - np.abs(q[:, 0:1])) / 0.05, 0.001, 1)
        if name in ('bulwark', 'duelist', 'mage', 'healer', 'worker', 'herbalist'): w[:, 1] += w[:, 2]; w[:, 2] = 0
        for i in (7, 8, 9, 10):     # skirts and coats hang from the hips and only lean on the legs
            d = b[i] - a[i]; t = np.clip(((q - a[i]) @ d) / (d @ d), 0, 1); away = np.linalg.norm(q - a[i] - t[:, None] * d, axis=1); w[:, 0] += w[:, i] * 0.75 * np.clip((away - r[i] * 0.95) / (r[i] * 0.8), 0, 1)
    w /= w.sum(1, keepdims=True)
    key = np.round(v * 2000).astype(np.int64); _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True); back = back.reshape(-1); u = w[first]; e = np.sort(back[np.asarray(f)][:, [0, 1, 1, 2, 2, 0]].reshape(-1, 2), 1); e = np.unique(e[e[:, 0] != e[:, 1]], axis=0)
    degree = np.bincount(e.ravel(), minlength=len(u))[:, None] + 1e-9
    for _ in range(3):
        s = np.zeros_like(u); np.add.at(s, e[:, 0], u[e[:, 1]]); np.add.at(s, e[:, 1], u[e[:, 0]]); u = 0.5 * u + 0.5 * s / degree
    w = u[back]; top = np.argsort(-w, 1)[:, :3]; best = np.take_along_axis(w, top, 1); best[best < 0.04] = 0; best /= best.sum(1, keepdims=True)
    return top.astype(np.uint8), best.astype(np.float32)
