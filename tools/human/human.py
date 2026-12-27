"""마네킹 뼈대에 사람 몸을 입힌 선수 모형을 만든다 (블렌더 배경 실행). tools/human/build.ps1 이 부른다.

  blender -b --factory-startup --python human.py -- <마네킹 fbx> <Human Base Meshes .blend> <출력 폴더>

사람 몸: Blender Studio 'Human Base Meshes' v1.4.1 의 사실적 남자 몸 (CC0).
마네킹 fbx: 엔진 템플릿의 SKM_Manny_Simple 을 언리얼에서 내보낸 것 (뼈 이름·기본 자세를 그대로 쓴다).
순서: 몸 키 맞추기 → 팔을 마네킹 자세로 돌리기 → 유니폼 부위 나누기·부풀리기 → 마네킹 가중치 옮기기 → fbx.
"""
import math
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

MANNY, BUNDLE, OUT = sys.argv[sys.argv.index("--") + 1:][:3]
SLOTS = ["Skin", "Jersey", "Pants", "Socks", "Shoes", "Hair", "Eye", "Iris"]


def active(o):
    for x in bpy.context.view_layer.objects:
        x.select_set(False)
    o.select_set(True)
    bpy.context.view_layer.objects.active = o


def apply_mod(o, m):
    active(o)
    bpy.ops.object.modifier_apply(modifier=m.name)


bpy.ops.wm.read_factory_settings(use_empty=True)

# --- 마네킹: 뼈대와 가중치의 원본. 부모 빈 물체(0.01)를 없애고 미터로 ---
bpy.ops.import_scene.fbx(filepath=MANNY)
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
manny = next(o for o in bpy.data.objects if o.type == "MESH")
for o in (manny, arm):
    active(o)
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
for o in [o for o in bpy.data.objects if o.type == "EMPTY"]:
    bpy.data.objects.remove(o)
