"""자연스러운 나무: 잎과 잔가지 그림을 투명하게 오려 낸 조각을 실제 가지 구조에 붙인다. 사진이나 외부 자료를 쓰지 않는다.

  cards(폴더)            잎 그림 T_Card<종류>_C.png (색 + 투명도), T_Card<종류>_N.png (노멀, DirectX 방향)를 계산으로 그린다
  build(이름, 종류, 단계)  가지와 잎 조각으로 된 블렌더 물체. 단계가 클수록 조각이 크고 적다 (멀리 있는 나무)

재질 이름: lancard<종류>_FFFFFF (잎), lanbark<종류>_<색> (줄기)
"""
import math
import os
import random

import bpy
import numpy as np
from mathutils import Matrix, Vector

CELL, SS = 512, 2                                     # 그림 한 칸의 크기, 칸은 2 x 2
BARK = dict(Broad="62564A", Pine="7C5A45", Meta="6B4E3D", Bloom="62564A")


# --- 잎 그림 ---
class Sheet:
    def __init__(self, base):
        n = CELL * SS
        self.n, self.rgb, self.a = n, np.ones((n, n, 3), np.float32) * np.array(base, np.float32), np.zeros((n, n), np.float32)
        self.nrm = np.zeros((n, n, 3), np.float32)
        self.nrm[..., 2] = 1

    def leaf(self, x, y, ang, length, width, color, tilt=(0.0, 0.0), fold=0.3, tip=1.0, rib=0.20):
        """x, y 에서 ang 쪽으로 뻗은 잎 하나. 단위는 칸의 크기, y 는 위. 나중에 그린 것이 앞"""
        n, c, s = self.n, math.cos(ang), math.sin(ang)
        px, r = 1.0 / n, length + width
        x0, x1, y0, y1 = (int(max(0, min(n, v * n))) for v in (min(x, x + c * length) - width, max(x, x + c * length) + width + px, min(y, y + s * length) - width, max(y, y + s * length) + width + px))
        if x1 <= x0 or y1 <= y0:
            return
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
        dx, dy = (xx + 0.5) * px - x, (yy + 0.5) * px - y
        u, v = (dx * c + dy * s) / length, -dx * s + dy * c
        t = np.clip(u, 0.0, 0.9999)
        w = width / 2 * np.maximum(0, np.sin(np.pi * t ** (0.72 * tip))) ** 0.85 if tip else width / 2 * np.minimum(1, (1 - t) * 8)
        inside = (u > 0) & (u < 1) & (np.abs(v) < np.maximum(w, 0))
        if not inside.any():
            return
        k = np.clip(np.abs(v) / np.maximum(w, 1e-5), 0, 1)
        light = 1 + rib * (np.exp(-(k * 7) ** 2) - 0.25) + 0.05 * np.sin(u * 42 - k * 5) * (rib > 0.1) - 0.10 * (v > 0)
        col = np.array(color, np.float32) * light[..., None]
        nx, ny = tilt[0] - np.sign(v) * fold * -s, tilt[1] - np.sign(v) * fold * c
        view = slice(y0, y1), slice(x0, x1)
        self.rgb[view][inside] = col[inside]
        self.a[view][inside] = 1
        nn = np.dstack([nx * np.ones_like(u), ny * np.ones_like(u), np.ones_like(u)])
        nn /= np.linalg.norm(nn, axis=2, keepdims=True)
        self.nrm[view][inside] = nn[inside]

    def done(self):
        """가장자리 밖으로 잎 색을 번지게 해 밝은 테가 남지 않게 하고, 반으로 줄인다"""
        rgb, a = self.rgb * self.a[..., None], self.a.copy()
        fill, mass = rgb.copy(), a.copy()
        for k in (1, 2, 4, 8, 16, 32):
            for ax in (0, 1):
                for d in (k, -k):
                    fill, mass = fill + np.roll(fill, d, ax) * 0.5, mass + np.roll(mass, d, ax) * 0.5
        mean = rgb.sum((0, 1)) / max(1.0, a.sum())
        back = np.where(mass[..., None] > 1e-4, fill / np.maximum(mass[..., None], 1e-4), mean)
        rgb = np.where(a[..., None] > 0, self.rgb, back)
        half = lambda m: m.reshape(CELL, SS, CELL, SS, -1).mean((1, 3))
        nn = half(self.nrm)
        return half(rgb), half(a[..., None]), nn / np.linalg.norm(nn, axis=2, keepdims=True)


