"""주차장과 길에 세우는 자동차. sajik.py 가 불러 쓴다. 앞은 +x, 바닥은 z 0. 특정 회사의 차를 본뜨지 않는다.

미리보기: blender -b --python tools/stadium/cars.py -- <그림 파일>
"""
import math
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
from kit import Mesh  # noqa: E402

PAINT = dict(white="DADCDB", silver="9DA3A7", gray="565B60", black="1D1F22", navy="23324F", blue="3F659C", red="8F2823", yellow="C4962B", green="33503F")
kit.COL.update({"sajcar" + k: v for k, v in PAINT.items()}, sajcarglass="1A2229", sajcartyre="15171A", sajcarhub="8C9194", sajcarlamp="E9E8DC", sajcartail="7E1A18", sajcarplate="C9CBC6")
SHAPE = {                                                             # 길이, 폭, 높이, 창 아래 높이, 앞유리 아래·위 x, 뒷유리 위·아래 x
    "sedan": (4.75, 1.86, 1.46, 0.93, 1.05, 0.22, -1.12, -1.82),
    "suv": (4.65, 1.90, 1.70, 1.06, 1.12, 0.42, -1.78, -2.14),
    "van": (5.20, 1.98, 1.97, 1.10, 2.02, 1.18, -2.30, -2.48),
    "small": (3.60, 1.62, 1.52, 0.95, 1.12, 0.48, -1.28, -1.66),
}
KINDS = [("sedan", "white", 17), ("sedan", "silver", 8), ("sedan", "gray", 9), ("sedan", "black", 12), ("sedan", "navy", 5), ("sedan", "red", 3),
         ("suv", "white", 13), ("suv", "gray", 8), ("suv", "black", 9), ("suv", "blue", 4), ("van", "white", 4), ("van", "black", 4),
         ("truck", "white", 3), ("truck", "blue", 4), ("small", "yellow", 2), ("small", "green", 2), ("small", "white", 4)]   # 차종, 색, 흔한 정도
NAME = "SM_SajCar"


def skin(m, rows, colors, caps):
    """앞뒤로 늘어선 단면을 이어 좌우 대칭인 겉면을 만든다. rows: (x, [(반폭, z), ...아래에서 위로])"""
    for (xa, pa), (xb, pb) in zip(rows, rows[1:]):                    # xa < xb
        for k in range(len(pa) - 1):
            (w0, z0), (w1, z1), (v0, y0), (v1, y1) = pa[k], pa[k + 1], pb[k], pb[k + 1]
            m.quad((xb, w0 and v0, y0), (xa, w0, z0), (xa, w1, z1), (xb, v1, y1), colors[k])
            m.quad((xa, -w0, z0), (xb, -v0, y0), (xb, -v1, y1), (xa, -w1, z1), colors[k])
    for (x, p), front in ((rows[0], False), (rows[-1], True)):
        for k in range(len(p) - 1):
            q = [(x, -p[k][0], p[k][1]), (x, p[k][0], p[k][1]), (x, p[k + 1][0], p[k + 1][1]), (x, -p[k + 1][0], p[k + 1][1])]
            m.quad(*(q if front else q[::-1]), caps[k])


def wheel(m, x, w, r, n):
    for s in (-1, 1):
        ring = lambda a, o: (x + a * math.cos(t), s * o, r + a * math.sin(t))
        for k in range(n):
            t = math.tau * k / n
            a0, b0, c0 = ring(r, w), ring(r, w - 0.24), ring(r * 0.62, w + 0.012)
            t = math.tau * (k + 1) / n
            a1, b1, c1 = ring(r, w), ring(r, w - 0.24), ring(r * 0.62, w + 0.012)
            mid = (x, s * (w + 0.004), r)
            for q, c in (((a1, a0, b0, b1), "sajcartyre"), ((a0, a1, c1, c0), "sajcartyre"), ((c0, c1, mid, mid), "sajcarhub")):
                m.quad(*(q if s < 0 else q[::-1]), c)


