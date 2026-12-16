"""의자와 관중 모형 (구장 공용). 앉는 자리 바닥이 원점, +x 가 그라운드 쪽, 단위 m.

치수는 국내 구장에서 흔히 쓰는 접이식 의자의 어림값이다. 좌석 색(seat)과 옷 색(shirt)은 게임에서 칠한다.
"""
import math
import random

import bpy

COL = dict(seat="FFFFFF", steel="B9BCBA", label="23459A", plate="E9E7DC", black="141414", shirt="FFFFFF", skin="C99A78",
           hair="1C1715", pants="2B3140", bat="F2C230", leaf="3E5E2B", trunk="4A3D30")


class Part:
    def __init__(self, name):
        self.name, self.v, self.f, self.m, self.slots = name, [], [], [], []

    def add(self, verts, faces, color):
        if color not in self.slots:
            self.slots.append(color)
        n = len(self.v)
        self.v += verts
        self.f += [tuple(i + n for i in f) for f in faces]
        self.m += [self.slots.index(color)] * len(faces)

    def box(self, at, size, color, pitch=0.0):
        c, s = math.cos(pitch), math.sin(pitch)
        v = []
        for k in (-1, 1):
            for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                x, z = i * size[0] / 2, k * size[2] / 2
                v.append((at[0] + x * c + z * s, at[1] + j * size[1] / 2, at[2] - x * s + z * c))
        self.add(v, [(4, 5, 6, 7), (3, 2, 1, 0), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], color)

    def pad(self, at, w, h, t, pitch, color, bend=0.03, seg=4, r=0.07, taper=0.0):
        """모서리가 둥글고 살짝 휜 판. 세운 상태(폭 y, 높이 z, 앞면 +x)에서 pitch 만큼 눕힌다."""
        rim = []
        for cx, cz, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            for k in range(seg + 1):
                a = math.radians(a0 + 90 * k / seg)
                rim.append((cx * (w / 2 - r) + r * math.cos(a), cz * (h / 2 - r) + r * math.sin(a)))
        c, s = math.cos(pitch), math.sin(pitch)

        def put(y, z, x):
            y *= 1 - taper * (0.5 - z / h)
            x += bend * (2 * y / w) ** 2
            return (at[0] + x * c + z * s, at[1] + y, at[2] - x * s + z * c)

        n = len(rim)
        v = []
        for scale, x in ((0.0, t / 2), (0.55, t / 2), (0.9, t / 2), (1.0, t * 0.2), (1.0, -t * 0.2), (0.9, -t / 2), (0.55, -t / 2), (0.0, -t / 2)):
            v += [put(y * scale, z * scale, x) for y, z in rim] if scale else [put(0, 0, x)]
        f = [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
        for k in range(5):
            o = 1 + k * n
            f += [(o + i, o + n + i, o + n + (i + 1) % n, o + (i + 1) % n) for i in range(n)]
        o, last = 1 + 5 * n, 1 + 6 * n
        f += [(last, o + (i + 1) % n, o + i) for i in range(n)]
        self.add(v, f, color)

    def tube(self, pts, r, color, seg=6, closed=False):
        v, f, n = [], [], len(pts)
        for i, p in enumerate(pts):
            a, b = pts[(i - 1) % n] if closed or i else p, pts[(i + 1) % n] if closed or i < n - 1 else p
            d = [b[k] - a[k] for k in range(3)]
            l = math.sqrt(sum(k * k for k in d)) or 1
            d = [k / l for k in d]
            u = (-d[1], d[0], 0) if abs(d[2]) < 0.9 else (1, 0, 0)
            l = math.hypot(*u)
            u = [k / l for k in u]
            w = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
            for k in range(seg):
                t = math.tau * k / seg
                v.append(tuple(p[j] + r * (math.cos(t) * u[j] + math.sin(t) * w[j]) for j in range(3)))
        for i in range(n if closed else n - 1):
            for k in range(seg):
                a, b = i * seg + k, i * seg + (k + 1) % seg
                c, d = (i + 1) % n * seg + (k + 1) % seg, (i + 1) % n * seg + k
                f.append((a, b, c, d))
        self.add(v, f, color)

    def ball(self, at, r, color, seg=10, rings=7):
        v = [(at[0], at[1], at[2] + r[2])]
        for i in range(1, rings):
            a = math.pi * i / rings
            v += [(at[0] + r[0] * math.sin(a) * math.cos(math.tau * k / seg), at[1] + r[1] * math.sin(a) * math.sin(math.tau * k / seg), at[2] + r[2] * math.cos(a)) for k in range(seg)]
        v.append((at[0], at[1], at[2] - r[2]))
        f = [(0, 1 + k, 1 + (k + 1) % seg) for k in range(seg)]
        for i in range(rings - 2):
            o = 1 + i * seg
            f += [(o + k, o + seg + k, o + seg + (k + 1) % seg, o + (k + 1) % seg) for k in range(seg)]
        o = 1 + (rings - 2) * seg
        f += [(len(v) - 1, o + (k + 1) % seg, o + k) for k in range(seg)]
        self.add(v, f, color)

    def build(self, smooth=True):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([(x, -y, z) for x, y, z in self.v], [], [f[::-1] for f in self.f])
        for s in self.slots:
            name = f"{s}_{COL[s]}"
            mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
            lin = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in (int(COL[s][i:i + 2], 16) / 255 for i in (0, 2, 4))]
            mat.diffuse_color = (*lin, 1)
            mat.use_nodes = True
            b = mat.node_tree.nodes.get("Principled BSDF")
            b.inputs["Base Color"].default_value = (*lin, 1)
            b.inputs["Roughness"].default_value = 0.45
            me.materials.append(mat)
        me.polygons.foreach_set("material_index", self.m)
        me.polygons.foreach_set("use_smooth", [smooth] * len(me.polygons))
        if smooth:
            me.set_sharp_from_angle(angle=math.radians(38))
        uv = me.uv_layers.new(name="UVMap").data
        for f in me.polygons:
            n = f.normal
            for li in f.loop_indices:
                q = me.vertices[me.loops[li].vertex_index].co
                uv[li].uv = (q.x, q.y) if abs(n.z) > 0.7 else (q.y, q.z) if abs(n.x) > 0.7 else (q.x, q.z)
        me.update()
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.collection.objects.link(ob)
        return ob