def shade(c, r, spread, dark, warm=0.0):
    """잎마다 조금씩 다른 밝기와 색"""
    k, w = dark * (1 + r.gauss(0, spread)), r.gauss(warm, 0.06)
    return (c[0] * k * (1 + w), c[1] * k, c[2] * k * (1 - w))


def twig(s, r, p, ang, length, bend, w, color, draw=True):
    """휘어진 잔가지. 지나는 점과 방향을 돌려준다"""
    pts, n = [], 14
    x, y = p
    for i in range(n):
        pts.append((x, y, ang, i / n))
        if draw:
            s.leaf(x, y, ang, length / n * 1.35, w * (1.15 - 0.8 * i / n), color, tip=0, rib=0.0, fold=0.5)
        x, y, ang = x + math.cos(ang) * length / n, y + math.sin(ang) * length / n, ang + bend / n
    return pts


def broad(seed, flowers=0):
    """느티나무·벚나무 같은 활엽수의 잔가지: 어긋나게 달린 잎이 여러 겹"""
    r, base = random.Random(seed), (0.33, 0.44, 0.16)
    s = Sheet([v * 0.6 for v in base])
    for layer in range(2):
        dark, stems = 0.68 + 0.32 * layer, []
        main = twig(s, r, (0.5 + r.uniform(-0.05, 0.05), 0.02), math.pi / 2 + r.uniform(-0.15, 0.15), 0.86, r.uniform(-0.4, 0.4), 0.012, (0.23, 0.17, 0.11))
        stems.append((main, 0.45))
        for k in range(10):
            x, y, a, e = main[2 + k]
            if r.random() < 0.22:
                continue
            side = 1 if (k + layer) % 2 else -1
            stems.append((twig(s, r, (x, y), a + side * r.uniform(0.65, 1.1), (0.50 - 0.28 * e) * r.uniform(0.6, 1.12), -side * r.uniform(0.1, 0.6), 0.007, (0.25, 0.19, 0.12)), 0.0))
        for pts, start in stems:
            for x, y, a, e in pts:
                if e < max(start, 0.12):
                    continue
                for side in (1, -1):
                    if r.random() < 0.36:
                        continue
                    ln = r.uniform(0.058, 0.092)
                    c = shade(base, r, 0.13, dark * (1.12 if e > 0.7 else 1.0), 0.05 if e > 0.7 else 0.0)
                    s.leaf(x + r.uniform(-0.008, 0.008), y + r.uniform(-0.008, 0.008), a + side * r.uniform(0.5, 1.25), ln, ln * r.uniform(0.42, 0.58), c, (r.gauss(0, 0.45), r.gauss(0, 0.45)), 0.28)
            x, y, a, _ = pts[-1]
            s.leaf(x, y, a, 0.085, 0.042, shade(base, r, 0.1, dark * 1.15, 0.08), (r.gauss(0, 0.4), r.gauss(0, 0.4)))
    for _ in range(flowers):                          # 철쭉: 다섯 잎 꽃
        x, y, a = 0.5 + r.gauss(0, 0.17), r.uniform(0.28, 0.9), r.uniform(0, 6)
        tint = r.uniform(0.85, 1.1)
        for k in range(5):
            s.leaf(x, y, a + math.tau * k / 5, 0.045, 0.038, (0.80 * tint, 0.34 * tint, 0.50 * tint), (r.gauss(0, 0.3), r.gauss(0, 0.3)), 0.1, rib=0.08)
        s.leaf(x - 0.006, y, a, 0.012, 0.012, (0.85, 0.65, 0.40), rib=0.0)
    return s.done()


def bloom(seed):
    return broad(seed, 42)


