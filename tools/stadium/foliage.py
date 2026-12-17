"""사직 주변의 나무. 잎이 그려진 얇은 판을 겹쳐 만든다. 잎 그림도 여기서 계산으로 그린다 (사진이나 다른 게임의 파일을 쓰지 않는다).

  blender -b --factory-startup --python tools/stadium/foliage.py -- <출력 폴더> [미리보기.png]

T_SajLeaf: 네 칸. 위 왼쪽·오른쪽 활엽수 가지, 아래 왼쪽 소나무, 아래 오른쪽 메타세쿼이아. RGB 는 색에 곱하는 밝기, A 는 잎의 모양.
"""
import math
import os
import random
import sys

import bpy
import numpy as np

KINDS = ("SM_SajTree0", "SM_SajTree1", "SM_SajTree2", "SM_SajTree3")   # 느티나무 꼴, 벚나무 꼴, 소나무, 메타세쿼이아
COLOR = {"SM_SajTree0": "36462E", "SM_SajTree1": "3C4A2E", "SM_SajTree2": "2C3B2D", "SM_SajTree3": "2F452F"}
SIZE = 1024


def paint(path):
    half, rng = SIZE // 2, np.random.default_rng(31)
    sheet = np.zeros((SIZE, SIZE, 4), np.float32)
    sheet[..., :3] = (0.62, 0.64, 0.52)                                # 잎 가장자리에 검은 테가 생기지 않게 잎 색에서 시작한다

    def stroke(cell, a, b, w0, w1, rgb, leaf=False):
        """a 에서 b 로 가는 잎(가운데가 볼록) 또는 가지"""
        (x0, y0), (x1, y1) = a, b
        n, pad = math.hypot(x1 - x0, y1 - y0) or 1e-6, max(w0, w1) + 2
        u0, u1 = int(max(0, min(x0, x1) - pad)), int(min(half, max(x0, x1) + pad))
        v0, v1 = int(max(0, min(y0, y1) - pad)), int(min(half, max(y0, y1) + pad))
        if u1 <= u0 or v1 <= v0:
            return
        gx, gy = np.meshgrid(np.arange(u0, u1) + 0.5, np.arange(v0, v1) + 0.5)
        t = ((gx - x0) * (x1 - x0) + (gy - y0) * (y1 - y0)) / n ** 2
        side = ((gx - x0) * (y1 - y0) - (gy - y0) * (x1 - x0)) / n
        tc = np.clip(t, 0, 1)
        wide = w0 * np.sin(math.pi * tc ** 0.8) ** 0.75 if leaf else w0 + (w1 - w0) * tc
        cover = np.clip(wide - np.abs(side) + 0.5, 0, 1) * ((t > 0) & (t < 1))
        tone = (1.0 + 0.16 * np.sign(side) - 0.22 * np.exp(-(side / 1.1) ** 2)) if leaf else np.ones_like(side)   # 잎맥과 양쪽의 밝기 차이
        part = cell[v0:v1, u0:u1]
        for k in range(3):
            part[..., k] = part[..., k] * (1 - cover) + rgb[k] * tone * cover
        part[..., 3] = np.maximum(part[..., 3], cover)

    mid = half / 2
    for index in range(4):
        cell = sheet[(index // 2) * half:(index // 2) * half + half, (index % 2) * half:(index % 2) * half + half]
        bark = (0.30, 0.22, 0.16)
        if index < 2:
            tips = []
            for k in range(13 if index == 0 else 10):
                a = math.tau * k / (13 if index == 0 else 10) + rng.uniform(-0.2, 0.2)
                r = mid * rng.uniform(0.62, 0.90)
                tip = (mid + r * math.cos(a), mid + r * math.sin(a))
                stroke(cell, (mid, mid), tip, 2.6, 0.8, bark)
                tips += [(mid + (tip[0] - mid) * t, mid + (tip[1] - mid) * t, a) for t in np.linspace(0.15, 1.0, 9)]
            marks = []
            for x, y, a in tips:
                for _ in range(6 if index == 0 else 5):
                    marks.append((x + rng.normal(0, 13), y + rng.normal(0, 13), a + rng.normal(0, 0.95)))
            rng.shuffle(marks)
            for i, (x, y, a) in enumerate(marks):
                n = rng.uniform(22, 36) if index == 0 else rng.uniform(26, 44)
                lit = 0.42 + 0.58 * (i / len(marks)) ** 0.8 * rng.uniform(0.75, 1.15)       # 나중에 그린 잎이 위에 있고 밝다
                hue = rng.uniform(-0.09, 0.11)
                stroke(cell, (x, y), (x + n * math.cos(a), y + n * math.sin(a)), n * (0.27 if index == 0 else 0.22), 0, (lit * (1 + hue), lit, lit * (0.86 - hue)), True)
        elif index == 2:                                              # 소나무: 부챗살로 퍼진 바늘잎 다발
            for k in range(58):
                a, r = rng.uniform(0, math.tau), mid * 0.80 * math.sqrt(rng.uniform(0, 1))
                x, y = mid + r * math.cos(a), mid + r * math.sin(a)
                stroke(cell, (mid, mid), (x, y), 2.4, 1.2, bark)
                lit = 0.45 + 0.55 * k / 58
                for _ in range(46):
                    b, n = rng.uniform(0, math.tau), rng.uniform(26, 46)
                    q = lit * rng.uniform(0.7, 1.15)
                    stroke(cell, (x, y), (x + n * math.cos(b), y + n * math.sin(b)), 1.7, 0.7, (q * 0.95, q, q * 0.86))
        else:                                                         # 메타세쿼이아: 깃털처럼 마주 난 잎
            for k in range(17):
                y0 = half * (0.06 + 0.88 * k / 16)
                a = rng.uniform(-0.22, 0.22)
                n, x0 = half * rng.uniform(0.72, 0.94), half * 0.03
                lit = rng.uniform(0.55, 1.0)
                stroke(cell, (x0, y0), (x0 + n * math.cos(a), y0 + n * math.sin(a)), 2.0, 0.8, bark)
                for t in np.linspace(0.05, 1.0, 46):
                    x, y = x0 + n * t * math.cos(a), y0 + n * t * math.sin(a)
                    for s in (-1, 1):
                        m = 36 * (1 - 0.50 * t) * rng.uniform(0.8, 1.15)
                        q = lit * rng.uniform(0.8, 1.12)
                        stroke(cell, (x, y), (x + m * math.cos(a + s * 1.0), y + m * math.sin(a + s * 1.0)), 4.4, 0, (q * 0.97, q, q * 0.82), True)
        hole = cell[..., 3] < 0.02                                    # 빈 곳의 색은 평균으로: 작게 줄였을 때 검은 테가 생기지 않는다
        for k in range(3):
            cell[..., k][hole] = cell[..., k][~hole].mean()
    sheet[..., :3] = np.clip(sheet[..., :3], 0, 1)
    img = bpy.data.images.new("T_SajLeaf", SIZE, SIZE, alpha=True)
    img.alpha_mode = "CHANNEL_PACKED"
    img.pixels.foreach_set(sheet[::-1].ravel())
    img.filepath_raw, img.file_format = path, "PNG"
    img.save()
    return img


class Tree:
    def __init__(self, name, seed):
        self.name, self.rnd = name, random.Random(seed)
        self.v, self.f, self.uv, self.nor, self.ao, self.mat = [], [], [], [], [], []

    def tube(self, pts, seg):
        for (a, ra), (b, rb) in zip(pts, pts[1:]):
            for i in range(seg):
                t0, t1 = math.tau * i / seg, math.tau * (i + 1) / seg
                n = len(self.v)
                for p, r, t in ((a, ra, t0), (a, ra, t1), (b, rb, t1), (b, rb, t0)):
                    self.v.append((p[0] + r * math.cos(t), p[1] + r * math.sin(t), p[2]))
                    self.nor.append((math.cos(t), math.sin(t), 0.0))
                    self.uv.append((t / math.tau, p[2]))
                    self.ao.append(0.75)
                self.f.append((n, n + 1, n + 2, n + 3))
                self.mat.append(1)

    def card(self, at, u, w, cell, out, shade):
        """가운데 at, 반쪽 벡터 u·w 인 판. 앞뒤 두 장을 같은 노멀로 넣어, 어느 쪽에서 보아도 나무 바깥쪽을 향한 빛을 받는다"""
        cu, cv = (cell % 2) * 0.5, 0.5 - (cell // 2) * 0.5
        for flip in (False, True):
            n = len(self.v)
            for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p = tuple(at[k] + a * u[k] + b * w[k] for k in range(3))
                self.v.append(p)
                self.nor.append(out(p))
                self.uv.append((cu + 0.25 + a * 0.247, cv + 0.25 + b * 0.247))
                self.ao.append(shade(p))
            self.f.append((n, n + 3, n + 2, n + 1) if flip else (n, n + 1, n + 2, n + 3))
            self.mat.append(0)

    def spin(self, size, flat=0.0):
        """아무렇게나 기운 두 축. flat 이 크면 눕는다"""
        r = self.rnd
        a, b, c = r.uniform(0, math.tau), r.uniform(-1, 1) * (1 - flat), r.uniform(0, math.tau)
        s = math.sqrt(1 - b * b)
        u = (s * math.cos(a), s * math.sin(a), b)
        h = (-math.sin(a), math.cos(a), 0.0)
        g = (u[1] * h[2] - u[2] * h[1], u[2] * h[0] - u[0] * h[2], u[0] * h[1] - u[1] * h[0])
        w = tuple(h[k] * math.cos(c) + g[k] * math.sin(c) for k in range(3))
        if flat:
            w = (w[0], w[1], w[2] * (1 - flat))
        return tuple(k * size / 2 for k in u), tuple(k * size / 2 for k in w)

    def build(self):
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([(x, -y, z) for x, y, z in self.v], [], [f[::-1] for f in self.f])
        base = self.name.split("_LOD")[0]
        for key, rgb in (("sajleaf" + base[-1], COLOR[base]), ("sajtrunk", "4A3F35")):
            n = f"{key}_{rgb}"
            me.materials.append(bpy.data.materials.get(n) or bpy.data.materials.new(n))
        me.polygons.foreach_set("material_index", self.mat)
        uv = me.uv_layers.new(name="UVMap").data
        ao = me.color_attributes.new("AO", "FLOAT_COLOR", "CORNER").data
        nor = []
        for loop in me.loops:
            i = loop.vertex_index
            uv[loop.index].uv = self.uv[i]
            k = self.ao[i]
            ao[loop.index].color = (k, k, k, 1)
            nor.append((self.nor[i][0], -self.nor[i][1], self.nor[i][2]))
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.normals_split_custom_set(nor)
        me.update()
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.collection.objects.link(ob)
        return ob


def unit(v):
    n = math.sqrt(sum(k * k for k in v)) or 1
    return tuple(k / n for k in v)


def broad(name, lod, seed, wide, high, low):
    """활엽수: 가지 끝마다 잎 뭉치. 뭉치마다 조금씩 튀어나와 윤곽이 울퉁불퉁하다"""
    t, shape = Tree(name, seed), random.Random(seed)
    t.tube([((0, 0, -0.5), 0.30), ((0.08, 0.05, low * 0.8), 0.21), ((0.0, 0.1, low + (high - low) * 0.55), 0.10)], 8 if lod == 0 else 4)
    middle = (0, 0, low + (high - low) * 0.42)
    clumps = []
    for k in range(34):                                               # 세 단계 모두 같은 뭉치 자리를 쓴다: 거리가 바뀌어도 윤곽이 튀지 않는다
        h, a = (k + 0.5) / 34, 2.39996 * k + shape.uniform(-0.3, 0.3)
        r = wide * math.sin(math.pi * (0.20 + 0.72 * h)) ** 0.8 * math.sqrt(shape.uniform(0.35, 1.0))
        clumps.append(((r * math.cos(a), r * math.sin(a), low + 0.4 + (high - low - 1.0) * h + shape.uniform(-0.4, 0.4)), shape.uniform(0.9, 1.45)))
    if lod == 0:
        for c, _ in clumps[::3]:
            t.tube([((0.03, 0.05, max(low * 0.7, c[2] - 2.6)), 0.085), ((c[0] * 0.55, c[1] * 0.55, c[2] - 0.9), 0.055), ((c[0] * 0.9, c[1] * 0.9, c[2]), 0.02)], 4)
    for i, (c, r) in enumerate(clumps):
        def out(p, c=c):
            a, b = unit([p[k] - middle[k] for k in range(3)]), unit([p[k] - c[k] for k in range(3)])
            return unit((a[0] * 0.65 + b[0] * 0.45, a[1] * 0.65 + b[1] * 0.45, a[2] * 0.65 + b[2] * 0.45 + 0.18))
        def shade(p, c=c, r=r):                                       # 안쪽과 밑은 어둡다
            far = math.dist((p[0], p[1], 0), (0, 0, 0)) / wide
            return max(0.30, min(1.0, 0.36 + 0.30 * min(1.0, far) + 0.34 * (p[2] - low) / (high - low) + 0.16 * (p[2] - c[2]) / r))
        for _ in range((8, 4, 1)[lod]):
            d = unit([t.rnd.gauss(0, 1) for _ in range(3)])
            at = tuple(c[k] + d[k] * r * (0.62, 0.45, 0.1)[lod] * t.rnd.uniform(0.5, 1) for k in range(3))
            t.card(at, *t.spin((1.75, 2.6, 3.7)[lod] * t.rnd.uniform(0.85, 1.15)), t.rnd.randrange(2), out, shade)
    return t.build()


def pine(name, lod, seed):
    """소나무: 굽은 줄기에 납작한 잎 층이 얹힌다"""
    t, shape = Tree(name, seed), random.Random(seed)
    t.tube([((0, 0, -0.5), 0.19), ((0.35, 0.1, 3.0), 0.15), ((0.1, 0.35, 6.0), 0.10), ((0.3, 0.1, 9.0), 0.06)], 7 if lod == 0 else 4)
    for k in range(24):
        h, a = k / 23, 2.39996 * k + shape.uniform(-0.4, 0.4)
        r = 2.7 * (1 - h) ** 0.55 * shape.uniform(0.35, 1.0)
        c = (0.2 + r * math.cos(a), 0.2 + r * math.sin(a), 3.2 + 6.3 * h)
        if lod == 0:
            t.tube([((0.2, 0.2, c[2] - 0.5), 0.07), ((c[0], c[1], c[2]), 0.025)], 4)
        out = lambda p, c=c: unit((0.5 * (p[0] - 0.2) / 2.7 + 0.3 * (p[0] - c[0]), 0.5 * (p[1] - 0.2) / 2.7 + 0.3 * (p[1] - c[1]), 0.75 + 0.5 * (p[2] - c[2])))
        shade = lambda p, c=c: max(0.35, min(1.0, 0.62 + 0.32 * (p[2] - c[2]) + 0.25 * (p[2] - 3) / 7))
        for _ in range((9, 3, 1)[lod]):
            at = (c[0] + t.rnd.gauss(0, 0.5), c[1] + t.rnd.gauss(0, 0.5), c[2] + t.rnd.uniform(-0.15, 0.45))
            t.card(at, *t.spin((1.7, 2.6, 3.8)[lod] * t.rnd.uniform(0.85, 1.15), 0.45), 2, out, shade)
    return t.build()


def redwood(name, lod, seed):
    """메타세쿼이아: 곧은 줄기에서 위로 갈수록 짧아지는 가지. 높이 10m 로 만들고 자리마다 키운다"""
    t = Tree(name, seed)
    t.tube([((0, 0, -0.3), 0.17), ((0, 0, 5.0), 0.10), ((0, 0, 9.8), 0.02)], 7 if lod == 0 else 4)
    rows = (32, 18, 12)[lod]
    for k in range(rows):
        h = k / (rows - 1)
        z, r = 0.9 + 8.7 * h, 2.15 * (1 - h) ** 0.72 + 0.22
        for i in range((9, 6, 4)[lod]):
            a = 2.39996 * k + math.tau * i / (9, 6, 4)[lod] + t.rnd.uniform(-0.2, 0.2)
            q, up = r * t.rnd.uniform(0.75, 1.1), t.rnd.uniform(0.05, 0.35)
            c, s = math.cos(a), math.sin(a)
            u = (c * q / 2, s * q / 2, up * q / 2)
            roll, w = t.rnd.uniform(-0.9, 0.9), max(0.36, q * 0.50) * (1.0, 1.4, 1.8)[lod]
            side = (-s * math.cos(roll) * w, c * math.cos(roll) * w, math.sin(roll) * w)
            out = lambda p, c=c, s=s: unit((c * 0.8, s * 0.8, 0.45))
            shade = lambda p, r=r: max(0.28, min(1.0, 0.34 + 0.62 * math.hypot(p[0], p[1]) / r * 0.8 + 0.1 * p[2] / 10))
            t.card((u[0], u[1], z + u[2]), u, side, 3, out, shade)
    return t.build()


def all_trees():
    out = []
    for lod in range(3):
        tail = f"_LOD{lod}" if lod else ""
        out += [broad(KINDS[0] + tail, lod, 11, 3.2, 9.6, 2.5), broad(KINDS[1] + tail, lod, 23, 3.7, 8.2, 1.9), pine(KINDS[2] + tail, lod, 5), redwood(KINDS[3] + tail, lod, 9)]
    return out


def look(img):
    """미리보기용 재질"""
    for m in bpy.data.materials:
        key, _, rgb = m.name.partition("_")
        if not key.startswith(("sajleaf", "sajtrunk")) or not rgb:
            continue
        lin = [(int(rgb[i:i + 2], 16) / 255) ** 2.2 for i in (0, 2, 4)]
        m.use_nodes = True
        nt = m.node_tree
        b = nt.nodes["Principled BSDF"]
        b.inputs["Roughness"].default_value = 0.75
        b.inputs["Base Color"].default_value = (*lin, 1)
        if key == "sajtrunk":
            continue
        tex, mul, ao, mul2 = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeVectorMath"), nt.nodes.new("ShaderNodeVertexColor"), nt.nodes.new("ShaderNodeVectorMath")
        tex.image, ao.layer_name = img, "AO"
        mul.operation = mul2.operation = "MULTIPLY"
        mul.inputs[1].default_value = [2.2 * k for k in lin]
        nt.links.new(tex.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], mul2.inputs[0])
        nt.links.new(ao.outputs[0], mul2.inputs[1])
        nt.links.new(mul2.outputs[0], b.inputs["Base Color"])
        nt.links.new(tex.outputs[1], b.inputs["Alpha"])


def export(folder):
    paint(os.path.join(folder, "T_SajLeaf.png"))
    for ob in all_trees():
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(folder, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="OFF", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
        print(ob.name, "면", len(ob.data.polygons))


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:]
    os.makedirs(args[0], exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    img = paint(os.path.join(args[0], "T_SajLeaf.png"))
    obs = all_trees()
    for i, ob in enumerate(obs):
        ob.location = ((i // 4) * 0.0, -(i % 4) * 9.5 - (i // 4) * 40.0, 0)
        if i % 4 == 3:
            ob.scale = (1.25,) * 3
        print(ob.name, "면", len(ob.data.polygons))
    look(img)
    bpy.ops.mesh.primitive_plane_add(size=900, location=(0, 0, 0))
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.transparent_max_bounces = 24, True, 24
    scene.render.resolution_x, scene.render.resolution_y = 1500, 430
    scene.view_settings.view_transform = "Standard"
    w = scene.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.90, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 3.2, (math.radians(45), 0, math.radians(-60))
    scene.collection.objects.link(sun)
    cam = scene.camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    for k in range(3):
        cam.location, cam.rotation_euler, cam.data.lens = (-42, -14.2 - 40 * k, 5), (math.radians(90), 0, math.radians(-90)), 36
        scene.render.filepath = args[1].replace(".png", f"{k}.png")
        bpy.ops.render.render(write_still=True)
