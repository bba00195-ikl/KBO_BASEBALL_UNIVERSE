"""구장 모형을 만드는 공용 도구. 색표 COL 은 쓰는 쪽에서 채운다. (jamsil.py 의 Mesh 와 같은 내용)"""
import math
import os

import bpy

COL = {}
FONT = None


def font():
    global FONT
    if FONT is None:
        FONT = bpy.data.fonts.load(os.path.join(os.environ["WINDIR"], "Fonts", "malgunbd.ttf"))
    return FONT


class Mesh:
    def __init__(self, name):
        self.name, self.v, self.f, self.m, self.slots = name, [], [], [], []

    def quad(self, a, b, c, d, color):
        if color not in self.slots:
            self.slots.append(color)
        n = len(self.v)
        self.v += [a, b, c, d]
        self.f.append((n, n + 1, n + 2, n + 3))
        self.m.append(self.slots.index(color))

    def box(self, at, size, yaw, color, pitch_top=0.0):
        """가운데 at, 크기 size(앞뒤, 옆, 높이), yaw(라디안)."""
        c, s = math.cos(yaw), math.sin(yaw)
        x, y, z = (k / 2 for k in size)
        p = [(at[0] + (i * x) * c - (j * y) * s, at[1] + (i * x) * s + (j * y) * c, at[2] + k * z)
             for k in (-1, 1) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        for q in ((4, 5, 6, 7), (3, 2, 1, 0), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            self.quad(*(p[i] for i in q), color)

    def beam(self, a, b, w, color):
        """a 에서 b 까지 네모 막대."""
        d = [b[i] - a[i] for i in range(3)]
        n = math.sqrt(sum(k * k for k in d))
        d = [k / n for k in d]
        u = (-d[1], d[0], 0.0) if abs(d[2]) < 0.95 else (1.0, 0.0, 0.0)
        k = math.hypot(*u)
        u = [t / k * w / 2 for t in u]
        t = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
        ring = lambda p: [tuple(p[i] + s * u[i] + r * t[i] for i in range(3)) for s, r in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        A, B = ring(a), ring(b)
        for i in range(4):
            j = (i + 1) % 4
            self.quad(A[i], A[j], B[j], B[i], color)

    def text(self, body, at, normal, size, color):
        """at 을 가운데로, normal(수평각, 라디안) 쪽에서 읽히는 글자 면."""
        cu = bpy.data.curves.new("t", "FONT")
        cu.body, cu.size, cu.align_x, cu.align_y, cu.resolution_u, cu.font = body, size, "CENTER", "CENTER", 2, font()
        ob = bpy.data.objects.new("t", cu)
        bpy.context.collection.objects.link(ob)
        bpy.context.view_layer.update()
        me = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        if color not in self.slots:
            self.slots.append(color)
        # 보는 사람의 오른쪽: 좌표계가 왼손(+x 앞, +y 오른쪽)이라 normal 을 +90도 돌린 반대편
        ux, uy = math.sin(normal), -math.cos(normal)
        n = len(self.v)
        self.v += [(at[0] + ux * v.co.x, at[1] + uy * v.co.x, at[2] + v.co.y) for v in me.vertices]
        for f in me.polygons:
            self.f.append(tuple(n + i for i in f.vertices)[::-1])
            self.m.append(self.slots.index(color))
        bpy.data.objects.remove(ob)
        bpy.data.curves.remove(cu)

    def flat(self, body, at_, yaw, size, color):
        """바닥에 눕힌 글자. yaw 는 글자가 읽히는 방향(오른쪽)."""
        n = len(self.v)
        self.text(body, (0, 0, 0), 0.0, size, color)
        c, s = math.cos(yaw), math.sin(yaw)
        for i in range(n, len(self.v)):
            u, w = -self.v[i][1], self.v[i][2]                # 글자 안의 가로, 세로
            self.v[i] = (at_[0] + u * c + w * s, at_[1] + u * s - w * c, at_[2])

    def shade(self, me, reach=5.0, rays=20):
        """모서리와 계단 밑의 그늘을 꼭짓점에 굽는다. 그래픽 기능과 상관없이 늘 보인다."""
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        clear = [i for i, s in enumerate(self.slots) if s in ("clear", "net", "olyclear", "olyseam", "lanclear", "lanroof", "lanunder") or s.startswith("olyflag")]   # 그늘을 드리우지 않는 것: 유리, 그물, 얇은 이음매, 깃발
        co, polys = [v.co for v in me.vertices], [tuple(f.vertices) for f in me.polygons if f.material_index not in clear]
        for q in getattr(self, "shade_by", ()):               # 그늘만 드리우는 판 (따로 놓이는 의자)
            polys.append(tuple(range(len(co), len(co) + 4)))
            co += [Vector((x, -y, z)) for x, y, z in q]
        tree = BVHTree.FromPolygons(co, polys)
        dirs = []
        for i in range(rays):                                 # 반구에 고르게 (코사인 비중)
            t, r = 2.39996 * i, math.sqrt((i + 0.5) / rays)
            dirs.append((r * math.cos(t), r * math.sin(t), math.sqrt(1 - r * r)))
        out = me.color_attributes.new("AO", "FLOAT_COLOR", "CORNER").data
        plain = [i for i, s in enumerate(self.slots) if s.startswith("olyflag") or s == "olyseam" or s in getattr(self, "plain", ())]   # plain: 굽지 않는 색 (작은 곡면은 그늘이 얼룩진다)
        for f in me.polygons:
            if f.material_index in plain:                     # 얇은 천과 이음매는 굽지 않는다
                for li in f.loop_indices:
                    out[li].color = (1, 1, 1, 1)
                continue
            n = f.normal
            u = n.orthogonal().normalized()
            w = n.cross(u)
            world = [u * a + w * b + n * c for a, b, c in dirs]
            for li in f.loop_indices:
                p = me.vertices[me.loops[li].vertex_index].co
                p = p.lerp(f.center, min(0.25, 0.12 / max((f.center - p).length, 1e-3))) + n * 0.01
                dark = 0.0
                for d in world:
                    hit = tree.ray_cast(p, d, reach)[3]
                    if hit is not None:
                        dark += 1 - hit / reach
                k = 1 - getattr(self, "shade_depth", 0.80) * dark / rays
                out[li].color = (k, k, k, 1)

    def build(self):
        """블렌더 물체로 만든다. y 를 뒤집어 넣는다 (언리얼이 가져올 때 다시 뒤집힌다)."""
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([(x, -y, z) for x, y, z in self.v], [], [f[::-1] for f in self.f])
        for s in self.slots:
            name = f"{s}_{COL[s]}"
            mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
            rgb = [int(COL[s][i:i + 2], 16) / 255 for i in (0, 2, 4)]
            lin = [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in rgb]
            mat.diffuse_color = (*lin, 1)
            mat.use_nodes = True
            b = mat.node_tree.nodes.get("Principled BSDF")
            b.inputs["Base Color"].default_value = (*lin, 1)
            b.inputs["Roughness"].default_value = 0.8
            if s in getattr(self, "art_images", {}):
                pic = mat.node_tree.nodes.new("ShaderNodeTexImage")
                pic.image = bpy.data.images.load(self.art_images[s], check_existing=True)
                mat.node_tree.links.new(pic.outputs["Color"], b.inputs["Base Color"])
                mat.node_tree.links.new(pic.outputs["Alpha"], b.inputs["Alpha"])
            me.materials.append(mat)
        me.polygons.foreach_set("material_index", self.m)
        uv = me.uv_layers.new(name="UVMap").data
        art = getattr(self, "art_uv", {})
        for f in me.polygons:
            n = f.normal
            k = math.hypot(n.x, n.y)
            tx, ty = (-n.y / k, n.x / k) if k > 1e-6 else (1.0, 0.0)
            for li in f.loop_indices:
                i = me.loops[li].vertex_index
                if i in art:
                    uv[li].uv = art[i]
                    continue
                p = me.vertices[i].co
                uv[li].uv = (p.x, p.y) if abs(n.z) > 0.7 else (p.x * tx + p.y * ty, p.z)
        me.update()
        if self.name.endswith("Shell"):
            self.shade(me, rays=getattr(self, "rays", 20))
        if getattr(self, "soft", None):                       # 나무: 잎마다 튀지 않게 법선을 나무 둘레로 눕히고, 속과 밑을 어둡게
            center, inner = self.soft
            from mathutils import Vector
            out, ns = me.color_attributes.new("AO", "FLOAT_COLOR", "CORNER").data, [None] * len(me.loops)
            for f in me.polygons:
                for li in f.loop_indices:
                    p = me.vertices[me.loops[li].vertex_index].co
                    away, k = center(p.x, p.y, p.z)
                    ns[li] = (f.normal * inner + Vector(away).normalized() * (1 - inner)).normalized()
                    out[li].color = (k, k, k, 1)
            me.normals_split_custom_set(ns)
        smooth = [i for i, s in enumerate(self.slots) if s in getattr(self, "smooth", ())]
        if smooth:                                            # 천막: 같은 자리의 면끼리 법선을 고르게 섞는다
            from mathutils import Vector
            total, key = {}, lambda c: (round(c.x * 500), round(c.y * 500), round(c.z * 500))
            for f in me.polygons:
                if f.material_index in smooth:
                    for li in f.loop_indices:
                        k = key(me.vertices[me.loops[li].vertex_index].co)
                        total[k] = total.get(k, Vector((0, 0, 0))) + f.normal * f.area
            ns = [None] * len(me.loops)
            for f in me.polygons:
                for li in f.loop_indices:
                    n = total[key(me.vertices[me.loops[li].vertex_index].co)].normalized() if f.material_index in smooth else f.normal
                    ns[li] = n if n.dot(f.normal) > 0.3 else f.normal
            me.normals_split_custom_set(ns)
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.collection.objects.link(ob)
        return ob