def needles(seed):
    """소나무 가지 끝: 사방으로 뻗은 바늘잎 뭉치"""
    r, base = random.Random(seed), (0.25, 0.35, 0.17)
    s = Sheet([v * 0.6 for v in base])
    spots = []
    for layer in range(2):
        main = twig(s, r, (0.5, 0.02), math.pi / 2 + r.uniform(-0.2, 0.2), 0.74, r.uniform(-0.4, 0.4), 0.022, (0.33, 0.23, 0.16))
        for k in range(8):
            x, y, a, e = main[min(13, 2 + int(k * 1.5))]
            if r.random() < 0.25:
                continue
            side = 1 if (k + layer) % 2 else -1
            pts = twig(s, r, (x, y), a + side * r.uniform(0.5, 1.1), (0.36 - 0.18 * e) * r.uniform(0.8, 1.2), side * -0.5, 0.013, (0.33, 0.23, 0.16))
            spots.append((layer, pts[-1]))
        spots.append((layer, main[-1]))
    for layer, (x, y, a, _) in sorted(spots, key=lambda q: q[0]):
        dark = 0.70 + 0.32 * layer
        for k in range(85):
            b = a + r.gauss(0, 0.95)
            ln = r.uniform(0.085, 0.150)
            back = r.uniform(0, 0.06)
            s.leaf(x - math.cos(a) * back, y - math.sin(a) * back, b, ln, 0.0052, shade(base, r, 0.20, dark * (0.8 + 0.4 * k / 95)), (math.cos(b) * 0.6, math.sin(b) * 0.6), 0.1, tip=0, rib=0.0)
    return s.done()


def feather(seed):
    """메타세쿼이아 가지: 깃털처럼 마주 달린 부드러운 잎"""
    r, base = random.Random(seed), (0.36, 0.48, 0.19)
    s = Sheet([v * 0.6 for v in base])
    for layer in range(2):
        dark = 0.70 + 0.30 * layer
        main = twig(s, r, (0.5, 0.01), math.pi / 2 + r.uniform(-0.06, 0.06), 0.94, r.uniform(-0.15, 0.15), 0.016, (0.36, 0.24, 0.16))
        for k in range(26):
            e = k / 26
            x, y, a, _ = main[min(13, int(e * 14))]
            x, y = x + math.cos(a) * 0.067 * (e * 14 % 1), y + math.sin(a) * 0.067 * (e * 14 % 1)
            side = 1 if (k + layer) % 2 else -1
            ln = (0.15 + 0.31 * math.sin(math.pi * min(1, e * 0.85 + 0.22))) * r.uniform(0.75, 1.1)
            pts = twig(s, r, (x, y), a + side * r.uniform(0.75, 1.1), ln, -side * r.uniform(0.2, 0.7), 0.005, (0.42, 0.40, 0.20))
            for (x0, y0, b, g), (x1, y1, *_ ) in zip(pts, pts[1:] + pts[-1:]):
                for m in range(2):
                    for w in (1, -1):
                        q = m / 2
                        s.leaf(x0 + (x1 - x0) * q, y0 + (y1 - y0) * q, b + w * r.uniform(0.75, 1.0), 0.047 * (1.05 - 0.55 * g) * r.uniform(0.85, 1.15), 0.0088, shade(base, r, 0.12, dark * (0.9 + 0.25 * g), 0.03), (r.gauss(0, 0.3), r.gauss(0, 0.3)), 0.2, rib=0.1)
    return s.done()