def car(name, shape, color, lod=0):
    m, c = Mesh(name), "sajcar" + color
    if shape == "truck":                                              # 앞에 사람 타는 칸, 뒤에 짐칸이 있는 작은 화물차
        n, w, h = 4.9, 0.87, 1.95
        if lod:
            m.box((1.75, 0, 1.1), (1.4, 2 * w, 1.6), 0, c)
            m.box((-0.75, 0, 0.8), (3.4, 2 * w, 0.6), 0, c)
            return m
        skin(m, [(1.02, [(w - 0.05, 0.42), (w, 0.6), (w, 1.12), (w - 0.10, 1.12)]), (2.28, [(w - 0.05, 0.42), (w, 0.6), (w, 1.12), (w - 0.10, 1.12)]), (2.45, [(w - 0.12, 0.45), (w - 0.06, 0.6), (w - 0.08, 1.05), (w - 0.14, 1.12)])],
             [c, c, c], ["sajcartyre", c, c])
        skin(m, [(1.04, [(w - 0.05, 1.10), (w - 0.13, h - 0.12)]), (2.30, [(w - 0.05, 1.10), (w - 0.13, h - 0.12)])], ["sajcarglass"], ["sajcarglass"])
        m.quad((2.33, -w + 0.1, 1.12), (2.33, w - 0.1, 1.12), (2.02, w - 0.16, h - 0.10), (2.02, -w + 0.16, h - 0.10), "sajcarglass")
        m.box((1.55, 0, h - 0.06), (1.06, 2 * w - 0.24, 0.14), 0, c)
        m.box((-0.75, 0, 0.80), (3.35, 2 * w, 0.12), 0, c)
        for s in (-1, 1):
            m.box((-0.75, s * (w - 0.02), 1.02), (3.35, 0.05, 0.34), 0, c)
        for x in (-2.42, 0.92):
            m.box((x, 0, 1.02), (0.05, 2 * w, 0.34), 0, c)
        m.box((-0.5, 0, 0.55), (4.0, 1.0, 0.3), 0, "sajcartyre")
        nose, tail, belt, r, axles = 2.45, -2.44, 0.95, 0.31, (1.62, -1.55)
    else:
        n, wide, h, belt, f0, f1, r1, r0 = SHAPE[shape]
        w, nose, tail = wide / 2, n / 2, -n / 2
        hood = belt - (0.10 if shape != "van" else 0.02)
        if lod:
            m.box((0, 0, (belt + 0.2) / 2), (n, wide, belt - 0.2), 0, c)
            cab = [(r0, [(w - 0.10, belt), (w - 0.2, belt + 0.02)]), (r1, [(w - 0.10, belt), (w - 0.24, h)]), (f1, [(w - 0.10, belt), (w - 0.24, h)]), (f0, [(w - 0.10, belt), (w - 0.2, belt + 0.02)])]
            skin(m, cab, ["sajcarglass"], ["sajcarglass"])
            m.box(((f1 + r1) / 2, 0, h), (f1 - r1, 2 * w - 0.46, 0.04), 0, c)
            g, t = w - 0.10, w - 0.24
            m.quad((f0, -g, belt), (f0, g, belt), (f1, t, h), (f1, -t, h), "sajcarglass")
            m.quad((r0, g, belt), (r0, -g, belt), (r1, -t, h), (r1, t, h), "sajcarglass")
            return m
        part = lambda w_, low, z: [(w_ - 0.07, low), (w_, 0.48), (w_ - 0.01, z - 0.10), (w_ - 0.09, z), (0.0, z + 0.035)]
        body = [(tail, part(w - 0.16, 0.40, belt - 0.20)), (tail + 0.12, part(w - 0.05, 0.27, belt - 0.02)), (tail + 0.7, part(w, 0.22, belt)), (0.0, part(w, 0.20, belt)),
                (f0 - 0.1, part(w, 0.20, belt - 0.02)), (max(f0 + 0.1, nose - 0.75), part(w - 0.02, 0.22, hood - 0.02)), (nose - 0.14, part(w - 0.08, 0.26, hood - 0.16)), (nose, part(w - 0.24, 0.38, hood - 0.30))]
        skin(m, body, ["sajcartyre", c, c, c], ["sajcartyre", c, c, c])
        gw, top = w - 0.09, w - 0.24
        for s in (-1, 1):                                             # 옆 유리와 기둥
            line = [(r0, gw, belt), (f0, gw, belt), (f1, top, h - 0.09), (r1, top, h - 0.09)]
            q = [(x, s * y, z) for x, y, z in line]
            m.quad(*(q if s < 0 else q[::-1]), "sajcarglass")
            for x0 in ((f1 + r1) / 2 + 0.12, r1 + (0.35 if shape != "sedan" else 0.12)):
                q = [(x0 - 0.05, s * (gw + 0.012), belt), (x0 + 0.05, s * (gw + 0.012), belt), (x0 + 0.03, s * (top + 0.012), h - 0.09), (x0 - 0.07, s * (top + 0.012), h - 0.09)]
                m.quad(*(q if s < 0 else q[::-1]), c)
        m.quad((f0, -gw, belt), (f0, gw, belt), (f1, top, h - 0.09), (f1, -top, h - 0.09), "sajcarglass")
        m.quad((r0, gw, belt), (r0, -gw, belt), (r1, -top, h - 0.09), (r1, top, h - 0.09), "sajcarglass")
        for (x0, x1) in ((f0, f1), (r0, r1)):                         # 앞뒤 기둥
            for s in (-1, 1):
                m.beam((x0, s * gw, belt), (x1, s * top, h - 0.08), 0.07, c)
        e = 0.14
        roof = [(r1 - 0.02, [(top + 0.02, h - 0.10), (top - 0.10, h - 0.04), (0.0, h - 0.02)]), (r1 + e, [(top + 0.02, h - 0.09), (top - 0.08, h - 0.01), (0.0, h + 0.01)]),
                (f1 - e, [(top + 0.02, h - 0.09), (top - 0.08, h - 0.01), (0.0, h + 0.01)]), (f1 + 0.02, [(top + 0.02, h - 0.10), (top - 0.10, h - 0.04), (0.0, h - 0.02)])]
        skin(m, roof, [c, c], [c, c])
        for s in (-1, 1):                                             # 거울, 문틈, 손잡이
            m.box((f0 - 0.28, s * (w + 0.07), belt + 0.06), (0.16, 0.16, 0.13), 0, c)
            for x0 in ((f1 + r1) / 2 + 0.12, f0 - 0.18, r1 + 0.45):
                m.box((x0, s * (w - 0.004), 0.62), (0.018, 0.02, belt - 0.5), 0, "sajcartyre")
        r, axles = (0.36, (n * 0.295, -n * 0.29)) if shape in ("suv", "van") else (0.33, (n * 0.295, -n * 0.285))
    for x in axles:
        wheel(m, x, w + 0.012, r, 14)
    for s in (-1, 1):                                                 # 앞뒤 등
        m.box((nose - 0.09, s * (w - 0.34), belt - 0.33), (0.16, 0.36, 0.13), 0, "sajcarlamp")
        m.box((tail + 0.06, s * (w - 0.30), belt - 0.20), (0.12, 0.34, 0.15), 0, "sajcartail")
    m.box((nose - 0.02, 0, belt - 0.42), (0.06, 0.62, 0.16), 0, "sajcartyre")
    for x in (nose + 0.005, tail - 0.005):
        m.box((x, 0, 0.50), (0.04, 0.48, 0.12), 0, "sajcarplate")
    return m


