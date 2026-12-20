"""대구 모형의 미리보기 (사진과 비교용). daegu.py 가 부른다. 게임에는 쓰지 않는다."""
import math
import os

import bpy
import mathutils

import kit

SHOTS = {                                  # 이름: (눈, 보는 곳, 렌즈 mm)
    "home_deck": ((-51.0, -7.5, 26.2), (60.0, 2.0, 1.0), 22),
    "m_home": ((-40.5, 0.0, 14.0), (60.0, 0.0, 2.5), 17),
    "m_top": ((20.4, 0, 300), (20.0, 0, 0), 44),
    "m_air": ((335, 4, 178), (30, 2, 2), 37),
    "m_out": ((22, -212, 64), (18, -60, 12), 29),
    "air_cf": ((285, 40, 135), (28, 2, 4), 33),
    "air_home": ((-18, 0, 190), (20, 0, 0), 40),
    "left_air": ((225, -190, 95), (30, 0, 8), 33),
    "board": ((62, -68, 13), (116, 66, 24), 45),
    "rooftop": ((45, 20, 4), (96, -44, 14), 40),
    "stand3": ((40, 30, 3), (28, -60, 11), 28),
    "stand1": ((45, -30, 3), (28, 60, 11), 28),
    "backstop": ((26, 0, 4.0), (-20, 0, 7), 26),
    "bullpen3": ((70, -20, 5), (62, -78, 6), 32),
    "outside": ((-30, -200, 42), (10, -60, 14), 30),
    "outside_lf": ((215, -110, 30), (60, -40, 12), 30),
    "top": ((20, 0, 420), (20.1, 0, 0), 45),
    "far_top": ((150, 0, 1500), (150.1, 0, 0), 34),
    "sat_top": ((60, 0, 600), (60.1, 0, 0), 26),          # 위성 지도와 같은 1.6 km 범위
    "dugout3": ((14, -8, 2.2), (6, -32, 1.8), 30),
    "stage": ((23, -29, 9.0), (16.0, -45.5, 2.0), 25),
    "pen": ((55, -60, 11), (58.5, -69.5, 0.8), 26),
    "pen2": ((45.5, -55.8, 3.3), (58.2, -69.1, 1.2), 24),
    "stage5": ((17.0, -53.7, 4.7), (30, 40, 0.0), 24),
    "board2": ((46, -46, 5), (119.4, 60, 26), 60),
    "excite": ((25.53, 38.96, 3.2), (36.06, 43.13, 0.4), 24),
    "m_up": ((-45.0, 0, 26.5), (45, 0, 1.0), 22),
    "ball": ((74.2, 78.5, 10.8), (81.7, 86.0, 9.9), 60),
    "mark": ((-24.0, 0.0, 9.0), (-6.5, 0.0, 0.0), 35),
    "plate": ((28.0, -66.5, 15.6), (33.6, -77.6, 17.1), 42),
    "gate3": ((-7.50, -110.73, 1.8), (-23.05, -93.76, 5.6), 25),
    "dugin": ((-0.64, -30.05, 1.6), (-6.22, -27.44, 1.2), 24),
    "gate": ((-21.5, -36.0, 22.6), (-27.4, -45.4, 19.4), 24),
    "mural": ((62.0, 70.0, 12.0), (81.2, 88.1, 13.6), 60),
    "upper": ((-18, 58, 27), (40, -30, 8), 20),
}


def linear(rgb):
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in (int(rgb[i:i + 2], 16) / 255 for i in (0, 2, 4))]