for o in (manny, arm):
    active(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
arm.name = "root"   # 블렌더는 마네킹의 root 뼈를 뼈대 물체로 읽는다. 이 이름이면 fbx 에서 다시 root 뼈가 된다
J = {b.name: arm.matrix_world @ b.head_local for b in arm.data.bones}

# --- 사람 몸: 다중 해상도 1단계, 가운데·키 맞추기 ---
with bpy.data.libraries.load(BUNDLE) as (src, dst):
    dst.objects = ["GEO-body_male_realistic", "GEO-body_male_realistic.eye.L", "GEO-body_male_realistic.eye.R"]
body, eyes = dst.objects[0], dst.objects[1:]
for o in dst.objects:
    bpy.context.scene.collection.objects.link(o)
for m in list(body.modifiers):
    if m.type == "MULTIRES":
        m.levels = m.render_levels = 1
        apply_mod(body, m)
    else:
        body.modifiers.remove(m)
for e in eyes:
    e.modifiers.clear()
    active(e)
    bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
co = np.array([body.matrix_world @ v.co for v in body.data.vertices])
cx, top = (co[:, 0].max() + co[:, 0].min()) / 2, co[:, 2].max()
s = 1.805 / top
fit = Matrix.Scale(s, 4) @ Matrix.Translation((-cx, 0, 0))
for o in [body] + eyes:
    o.matrix_world = fit @ o.matrix_world
    active(o)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
eye_c = [sum((v.co for v in e.data.vertices), Vector()) / len(e.data.vertices) for e in eyes]
print("KBU eyes", [tuple(round(x, 3) for x in c) for c in eye_c])

# --- 팔을 마네킹 자세로: 어깨·팔꿈치·손목·손끝 (키를 맞춘 사람 몸에서 잰 자리) ---
HUMAN_ARM = {"S": (0.19, 0.026, 1.436), "E": (0.295, 0.0, 1.185), "W": (0.40, -0.07, 0.933), "T": (0.46, -0.16, 0.77)}
tmp = bpy.data.armatures.new("fit")
fito = bpy.data.objects.new("fit", tmp)
bpy.context.scene.collection.objects.link(fito)
active(fito)
bpy.ops.object.mode_set(mode="EDIT")
eb = tmp.edit_bones.new("body")
eb.head, eb.tail = (0, 0, 0.9), (0, 0, 1.5)
for side, k in (("L", 1), ("R", -1)):
    P = {n: Vector((k * p[0], p[1], p[2])) for n, p in HUMAN_ARM.items()}
    par = eb
    for name, a, b in (("UA", "S", "E"), ("FA", "E", "W"), ("HD", "W", "T")):
        x = tmp.edit_bones.new(f"{name}_{side}")
        x.head, x.tail, x.parent = P[a], P[b], par
        x.use_connect = par is not eb
        par = x
bpy.ops.object.mode_set(mode="OBJECT")
active(body)
fito.select_set(True)
bpy.context.view_layer.objects.active = fito
bpy.ops.object.parent_set(type="ARMATURE_AUTO")
want = {}
for side, sfx, k in (("L", "l", 1), ("R", "r", -1)):
    want[f"UA_{side}"] = J[f"lowerarm_{sfx}"] - J[f"upperarm_{sfx}"]
    want[f"FA_{side}"] = J[f"hand_{sfx}"] - J[f"lowerarm_{sfx}"]
    want[f"HD_{side}"] = J[f"middle_01_{sfx}"] - J[f"hand_{sfx}"]
active(fito)
bpy.ops.object.mode_set(mode="POSE")
for side in ("L", "R"):
    for name in ("UA", "FA", "HD"):
        pb = fito.pose.bones[f"{name}_{side}"]
        bpy.context.view_layer.update()
        cur = (pb.tail - pb.head).normalized()
        q = cur.rotation_difference(want[f"{name}_{side}"].normalized())
        M = pb.matrix.copy()
        R = q.to_matrix().to_4x4()
        pb.matrix = Matrix.Translation(M.translation) @ R @ Matrix.Translation(-M.translation) @ M
bpy.ops.object.mode_set(mode="OBJECT")
bpy.context.view_layer.update()
apply_mod(body, body.modifiers[0])
active(body)
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
body.vertex_groups.clear()
bpy.data.objects.remove(fito)


def transfer(dst):
    """마네킹 몸의 뼈 가중치를 가장 가까운 면에서 옮긴다."""
    dst.vertex_groups.clear()
    for g in manny.vertex_groups:
        dst.vertex_groups.new(name=g.name)
    m = dst.modifiers.new("w", "DATA_TRANSFER")
    m.object = manny
    m.use_vert_data = True
    m.data_types_verts = {"VGROUP_WEIGHTS"}
    m.vert_mapping = "POLYINTERP_NEAREST"
    m.layers_vgroup_select_src = "ALL"
    m.layers_vgroup_select_dst = "NAME"
    apply_mod(dst, m)


def dominant(o):
    names = {g.index: g.name for g in o.vertex_groups}
    out = []
    for v in o.data.vertices:
        best = max(v.groups, key=lambda g: g.weight, default=None)
        out.append(names[best.group] if best else "")
    return out


# --- 유니폼 부위: 경계는 평면으로 잘라 곧게 낸다 ---
transfer(body)
dom = dominant(body)
ey = eye_c[0]
ARMS = ("upperarm", "lowerarm")
HEAD = ("head", "neck")
TORSO = ("spine", "clavicle", "neck", "pelvis")
LEGS = ("thigh", "calf", "foot", "ball")


def sleeve(side):
    S, E = J[f"upperarm_{side}"], J[f"lowerarm_{side}"]
    return S + 0.62 * (E - S), (E - S).normalized()


NECK = (Vector((0, 0, 1.465)), Vector((0, -0.35, 1)).normalized())   # 앞이 낮은 목둘레
# 목둘레는 목을 둘러싼 팔각기둥 안쪽만 살로 둔다 (평면 하나로 자르면 어깨 위까지 살이 된다)
NC = Vector((0, -0.02, 0))   # 목 가운데 (목뼈보다 앞에 있다)
NR = 0.088
OCT = [Vector((math.cos(a), math.sin(a), 0)) for a in (k * math.pi / 4 for k in range(8))]


def in_neck(c):
    d = Vector((c.x, c.y, 0)) - NC
    return all(d.dot(n) < NR for n in OCT)


CUTS = [  # (평면 위 점, 법선, 자를 부위)
    (*sleeve("l"), ARMS), (*sleeve("r"), ARMS), (*NECK, TORSO),
    (Vector((0, 0, 1.0)), Vector((0, 0, 1)), ("pelvis", "spine")),
    (Vector((0, 0, 0.33)), Vector((0, 0, 1)), LEGS), (Vector((0, 0, 0.10)), Vector((0, 0, 1)), LEGS),
    (Vector((0, 0, ey.z + 0.075)), Vector((0, 0, 1)), HEAD), (Vector((0, ey.y + 0.06, 0)), Vector((0, 1, 0)), HEAD),
    (Vector((0, 0, ey.z - 0.03)), Vector((0, 0, 1)), HEAD),
] + [(NC + NR * n, n, TORSO) for n in OCT]
bm = bmesh.new()
bm.from_mesh(body.data)
bm.verts.ensure_lookup_table()
owner = {v: dom[v.index] for v in bm.verts}
for co, no, parts in CUTS:
    faces = [f for f in bm.faces if any(owner.get(v, "").startswith(parts) for v in f.verts)]
    if no.z == 0 and parts is TORSO:   # 목둘레 기둥 면: 목 언저리만 자른다
        faces = [f for f in faces if f.calc_center_median().z > 1.38 and f.calc_center_median().z < 1.62]
    geom = list({e for f in faces for e in f.edges}) + faces + list({v for f in faces for v in f.verts})
    res = bmesh.ops.bisect_plane(bm, geom=geom, plane_co=co, plane_no=no, dist=0.0005)
    for v in [g for g in res["geom_cut"] if isinstance(g, bmesh.types.BMVert)]:
        owner.setdefault(v, parts[0])
# 발: 원래 발바닥·발가락은 지우고 신발(볼록 껍질)로 덮는다
foot = [f for f in bm.faces if f.calc_center_median().z < 0.10 and all(owner.get(v, "").startswith(LEGS) for v in f.verts)]
shoe_pts = [v.co.copy() for f in foot for v in f.verts]
bmesh.ops.delete(bm, geom=foot, context="FACES")
bm.to_mesh(body.data)
bm.free()

transfer(body)
dom = dominant(body)
me = body.data


def region(c, b):
    x, y, z = c
    if b.startswith(HEAD):
        ear = abs(x) > 0.068 and z < ey.z + 0.035 and y > ey.y + 0.06
        if not ear and (z > ey.z + 0.075 or (y > ey.y + 0.06 and z > ey.z - 0.03)):
            return "Hair"
        if b.startswith("neck") and ((c - NECK[0]).dot(NECK[1]) < 0 or not in_neck(c)):
            return "Jersey"
        return "Skin"
    if b.startswith(("lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb")):
        return "Skin"
    if b.startswith("upperarm"):
        P, N = sleeve("l" if x > 0 else "r")
        return "Jersey" if (c - P).dot(N) < 0 else "Skin"
    if b.startswith(("spine", "clavicle")):
        return "Jersey" if (c - NECK[0]).dot(NECK[1]) < 0 or not in_neck(c) else "Skin"
    if b == "pelvis":
        return "Jersey" if z > 1.0 else "Pants"
    if b.startswith(LEGS):
        return "Pants" if z > 0.33 else "Socks"
    return "Skin"


for n in SLOTS:
    me.materials.append(bpy.data.materials.new("M_" + n))
for p in me.polygons:
    vb = [dom[i] for i in p.vertices]
    p.material_index = SLOTS.index(region(p.center, max(set(vb), key=vb.count)))

# 옷 부위는 근육 굴곡을 펴고 바깥으로 부풀린다 (천 두께와 여유). 바지는 허벅지가 넉넉하고 아래로 좁아진다
calm = {"Jersey": 1.0, "Pants": 1.0, "Socks": 0.3}
gv = body.vertex_groups.new(name="_calm")
gp = body.vertex_groups.new(name="_puff")
cloth = [""] * len(me.vertices)
rank = {"Jersey": 2, "Pants": 3, "Socks": 1}
for p in me.polygons:
    r = SLOTS[p.material_index]
    for i in p.vertices:
        if r in rank and (not cloth[i] or rank[r] > rank[cloth[i]]):
            cloth[i] = r
edge = set()   # 옷과 살의 경계 점은 펴지 않는다 (펴면 자른 선이 다시 들쭉날쭉해진다)
for p in me.polygons:
    if SLOTS[p.material_index] not in rank:
        edge.update(p.vertices)
# 경계에서 몇 줄 안쪽까지는 펴기·부풀림을 서서히 늘린다 (가장자리가 톱니처럼 튀지 않게)
nb = [[] for _ in me.vertices]
for e in me.edges:
    a, b = e.vertices
    nb[a].append(b)
    nb[b].append(a)
ring = {i: 0 for i in edge}
front = list(edge)
RINGS = 5
for k in range(1, RINGS):
    nxt = []
    for i in front:
        for j in nb[i]:
            if j not in ring:
                ring[j] = k
                nxt.append(j)
    front = nxt
for i, r in enumerate(cloth):
    if not r:
        continue
    z = me.vertices[i].co.z
    t = ring.get(i, RINGS) / RINGS
    t = t * t * (3 - 2 * t)
    puff = {"Jersey": 0.022, "Pants": 0.012 + 0.02 * min(1.0, max(0.0, (z - 0.35) / 0.4)), "Socks": 0.004}[r]
    gv.add([i], calm[r] * t, "REPLACE")
    gp.add([i], (0.25 + 0.75 * t) * puff / 0.04, "REPLACE")
m = body.modifiers.new("calm", "SMOOTH")
m.factor, m.iterations, m.vertex_group = 0.8, 20, "_calm"
apply_mod(body, m)
m = body.modifiers.new("puff", "DISPLACE")
m.strength, m.mid_level, m.vertex_group, m.direction = 0.04, 0.0, "_puff", "NORMAL"
apply_mod(body, m)

# 신발: 발 모양 볼록 껍질을 둥글게 다시 짠다
sm = bpy.data.meshes.new("shoe")
bm = bmesh.new()
for side in (1, -1):
    pts = [bm.verts.new(p) for p in shoe_pts if p.x * side > 0]
    bmesh.ops.convex_hull(bm, input=pts)
bm.to_mesh(sm)
bm.free()
shoe = bpy.data.objects.new("shoe", sm)
bpy.context.scene.collection.objects.link(shoe)
m = shoe.modifiers.new("r", "REMESH")
m.mode, m.voxel_size = "VOXEL", 0.006
apply_mod(shoe, m)
m = shoe.modifiers.new("d", "DISPLACE")
m.strength, m.mid_level = 0.006, 0.0
apply_mod(shoe, m)
m = shoe.modifiers.new("s", "SMOOTH")
m.factor, m.iterations = 0.7, 8
apply_mod(shoe, m)
shoe.data.materials.append(bpy.data.materials["M_Shoes"])
eyes.append(shoe)

# --- 눈: 흰자와 홍채 ---
for e, c in zip(eyes[:2], eye_c):
    e.data.materials.clear()
    e.data.materials.append(bpy.data.materials["M_Eye"])
    e.data.materials.append(bpy.data.materials["M_Iris"])
    for p in e.data.polygons:
        d = (p.center - c).normalized()
        p.material_index = 1 if d.dot(Vector((0, -1, 0))) > 0.88 else 0
active(body)
for e in eyes:
    e.select_set(True)
bpy.ops.object.join()
body.name = "SKM_KbuHuman"

# --- 가중치: 다시 옮기고 손가락은 손에 합친다 (손가락은 곧게 둔다) ---
transfer(body)
for side in ("l", "r"):
    hand = body.vertex_groups[f"hand_{side}"]
    for g in list(body.vertex_groups):
        if g.name.endswith(f"_{side}") and g.name.split("_")[0] in ("index", "middle", "ring", "pinky", "thumb"):
            for v in body.data.vertices:
                for x in v.groups:
                    if x.group == g.index and x.weight > 0:
                        hand.add([v.index], x.weight, "ADD")
            body.vertex_groups.remove(g)
for n in ("_calm", "_puff"):
    if n in body.vertex_groups:
        body.vertex_groups.remove(body.vertex_groups[n])
active(body)
bpy.ops.object.vertex_group_normalize_all(lock_active=False)
bpy.ops.object.vertex_group_limit_total(limit=6)
bpy.ops.object.vertex_group_clean(group_select_mode="ALL", limit=0.001)
for p in body.data.polygons:
    p.use_smooth = True
bpy.data.objects.remove(manny)
body.parent = arm
mod = body.modifiers.new("Armature", "ARMATURE")
mod.object = arm
print("KBU verts", len(body.data.vertices), "slots", [m.name for m in body.data.materials])
bpy.ops.wm.save_as_mainfile(filepath=OUT + "/kbu_human.blend")
# 언리얼은 센티미터: 장면 단위를 cm 로 두고 100배로 키워 넣는다 (아니면 root 뼈에 100배가 붙어 애니메이션과 어긋난다)
bpy.context.scene.unit_settings.scale_length = 0.01
active(arm)
body.select_set(True)
arm.scale = (100, 100, 100)
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
bpy.ops.export_scene.fbx(filepath=OUT + "/SKM_KbuHuman.fbx", use_selection=True, object_types={"ARMATURE", "MESH"},
                         add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=False,
                         apply_scale_options="FBX_SCALE_NONE", global_scale=1.0)
print("KBU human done")