def export(folder):
    for i, (shape, color, _) in enumerate(KINDS):
        for lod in (0, 1):
            ob = car(f"{NAME}{i}" + (f"_LOD{lod}" if lod else ""), shape, color, lod).build()
            bpy.ops.object.select_all(action="DESELECT")
            ob.select_set(True)
            bpy.context.view_layer.objects.active = ob
            bpy.ops.export_scene.fbx(filepath=os.path.join(folder, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
            if lod == 0:
                print(ob.name, shape, color, "면", len(ob.data.polygons))


if __name__ == "__main__":
    out = sys.argv[sys.argv.index("--") + 1]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for i, (shape, color) in enumerate((("sedan", "white"), ("suv", "gray"), ("van", "black"), ("truck", "blue"), ("small", "yellow"), ("sedan", "red"))):
        for lod in (0, 1):
            ob = car(f"c{i}{lod}", shape, color, lod).build()
            ob.location, ob.rotation_euler = (-lod * 9.0 - (i // 3) * 0.0, (i - 2.5) * 2.9, 0), (0, 0, math.radians(0 if i % 2 else 180))
    bpy.ops.mesh.primitive_plane_add(size=300)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising = 24, True
    scene.render.resolution_x, scene.render.resolution_y = 1200, 560
    scene.view_settings.view_transform = "Standard"
    w = scene.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.6, 0.72, 0.9, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 3.0, (math.radians(40), 0, math.radians(120))
    scene.collection.objects.link(sun)
    cam = scene.camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    import mathutils
    cam.location = (13, -9, 6.0)
    cam.rotation_euler = (mathutils.Vector((-2.0, 0.6, 0.3)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = 36
    scene.render.filepath = out
    bpy.ops.render.render(write_still=True)
