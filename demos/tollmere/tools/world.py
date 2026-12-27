"""Draws the shared mere as letters and writes src/world_map.h. Run by hand after changing it: python3 tools/world.py"""
import math, random
W, H = 64, 48
random.seed(41)
g = [['~'] * W for _ in range(H)]

def blob(cx, cy, rx, ry, seed):
    r = random.Random(seed)
    waves = [(r.uniform(.03, .10), k, r.uniform(0, 6.3)) for k in (2, 3, 5)]
    for y in range(H):
        for x in range(W):
            dx, dy = (x - cx) / rx, (y - cy) / ry
            a = math.atan2(dy, dx)
            if math.hypot(dx, dy) < 1 + sum(m * math.sin(k * a + p) for m, k, p in waves): g[y][x] = '.'

for i, (cx, cy, rx, ry) in enumerate([(32, 24, 7.6, 6.6), (11, 24, 7.5, 6.2), (32, 7, 8.2, 4.6), (53, 24, 7.5, 6.4), (32, 41, 8.4, 4.6)]):
    blob(cx, cy, rx, ry, i + 3)
for x, y, rx, ry, s in [(14, 8, 3.2, 2.2, 20), (50, 8, 3.6, 2.4, 21), (13, 40, 3.4, 2.2, 22), (51, 40, 3.2, 2.5, 23), (22, 15, 1.6, 1.3, 24), (43, 33, 1.7, 1.4, 25)]:
    blob(x, y, rx, ry, s)

def road(x0, x1, y0, y1, c):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            if g[y][x] == '~': g[y][x] = c
road(12, 30, 24, 25, '=')           # the old causeway, always there
road(32, 33, 8, 22, '1')
road(34, 52, 23, 24, '2')
road(31, 32, 26, 40, '3')

keep = set()
def put(x, y, c):
    g[y][x] = c
    for dy in range(-1, 2):
        for dx in range(-1, 2): keep.add((x + dx, y + dy))
for y in range(23, 26):
    for x in range(31, 34): put(x, y, '!')      # the Great Bell
for i in range(8):                              # the chorus stones around it
    a = i * math.pi / 4 + math.pi / 8
    put(round(32 + 4.1 * math.cos(a)), round(24 + 3.6 * math.sin(a)), '*')
for c, x, y in [('A', 14, 21), ('B', 8, 22), ('C', 10, 27), ('D', 27, 7), ('E', 32, 5), ('F', 37, 7),
                ('G', 51, 21), ('H', 57, 24), ('I', 52, 27), ('J', 27, 41), ('K', 32, 43), ('L', 37, 41)]:
    put(x, y, c)

def land(x, y): return 0 <= x < W and 0 <= y < H and g[y][x] not in '~123='
def paths_keep(x, y): return (x, y) in keep or any(0 <= y+dy < H and 0 <= x+dx < W and g[y+dy][x+dx] in '123=' for dx in (-2,-1,0,1,2) for dy in (-2,-1,0,1,2))
for y in range(H):                              # trees and boulders, mostly on the shores
    for x in range(W):
        if g[y][x] != '.' or paths_keep(x, y): continue
        shore = any(not land(x+dx, y+dy) for dx in (-1,0,1) for dy in (-1,0,1))
        if random.random() < (.34 if shore else .05): g[y][x] = '#'
        elif shore and random.random() < .22: g[y][x] = 'r'

rows = [''.join(r) for r in g]
print('\n'.join(rows))
with open('src/world_map.h', 'w') as f:
    f.write('/* Written by tools/world.py. ~ water  . ground  # tree or stone  r reeds  = causeway  1 2 3 bridges\n'
            '   ! the Great Bell  * chorus stone  A..L shrines, one for each isle */\n')
    f.write('#define WORLD_WIDTH %du\n#define WORLD_HEIGHT %du\nstatic const char world_map[] =\n' % (W, H))
    f.write('\n'.join('    "%s"' % r for r in rows) + ';\n')