def chair(name, folded, lod):
    p = Part(name)
    lean = -0.17
    if lod == 2:
        p.box((-0.21, 0, 0.66), (0.05, 0.43, 0.42), "seat", lean)
        p.box(*(((-0.07, 0, 0.60), (0.06, 0.42, 0.36), "seat", -0.1) if folded else ((0.02, 0, 0.44), (0.40, 0.42, 0.05), "seat")))
        return p
    if lod == 1:
        p.pad((-0.21, 0, 0.66), 0.43, 0.44, 0.04, lean, "seat", seg=1)
        p.pad(*(((-0.06, 0, 0.60), 0.42, 0.38, 0.06, -0.08, "seat") if folded else ((0.03, 0, 0.44), 0.42, 0.40, 0.06, -1.48, "seat")), seg=1)
        p.box((-0.09, 0.25, 0.30), (0.07, 0.05, 0.60), "steel", 0.12)
        p.box((0.0, 0.25, 0.63), (0.34, 0.055, 0.05), "steel")
        return p
    p.pad((-0.21, 0, 0.66), 0.43, 0.44, 0.032, lean, "seat", bend=0.045, r=0.09, taper=0.08)
    p.box((-0.224, 0, 0.82), (0.034, 0.075, 0.030), "plate", lean)            # 좌석 번호판
    if folded:
        at, tilt = (-0.06, 0, 0.60), -0.08
        under = lambda z, x=0.036: (at[0] + x * math.cos(tilt) + z * math.sin(tilt), 0, at[2] - x * math.sin(tilt) + z * math.cos(tilt))
        p.pad(at, 0.42, 0.39, 0.06, tilt, "seat", bend=0.0, r=0.07, taper=0.10)
        for k, w in enumerate((0.27, 0.24, 0.21)):                           # 밑판의 홈
            p.box(under(0.07 - 0.052 * k), (0.014, w, 0.022), "seat", tilt)
        p.box(under(0.0, 0.031), (0.012, 0.32, 0.27), "seat", tilt)
        p.box(under(-0.115), (0.012, 0.07, 0.022), "black", tilt)
    else:
        p.pad((0.03, 0, 0.44), 0.42, 0.40, 0.05, -1.48, "seat", bend=-0.02, r=0.07, taper=-0.06)
    for y in (-0.212, 0.212):                                                # 경첩
        p.box((-0.10, y, 0.47), (0.09, 0.012, 0.10), "steel")
        p.tube([(-0.10, y * 0.96, 0.47), (-0.10, y * 1.1, 0.47)], 0.022, "steel", 8)
    y = 0.25                                                                 # 기둥·팔걸이·컵홀더
    p.box((-0.12, y, 0.008), (0.17, 0.11, 0.016), "steel")
    for dx in (-0.065, 0.065):
        for dy in (-0.038, 0.038):
            p.tube([(-0.12 + dx, y + dy, 0.012), (-0.12 + dx, y + dy, 0.030)], 0.009, "black", 6)
    p.box((-0.10, y, 0.31), (0.075, 0.042, 0.60), "steel", 0.10)
    p.pad((0.0, y, 0.635), 0.055, 0.34, 0.032, -math.pi / 2, "steel", bend=0, seg=2, r=0.022)
    p.box((0.0, y, 0.653), (0.25, 0.050, 0.005), "label")
    p.box((0.0, y, 0.6565), (0.16, 0.012, 0.002), "plate")
    ring = lambda z, r: [(0.215 + r * math.cos(math.tau * k / 14), y + r * math.sin(math.tau * k / 14), z) for k in range(14)]
    p.tube(ring(0.60, 0.045), 0.0035, "steel", 4, True)
    p.tube(ring(0.49, 0.036), 0.0035, "steel", 4, True)
    for k in range(4):
        a = math.tau * k / 4
        p.tube([(0.215 + 0.045 * math.cos(a), y + 0.045 * math.sin(a), 0.60), (0.215 + 0.036 * math.cos(a), y + 0.036 * math.sin(a), 0.49)], 0.003, "steel", 4)
    return p