def render(folder, names, made, chairs, runs, trees, paint, fence):
    os.makedirs(folder, exist_ok=True)
    kit.COL.update(grass="3F6E2E", grassb="4A7A36", soil="B9794F", asphalt="70726E", land="66734F", chalk="F0EEE8")
    g = kit.Mesh("ground")
    g.quad((-4000, -4000, -0.05), (4000, -4000, -0.05), (4000, 4000, -0.05), (-4000, 4000, -0.05), "land")
    r2 = math.sqrt(0.5)
    at = lambda u, v, z: ((u + v) * r2, (v - u) * r2, z)

    def fill(pts, color, z):
        n = len(g.v)
        if color not in g.slots:
            g.slots.append(color)
        g.v += [(x, y, z) for x, y in pts]
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(pts, pts[1:] + pts[:1]))
        f = tuple(range(n, n + len(pts)))
        g.f.append(f if area > 0 else f[::-1])
        g.m.append(g.slots.index(color))

    pol = lambda d, r: (r * math.cos(math.radians(d)), r * math.sin(math.radians(d)))

    edge = [pol(d, r) for d, r in fence]
    fill([at(-19.5, 8, 0)[:2], at(-19.5, -19.5, 0)[:2], at(8, -19.5, 0)[:2], at(99.5, -4.9, 0)[:2]] + edge + [at(-4.9, 99.5, 0)[:2]], "grass", 0.0)
    for k in range(0, 24, 2):              # 파울 라인과 나란한 줄무늬
        a, b = 4.2 * k, 4.2 * (k + 1)
        if b < 99:
            fill([at(a, 0, 0)[:2], at(b, 0, 0)[:2], at(b, min(99, 173 - b), 0)[:2], at(a, min(99, 173 - a), 0)[:2]], "grassb", 0.004)
    arc = [(18.44 + 29 * math.cos(t), 29 * math.sin(t)) for t in (math.radians(-95 + 190 * i / 48) for i in range(49))]
    fill([p for p in arc if p[0] > abs(p[1]) - 1.2] + [at(-0.9, 20, 0)[:2], at(-0.9, 0, 0)[:2], at(0, -0.9, 0)[:2], at(20, -0.9, 0)[:2]], "soil", 0.008)
    fill([at(1.0, 1.0, 0)[:2], at(26.4, 1.0, 0)[:2], at(26.4, 26.4, 0)[:2], at(1.0, 26.4, 0)[:2]], "grassb", 0.010)
    # KbuStadium.cpp 와 같은 모양: 1·3루는 안쪽으로 둥글고 파울 쪽은 홈 방향으로만 네모, 2루도 둥글게
    for c, r in (((0, 0), 4.0), ((18.44, 0), 2.75), (at(27.4, 2.3, 0)[:2], 3.2), (at(2.3, 27.4, 0)[:2], 3.2), (at(27.4, 27.4, 0)[:2], 3.1)):
        fill([(c[0] + r * math.cos(math.tau * i / 40), c[1] + r * math.sin(math.tau * i / 40)) for i in range(40)], "soil", 0.0135 if r < 3.9 else 0.016)
    for q in ([(21.6, -2.5), (27.8, -2.5), (27.8, 0), (21.6, 0)], [(-2.5, 21.6), (-2.5, 27.8), (0, 27.8), (0, 21.6)]):
        fill([at(*p_, 0)[:2] for p_ in q], "soil", 0.0120)
    for u, v in ((1, 0), (0, 1)):
        fill([at(u * 1 - v * 0.06, v * 1 - u * 0.06, 0)[:2], at(u * 99 - v * 0.06, v * 99 - u * 0.06, 0)[:2], at(u * 99 + v * 0.06, v * 99 + u * 0.06, 0)[:2], at(u * 1 + v * 0.06, v * 1 + u * 0.06, 0)[:2]], "chalk", 0.03)
    ground = g.build()
    bpy.data.objects[ground.name]
    parts_ = {o.name: o for o in chairs}
    for o in chairs:
        o.hide_render = True
    dyed = []
    chair = parts_["SM_ChairUp"].data
    for rgb in paint:
        me = chair.copy()
        mat = me.materials[0].copy()
        mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*linear(rgb), 1)
        me.materials[0] = mat
        dyed.append(me)
    link = bpy.context.scene.collection.objects.link
    for p, q, n, t, _ in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        yaw += math.pi / 2 if math.cos(yaw + math.pi / 2) * (43.6 - p[0]) + math.sin(yaw + math.pi / 2) * -p[1] > 0 else -math.pi / 2
        for k in range(n):
            f = k / max(1, n - 1)
            ob = bpy.data.objects.new("c", dyed[t])
            ob.location = (p[0] + (q[0] - p[0]) * f, -(p[1] + (q[1] - p[1]) * f), p[2])
            ob.rotation_euler = (0, 0, -yaw)
            link(ob)
    kinds = [parts_[k + "_LOD1"] for k in ("SM_DaeguLeafy", "SM_DaeguLeafyB", "SM_DaeguRedpine")]
    if kinds:
        for i, (x, y, z, s) in enumerate(trees):
            ob = bpy.data.objects.new("t", kinds[i % 3].data)
            ob.location, ob.scale, ob.rotation_euler = (x, -y, z), (s, s, s), (0, 0, i * 2.4)
            link(ob)
    for m in bpy.data.materials:
        b = m.node_tree.nodes.get("Principled BSDF") if m.node_tree else None
        if not b:
            continue
        if m.name.startswith(("clear_", "net_")):
            b.inputs["Alpha"].default_value = 0.18 if m.name.startswith("clear") else 0.10
        if m.name.startswith(("dgled", "dgscreen", "dglamp")):
            b.inputs["Emission Color"].default_value = b.inputs["Base Color"].default_value
            b.inputs["Emission Strength"].default_value = 0.8
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 14
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = "OPENIMAGEDENOISE"
    sc.cycles.max_bounces = 4
    sc.render.resolution_x, sc.render.resolution_y = 1280, 800
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.exposure = 0.55
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 92
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.62, 0.92, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.75
    sc.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.4
    sun.data.angle = 0.01
    sun.rotation_euler = (0.62, -0.42, 0.3)
    link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    link(cam)
    sc.camera = cam
    cam.data.clip_end = 9000
    for name in names or SHOTS:
        eye, to, lens = SHOTS[name]
        a, b = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location = a
        cam.rotation_euler = (b - a).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        sc.view_settings.exposure = 2.4 if name == "dugin" else 0.55   # 지붕 밑은 사진처럼 노출을 올려 찍는다
        sc.render.filepath = os.path.join(folder, name + ".jpg")
        bpy.ops.render.render(write_still=True)
        print("그림", name, flush=True)