def cards(folder):
    os.makedirs(folder, exist_ok=True)
    for name, draw in (("Broad", broad), ("Pine", needles), ("Meta", feather), ("Bloom", bloom)):
        n = CELL * 2
        c, m = np.ones((n, n, 4), np.float32), np.ones((n, n, 4), np.float32)
        for k in range(4):
            rgb, a, nn = draw(100 + k)
            v = slice(CELL * (k // 2), CELL * (k // 2 + 1)), slice(CELL * (k % 2), CELL * (k % 2 + 1))
            edge = np.ones((CELL, CELL, 1), np.float32)           # 칸 끝은 비워 옆 칸이 비치지 않게
            edge[:4] = edge[-4:] = edge[:, :4] = edge[:, -4:] = 0
            c[v] = np.dstack([np.clip(rgb, 0, 1), np.clip(a, 0, 1) * edge])
            m[v][..., :3] = nn * np.array([0.5, -0.5, 0.5]) + 0.5
        for suffix, data in (("C", c), ("N", m)):
            img = bpy.data.images.new(f"T_Card{name}_{suffix}", n, n, alpha=suffix == "C", is_data=suffix == "N")
            img.alpha_mode = "CHANNEL_PACKED"
            img.pixels.foreach_set(data.ravel())              # 블렌더 그림은 아래 줄부터
            img.filepath_raw = os.path.join(folder, img.name + ".png")
            img.file_format = "PNG"
            img.save()
        print("잎 그림", name, "채움", round(float(c[..., 3].mean()), 2), flush=True)


# --- 나무 ---
class Tree:
    def __init__(self, name, kind, lod, seed):
        self.name, self.kind, self.lod, self.r = name, kind, lod, random.Random(seed)
        self.v, self.f, self.uv, self.n, self.ao, self.m = [], [], [], [], [], []

    def tube(self, pts, w0, w1, sides):
        """끝으로 갈수록 가는 둥근 가지"""
        if self.lod > 1:                              # 멀면 줄기만 남긴다
            if w0 < 0.15:
                return
            pts = [pts[0], pts[len(pts) // 2], pts[-1]] if len(pts) > 2 else pts
        sides = max(3, sides - 2 * self.lod)
        rings = []
        for i, p in enumerate(pts):
            d = (Vector(pts[min(i + 1, len(pts) - 1)]) - Vector(pts[max(i - 1, 0)])).normalized()
            u = d.orthogonal().normalized() if i == 0 else (u - d * u.dot(d)).normalized()
            w, t = d.cross(u), i / (len(pts) - 1)
            q = w0 + (w1 - w0) * t
            rings.append([(Vector(p) + (u * math.cos(a) + w * math.sin(a)) * q, u * math.cos(a) + w * math.sin(a), k, t) for k in range(sides + 1) for a in [math.tau * k / sides]])
        long = sum((Vector(b) - Vector(a)).length for a, b in zip(pts, pts[1:]))
        for a, b in zip(rings, rings[1:]):
            for k in range(sides):
                q = (a[k], a[k + 1], b[k + 1], b[k])
                self.face([v[0] for v in q], [(v[2] / sides * w0 * 6.3, v[3] * long) for v in q], [v[1] for v in q], [0.35 + 0.35 * max(0.0, 1 - v[0].z / 4) for v in q], 1)

    def face(self, pts, uv, normals, ao, mat):
        n = len(self.v)
        self.v += [tuple(p) for p in pts]
        self.f.append(tuple(range(n, n + len(pts))))
        self.uv += uv
        self.n += [tuple(Vector(k).normalized()) for k in normals]
        self.ao += ao
        self.m.append(mat)

    def card(self, root, way, side, size, wide, soft, dark, droop=0.18):
        """root 에서 way 로 뻗은 잎 조각. 가운데가 꺾여 납작해 보이지 않는다. soft(p) 는 부드러운 법선"""
        way, cell = way.normalized(), self.r.randrange(4)
        side = (side - way * side.dot(way)).normalized()
        out = way.cross(side)
        cu, cv, flip = (cell % 2) * 0.5, (cell // 2) * 0.5, self.r.random() < 0.5
        steps = 2 if self.lod < 2 else 1
        rows = []
        for i in range(steps + 1):
            t = i / steps
            c = root + way * size * t + Vector((0, 0, -droop * size * t * t))
            row = []
            for e in (-1, 0, 1) if self.lod == 0 else (-1, 1):
                row.append((c + side * wide / 2 * e - out * wide * 0.12 * abs(e), (cu + 0.25 + 0.246 * (-e if flip else e), cv + 0.004 + 0.492 * t)))
            rows.append(row)
        for a, b in zip(rows, rows[1:]):
            for k in range(len(a) - 1):
                q = (a[k], a[k + 1], b[k + 1], b[k])
                self.face([v[0] for v in q], [v[1] for v in q], [soft(v[0]) for v in q], [dark(v[0]) for v in q], 0)

    def object(self, folder=None):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata(self.v, [], self.f)
        for s in (f"lancard{self.kind}_FFFFFF", f"lanbark{self.kind}_{BARK[self.kind]}"):
            mat = bpy.data.materials.get(s) or bpy.data.materials.new(s)
            mat.use_nodes = True
            b = mat.node_tree.nodes["Principled BSDF"]
            b.inputs["Roughness"].default_value = 0.8
            rgb = [int(s[-6:][i:i + 2], 16) / 255 for i in (0, 2, 4)]
            b.inputs["Base Color"].default_value = (*(c ** 2.2 for c in rgb), 1)
            if folder and "card" in s and not mat.get("drawn"):   # 미리보기: 그림을 입힌다
                t = mat.node_tree.nodes.new("ShaderNodeTexImage")
                t.image = bpy.data.images.load(os.path.join(folder, f"T_Card{self.kind}_C.png"))
                mat.node_tree.links.new(t.outputs["Color"], b.inputs["Base Color"])
                cut = mat.node_tree.nodes.new("ShaderNodeMath")
                cut.operation, cut.inputs[1].default_value = "GREATER_THAN", 0.4
                mat.node_tree.links.new(t.outputs["Alpha"], cut.inputs[0])
                mat.node_tree.links.new(cut.outputs[0], b.inputs["Alpha"])
                nt = mat.node_tree
                geo, sign, scale, thin, mix = (nt.nodes.new(k) for k in ("ShaderNodeNewGeometry", "ShaderNodeMath", "ShaderNodeVectorMath", "ShaderNodeBsdfTranslucent", "ShaderNodeMixShader"))
                clear, pick = nt.nodes.new("ShaderNodeBsdfTransparent"), nt.nodes.new("ShaderNodeMixShader")
                sign.operation, sign.inputs[1].default_value, sign.inputs[2].default_value = "MULTIPLY_ADD", -2.0, 1.0
                scale.operation, mix.inputs[0].default_value = "SCALE", 0.40
                nt.links.new(geo.outputs["Backfacing"], sign.inputs[0])
                nt.links.new(geo.outputs["Normal"], scale.inputs[0])
                nt.links.new(sign.outputs[0], scale.inputs["Scale"])
                nt.links.new(scale.outputs[0], b.inputs["Normal"])
                nt.links.new(t.outputs["Color"], thin.inputs["Color"])
                nt.links.new(b.outputs[0], mix.inputs[1])
                nt.links.new(thin.outputs[0], mix.inputs[2])
                nt.links.remove(b.inputs["Alpha"].links[0])
                nt.links.new(cut.outputs[0], pick.inputs[0])
                nt.links.new(clear.outputs[0], pick.inputs[1])
                nt.links.new(mix.outputs[0], pick.inputs[2])
                nt.links.new(pick.outputs[0], nt.nodes["Material Output"].inputs[0])
                mat["drawn"] = True
            me.materials.append(mat)
        me.polygons.foreach_set("material_index", self.m)
        uv, ao = me.uv_layers.new(name="UVMap").data, me.color_attributes.new("AO", "FLOAT_COLOR", "CORNER").data
        for i, (p, k) in enumerate(zip(self.uv, self.ao)):
            uv[i].uv, ao[i].color = p, (k, k, k, 1)
        me.normals_split_custom_set(self.n)
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.collection.objects.link(ob)
        print("나무", self.name, "면", len(self.f), flush=True)
        return ob


def ball(r):
    z, a = r.uniform(-1, 1), r.uniform(0, math.tau)
    q = math.sqrt(1 - z * z)
    return Vector((q * math.cos(a), q * math.sin(a), z))


def curve(a, b, sag, r, n=5):
    a, b = Vector(a), Vector(b)
    j = ball(r) * (b - a).length * 0.06
    return [a.lerp(b, i / n) + (Vector((0, 0, sag)) + j) * math.sin(math.pi * i / n) for i in range(n + 1)]


def broadleaf(name, lod, seed):
    """둥글고 성긴 데가 있는 활엽수. 키 9.5m"""
    t = Tree(name, "Broad", lod, seed)
    r, mid = random.Random(seed), Vector((0, 0, 5.9))
    top = Vector((r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 2.5))
    t.tube([(0, 0, -0.3), (0.03, 0.02, 0.25), top * 0.55, top], 0.30, 0.19, 9)
    lobes = []
    for i in range(13):                               # 가지 끝의 잎 뭉치: 높이와 크기가 제각각
        h = (i + 0.5) / 13
        a, q = 2.39996 * i + r.uniform(-0.35, 0.35), 2.35 * math.sin(math.pi * (0.17 + 0.70 * h)) ** 0.8 * r.uniform(0.78, 1.15)
        lobes.append((Vector((q * math.cos(a), q * math.sin(a), 3.0 + 5.6 * h + r.uniform(-0.3, 0.3))), r.uniform(0.95, 1.45) * (1.0 if h < 0.8 else 0.85)))
    lobes.append((Vector((0, 0, 6.3)), 1.5))
    for c, w in lobes[:13]:
        fork = top.lerp(Vector((0, 0, 6.5)), max(0.0, min(0.8, (c.z - 4.2) / 5)))
        t.tube(curve(fork, c, 0.25, r), 0.085, 0.022, 6)
        if lod == 0:
            for _ in range(3):
                t.tube(curve(fork.lerp(c, 0.6), c + ball(r) * w * 0.75, 0.1, r, 3), 0.03, 0.008, 4)
    t.tube([top, top.lerp(Vector((0, 0, 7.8)), 0.5) + Vector((0.1, -0.08, 0)), (0, 0, 7.8)], 0.17, 0.03, 7)
    soft = None
    count, size = ((1050, 1.0), (360, 1.5), (100, 2.5), (34, 3.9))[lod]
    total = sum(w * w for _, w in lobes)
    for c, w in lobes:
        soft = lambda p, c=c: (p - c).normalized() * 0.55 + (p - mid).normalized() * 0.6 + Vector((0, 0, 0.18))
        dark = lambda p, c=c, w=w: max(0.34, min(1.0, 0.34 + 0.46 * min(1.0, (Vector((p.x, p.y, (p.z - 5.9) * 0.75))).length / 3.1) + 0.26 * min(1.0, max(0.0, (p - c).length / w - 0.3)) + 0.10 * (p.z - 5.9) / 3))
        for _ in range(round(count * w * w / total)):
            d = ball(t.r)
            if d.z < -0.5 and t.r.random() < 0.6:
                d.z = -d.z
            root = c + d * w * t.r.uniform(0.05, 0.62)
            way = d + ball(t.r) * 0.65 + Vector((0, 0, 0.15))
            s = size * t.r.uniform(0.6, 1.2)
            t.card(root - way.normalized() * s * 0.2, way, ball(t.r), s, s * 0.95, soft, dark)
    return t


def redpine(name, lod, seed):
    """구불구불한 붉은 줄기 위에 납작한 잎 층이 얹힌 소나무. 키 9.5m"""
    t = Tree(name, "Pine", lod, seed)
    r = random.Random(seed)
    stem = [Vector((0.22 * math.sin(1.1 * k + 0.4) * min(1, k / 2), 0.20 * math.sin(0.8 * k) * min(1, k / 2), -0.3 + 1.1 * k)) for k in range(9)]
    t.tube(stem, 0.24, 0.07, 8)
    pads = [(stem[-1] + Vector((0, 0, 0.35)), 1.25)]
    for i in range(12):
        h = (i + 0.5) / 12
        z = 4.3 + 4.2 * h
        a, q = 2.39996 * i + r.uniform(-0.4, 0.4), (2.5 - 1.55 * h) * r.uniform(0.65, 1.1)
        k = min(7.99, (z - 0.4 + 0.3) / 1.1)
        base = stem[int(k)].lerp(stem[int(k) + 1], k % 1)
        c = base + Vector((q * math.cos(a), q * math.sin(a), 0.35))
        pads.append((c, r.uniform(0.85, 1.25) * (1.1 - 0.25 * h)))
        t.tube(curve(base, c, -0.12, r), 0.07, 0.018, 5)
        if lod == 0:
            for _ in range(4):
                t.tube(curve(base.lerp(c, 0.55), c + Vector((r.uniform(-1, 1), r.uniform(-1, 1), 0.15)) * 0.8, 0.05, r, 3), 0.022, 0.007, 4)
    count, size = ((850, 0.85), (300, 1.25), (90, 2.0), (30, 3.1))[lod]
    total = sum(w * w for _, w in pads)
    for c, w in pads:
        soft = lambda p, c=c: Vector(((p.x - c.x) * 0.7, (p.y - c.y) * 0.7, (p.z - c.z) * 0.9 + 0.55))
        dark = lambda p, c=c, w=w: max(0.32, min(1.0, 0.72 + 0.75 * (p.z - c.z) / w + 0.12 * math.hypot(p.x - c.x, p.y - c.y) / w))
        for _ in range(round(count * w * w / total)):
            a, q = t.r.uniform(0, math.tau), w * math.sqrt(t.r.random()) * 0.75
            o = Vector((math.cos(a), math.sin(a), 0))
            s = size * t.r.uniform(0.75, 1.15)
            way = o * t.r.uniform(0.3, 1.0) + Vector((0, 0, t.r.uniform(0.15, 0.9))) + ball(t.r) * 0.3
            t.card(c + o * q + Vector((0, 0, t.r.uniform(-0.12, 0.18) - s * 0.15)), way, ball(t.r), s, s, soft, dark, 0.05)
    return t


def metasequoia(name, lod, seed):
    """곧은 줄기에 부드러운 깃털 잎이 원뿔로 모인 메타세쿼이아. 키 10m"""
    t = Tree(name, "Meta", lod, seed)
    r = random.Random(seed)
    t.tube([(0, 0, -0.3), (0, 0, 0.5), (0.04, 0, 5), (0, 0, 9.6)], 0.27, 0.03, 8)
    layers, around, big = ((36, 11, 1.0), (22, 9, 1.25), (17, 8, 1.6), (9, 5, 2.4))[lod]
    soft = lambda p: Vector((p.x, p.y, 0.55))
    for k in range(layers):
        h = k / (layers - 1)
        z = 1.3 + 8.35 * h
        wide = (1.85 * (1 - h) ** 0.72 + 0.22) * r.uniform(0.82, 1.12)
        dark = lambda p, wide=wide: max(0.30, min(1.0, 0.34 + 0.66 * math.hypot(p.x, p.y) / wide))
        for i in range(around):
            a = math.tau * (i + r.uniform(-0.35, 0.35)) / around + k * 1.3
            q = wide * r.uniform(0.72, 1.18)
            o = Vector((math.cos(a), math.sin(a), 0))
            rise = 0.40 + 0.5 * h + r.uniform(-0.12, 0.12)
            if lod == 0 and i % 2 == 0:
                t.tube([Vector((0, 0, z)), Vector((0, 0, z)) + (o + Vector((0, 0, rise))) * q * 0.7], 0.028, 0.008, 4)
            for e in ((0.10, 0.9), (0.42, 0.62))[:1 if lod > 1 else 2]:
                flat = Vector((-o.y, o.x, 0)) + Vector((0, 0, r.uniform(-1.4, 1.4)))
                t.card(Vector((0, 0, z)) + (o + Vector((0, 0, rise))) * q * e[0], o + Vector((0, 0, rise)) + ball(r) * 0.15, flat, q * e[1] + 0.22, (0.50 * q + 0.35) * big * (0.9 if e[0] < 0.2 else 0.75), soft, dark, 0.28)
    return t


def shrub(name, kind, lod, seed):
    """손질한 낮은 떨기나무. 키 1m, 지름 2m"""
    t = Tree(name, kind, lod, seed)
    count, size = ((170, 0.52), (70, 0.80), (26, 1.2), (10, 1.7))[lod]
    soft = lambda p: Vector((p.x, p.y, p.z + 0.25))
    dark = lambda p: max(0.30, min(1.0, 0.30 + 0.75 * math.sqrt((p.x * p.x + p.y * p.y) * 0.8 + p.z * p.z)))
    for _ in range(count):
        d = ball(t.r)
        d.z = abs(d.z)
        root = Vector((d.x * 0.80, d.y * 0.80, d.z * 0.62)) * t.r.uniform(0.45, 0.95)
        s = size * t.r.uniform(0.7, 1.15)
        way = d + ball(t.r) * 0.5 + Vector((0, 0, 0.35))
        t.card(root - way.normalized() * s * 0.2, way, ball(t.r), s, s * 0.9, soft, dark, 0.08)
    return t


def all_trees(folder=None):
    out = []
    for lod in range(4):
        tail = f"_LOD{lod}" if lod else ""
        out += [broadleaf("SM_Leafy" + tail, lod, 11).object(folder), broadleaf("SM_LeafyB" + tail, lod, 29).object(folder),
                redpine("SM_Redpine" + tail, lod, 5).object(folder), metasequoia("SM_Pine" + tail, lod, 7).object(folder),
                shrub("SM_Shrub" + tail, "Broad", lod, 3).object(folder), shrub("SM_Bloom" + tail, "Bloom", lod, 4).object(folder)]
    return out