def fan(name, pose, lod):
    """앉아 있는 관중. pose 0 손을 무릎에, 1 응원 막대를 듦."""
    p = Part(name)
    if lod == 1:
        p.box((-0.10, 0, 0.72), (0.22, 0.38, 0.52), "shirt", -0.1)
        p.box((-0.08, 0, 1.12), (0.18, 0.16, 0.24), "skin")
        p.box((0.12, 0, 0.50), (0.46, 0.32, 0.14), "pants")
        return p
    p.ball((-0.10, 0, 0.74), (0.125, 0.175, 0.30), "shirt", 10, 7)
    p.ball((-0.09, 0, 0.92), (0.10, 0.205, 0.10), "shirt", 10, 5)
    p.ball((-0.07, 0, 1.14), (0.092, 0.078, 0.118), "skin", 10, 7)
    p.ball((-0.088, 0, 1.175), (0.098, 0.088, 0.10), "hair", 10, 6)
    for s in (-1, 1):
        p.tube([(-0.10, 0.09 * s, 0.52), (0.34, 0.10 * s, 0.54)], 0.075, "pants", 7)
        p.tube([(0.33, 0.10 * s, 0.56), (0.36, 0.10 * s, 0.06)], 0.055, "pants", 6)
        p.box((0.41, 0.10 * s, 0.04), (0.25, 0.09, 0.08), "plate")
        if pose:
            p.tube([(-0.08, 0.20 * s, 0.93), (0.10, 0.27 * s, 0.86), (0.18, 0.17 * s, 1.16)], 0.042, "shirt", 6)
            p.tube([(0.18, 0.17 * s, 1.14), (0.20, 0.08 * s, 1.62)], 0.032, "bat", 7)
        else:
            p.tube([(-0.08, 0.21 * s, 0.93), (-0.02, 0.25 * s, 0.70), (0.20, 0.13 * s, 0.64)], 0.042, "shirt", 6)
            p.ball((0.22, 0.12 * s, 0.64), (0.045, 0.04, 0.035), "skin", 6, 4)
    return p


def tree(name, lod):
    """활엽수. 잎 뭉치를 겹쳐 우묵한 그늘이 생기게 한다."""
    rnd = random.Random(7)
    p = Part(name)
    p.tube([(0, 0, 0), (0.1, 0, 2.0), (0, 0.1, 4.2)], 0.22, "trunk", 7 if lod == 0 else 4)
    for k in range(46 if lod == 0 else 12):
        a, h = rnd.uniform(0, math.tau), rnd.uniform(0, 1)
        r = 2.7 * math.sin(math.pi * (0.18 + 0.74 * h)) * math.sqrt(rnd.uniform(0.45, 1))
        size = rnd.uniform(0.75, 1.25) * (1.0 if lod == 0 else 1.7)
        n = len(p.v)
        p.ball((r * math.cos(a), r * math.sin(a), 3.0 + 6.2 * h), (size, size, size * 0.85), "leaf", 9 if lod == 0 else 6, 6 if lod == 0 else 4)
        for i in range(n, len(p.v)):
            p.v[i] = tuple(c + rnd.uniform(-0.17, 0.17) * size for c in p.v[i])
    return p


def all_parts():
    out = [tree("SM_Tree", 0), tree("SM_Tree_LOD1", 1)]
    for kind, folded in (("Up", True), ("Down", False)):
        out += [chair(f"SM_Chair{kind}" + (f"_LOD{l}" if l else ""), folded, l) for l in range(3)]
    for pose in range(2):
        out += [fan(f"SM_Fan{pose}" + (f"_LOD{l}" if l else ""), pose, l) for l in range(2)]
    return out
