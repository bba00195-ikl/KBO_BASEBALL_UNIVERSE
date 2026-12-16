"""잠실야구장(2026년 개막 기준) 모형 생성. 근거와 추정값 구분은 docs/21_JAMSIL_STADIUM.md.

  blender -b --factory-startup --python tools/stadium/jamsil.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 게임의 좌표와 같다.
외야 담장은 데이터 팩(stadiums.json)의 펜스 값을 그대로 따른다. 홈런 판정과 화면이 어긋나지 않게 하려는 것이다.
"""
import bisect
import json
import functools
import math
import os
import sys

from mathutils import Vector
from mathutils.geometry import tessellate_polygon
import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import parts  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# --- 치수 (m). [지도] OpenStreetMap 윤곽 실측, [공표] 공개 제원, [사진] 사진에서 잰 어림값 ---
CX, R_OUT = 43.6, 99.5                 # [지도] 건물 바깥 원의 중심(홈에서)과 반지름
FOUL_WALL = [(66.0, 71.0), (47.0, 53.5), (28.0, 41.8), (-1.6, 24.2), (-12.5, 16.5), (-15.7, 11.3), (-17.1, 5.5), (-17.6, 0.0)]  # [지도]
BOARD_W, BOARD_H, BOARD_Z = 31.2, 9.9, 13.3  # [공표] 화면 크기, [사진] 아래 끝 높이
OUTFIELD_ROWS = 22                     # 좌석표의 블록 줄 수
GATE = (72.5, 76.0)                    # 외야석과 내야석 사이 통로 (중심에서 본 각도)
TOP_R, TOP_Z = 95.0, 22.3              # 3층 맨 윗줄 [사진]
EYE_HALF = 17.5                        # 전광판 아래 빈 구역 반너비 [사진]

COL = dict(navy="38536F", blue="3C8CC2", red="B8474F", orange="D9713F", green="4B6158", table="3A80B8", premium="3A80B8", excite="858B92", tabletop="C9C5BA", bench="8A5F41",
           concrete="8C9092", white="D9DCDD", dark="1B1E22", pad="1D3550", roof="72808D", seam="5F6C78", steel="C4C8CA",
           black="0C0E11", net_dark="20262B", track="AD5143", dirt="AE7C58", turf="35603C", soft="F0E9D8", red_ad="B23A3A", water="4C6266", lane="D8D6CC", glasswall="6C8296", lamp="F4F3E6", ribbon="10182C",
           panel="5F7F9E", wood="C39A5C", fascia="5E87A0", truss="343A41", kbo_red="E02A3C", kbo_dark="A82733", kbo_yellow="F4B52A", kbo_amber="D98F26", kbo_blue="126A9C", kbo_sky="1C93D2", booth="8E9A93", sky="2E6C9E", yellow="E0A91C", glass="3B4650",
           rail="22282E", sign="234B86", green_top="2F8C74", step="6F7476", stripe="C9A93A", exit="1E7A4A", clear="C8D8DC", net="20242A",
           tower="B9BEC2", window="66737F", paving="7F7E7C", curb="A7A49D", lawn="4E6B36", tree="3A5A34", hill="5B7358", road="6A6C6C", paint="E8E8E4")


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
        clear = [i for i, s in enumerate(self.slots) if s in ("clear", "net")]
        tree = BVHTree.FromPolygons([v.co for v in me.vertices], [tuple(f.vertices) for f in me.polygons if f.material_index not in clear])
        dirs = []
        for i in range(rays):                                 # 반구에 고르게 (코사인 비중)
            t, r = 2.39996 * i, math.sqrt((i + 0.5) / rays)
            dirs.append((r * math.cos(t), r * math.sin(t), math.sqrt(1 - r * r)))
        out = me.color_attributes.new("AO", "FLOAT_COLOR", "CORNER").data
        for f in me.polygons:
            n = f.normal
            u = n.orthogonal().normalized()
            w = n.cross(u)
            world = [u * a + w * b + n * c for a, b, c in dirs]
            size = min((me.vertices[f.vertices[i]].co - me.vertices[f.vertices[i - 1]].co).length for i in range(len(f.vertices)))
            near = 0.7 if size > 4 else 0.0                   # 큰 면이 모서리에 덧댄 얇은 띠 때문에 통째로 어두워지지 않게
            for li in f.loop_indices:
                p = me.vertices[me.loops[li].vertex_index].co
                p = p.lerp(f.center, min(0.25, 0.12 / max((f.center - p).length, 1e-3))) + n * 0.01
                dark = 0.0
                for d in world:
                    hit = tree.ray_cast(p, d, reach)[3]
                    if hit is not None and hit >= near:
                        dark += 1 - hit / reach
                k = 1 - 0.80 * dark / rays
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
            me.materials.append(mat)
        me.polygons.foreach_set("material_index", self.m)
        uv = me.uv_layers.new(name="UVMap").data
        for f in me.polygons:
            n = f.normal
            k = math.hypot(n.x, n.y)
            tx, ty = (-n.y / k, n.x / k) if k > 1e-6 else (1.0, 0.0)
            for li in f.loop_indices:
                p = me.vertices[me.loops[li].vertex_index].co
                uv[li].uv = (p.x, p.y) if abs(n.z) > 0.7 else (p.x * tx + p.y * ty, p.z)
        me.update()
        if self.name.endswith("Shell"):
            self.shade(me)
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.collection.objects.link(ob)
        return ob


def at(r, deg, z=0.0):
    a = math.radians(deg)
    return (CX + r * math.cos(a), r * math.sin(a), z)


def lerp(table, x):
    xs = [p[0] for p in table]
    i = bisect.bisect_right(xs, x)
    if i == 0:
        return table[0][1]
    if i == len(xs):
        return table[-1][1]
    (a, p), (b, q) = table[i - 1], table[i]
    return p + (q - p) * (x - a) / (b - a)


pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))
stadiums = pack if isinstance(pack, list) else next(v for v in pack.values() if isinstance(v, list))
park = next(s for s in stadiums if s["id"] == "kbo:stadium_jamsil")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100


def fence_at(deg):
    r = lerp(FENCE, deg)
    return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


outfield = [fence_at(-45 + 90 * i / 72) for i in range(73)]
wall = outfield + FOUL_WALL + [(x, -y) for x, y in FOUL_WALL[-2::-1]]


def wall_r(deg):
    """중심에서 deg 방향으로 담장까지."""
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    best = 1e9
    for (x0, y0), (x1, y1) in zip(wall, wall[1:] + wall[:1]):
        dx, dy = x1 - x0, y1 - y0
        det = -c * dy + s * dx
        if abs(det) < 1e-9:
            continue
        t = (-(x0 - CX) * dy + y0 * dx) / det
        u = (c * y0 - s * (x0 - CX)) / det
        if t > 0 and -1e-6 <= u <= 1 + 1e-6:
            best = min(best, t)
    return best


shell, field, city = Mesh("SM_Jamsil_Shell"), Mesh("SM_Jamsil_Field"), Mesh("SM_Jamsil_City")
PAINT = ("navy", "table", "blue", "red", "orange", "green", "premium", "excite")   # 좌석 색 번호 (KbuJamsilSeats.inl)
runs = []      # 의자가 이어진 구간: (시작, 끝, 의자 수, 색 번호, 외야 여부)
seat_count = {}


def stand(key, d0, d1, block, rows, pitch, color, outfield_=False, skip=lambda d: False, step=1.0, hole=lambda d, r: False):
    """계단식 관중석. block: 블록 너비(도) 또는 경계 각도 목록. color(각도, 줄). rows: [(deg→앞 반지름 또는 None, deg→깊이, 높이)], hole: 출입구·단상 자리"""
    n = round((d1 - d0) / step)
    edges = block if isinstance(block, list) else [d0 + (d1 - d0) * i / round((d1 - d0) / block) for i in range(round((d1 - d0) / block) + 1)]
    blocks = len(edges) - 1
    for k, (front, depth, z) in enumerate(rows):
        below = rows[k - 1][2] if k else z - 0.6
        for i in range(n):
            a, b = d0 + i * step, d0 + (i + 1) * step
            ra, rb = front(a), front(b)
            if ra is None or rb is None or skip((a + b) / 2):
                continue
            ta, tb = depth(a), depth(b)
            shell.quad(at(ra, a, z), at(ra + ta, a, z), at(rb + tb, b, z), at(rb, b, z), "concrete")
            shell.quad(at(rb, b, below), at(ra, a, below), at(ra, a, z), at(rb, b, z), "step")
            for low, e, rad, t in ((True, a, ra, ta), (False, b, rb, tb)):  # 끝나는 곳의 옆면을 막는다
                o = e - step if low else e + step
                if not (d0 - 1e-6 <= o <= d1 + 1e-6 and front(o) is not None and not skip((e + o) / 2)):
                    q = [at(rad, e, max(0, z - 7)), at(rad + t, e, max(0, z - 7)), at(rad + t, e, z), at(rad, e, z)]
                    shell.quad(*(q if low else q[::-1]), "white")
        for b in range(blocks):
            lo, hi = edges[b], edges[b + 1]
            paint = color((lo + hi) / 2, k)
            desk = paint == "table" and (len(rows) - k) % 2 == 1     # 테이블석은 한 줄 걸러 탁자
            near = front((lo + hi) / 2) or front(lo + 0.1) or front(hi - 0.1)
            if not near or (paint == "table" and not all(front(lo + (hi - lo) * f) for f in (0.08, 0.3, 0.5, 0.7, 0.92))):
                continue                                                          # 탁자 줄은 블록 전체에 걸칠 때만 놓는다
            da, aisle = math.degrees(pitch / near), math.degrees(0.62 / near)
            chunk, shade = [], None
            count = int((hi - lo - 2 * aisle) / da)
            first = (lo + hi) / 2 - da * (count - 1) / 2
            for m in range(count + 1):
                d = first + m * da
                rad = front(d) if m < count else None
                ok = rad is not None and not skip(d) and not hole(d, rad)
                tint = PAINT.index(paint)
                if chunk and (not ok or len(chunk) == (4 if desk else 8)):
                    if desk:
                        p, q = chunk[0], chunk[-1]
                        yaw = math.atan2(q[1] - p[1], q[0] - p[0]) if len(chunk) > 1 else math.radians(d) + math.pi / 2
                        mid = [(p[i] + q[i]) / 2 for i in range(3)]
                        shell.box((mid[0], mid[1], z + 0.72), (math.dist(p, q) + 0.45, 0.42, 0.05), yaw, "rail" if key == "1층" else "red_ad" if d < 180 else "white")
                        shell.box((mid[0] + math.cos(math.radians(d) + math.pi) * 0.19, mid[1] + math.sin(math.radians(d) + math.pi) * 0.19, z + 0.52), (math.dist(p, q) + 0.45, 0.04, 0.40), yaw, "dark" if key == "1층" else "red_ad" if d < 180 else "white")
                        shell.box((mid[0], mid[1], z + 0.35), (0.12, 0.10, 0.70), yaw, "rail")
                    else:
                        runs.append((chunk[0], chunk[-1], len(chunk), shade, 1 if outfield_ else 0))
                        seat_count[key] = seat_count.get(key, 0) + len(chunk)
                    chunk = []
                if ok:
                    chunk.append(at(rad + depth(d) * 0.66, d, z))
                    shade = tint
    for b in range(blocks + 1):  # 통로: 반 계단, 노란 선, 난간
        d = min(max(edges[b], d0 + 0.45), d1 - 0.45)
        if skip(d):
            continue
        line = []
        for k, (front, depth, z) in enumerate(rows):
            rad = front(d)
            if rad is None or hole(d, rad):
                continue
            t, rise = depth(d), z - rows[k - 1][2] if k else 0
            a = math.radians(d)
            if k + 1 < len(rows) and rows[k + 1][0](d) is not None:
                up = rows[k + 1][2] - z
                shell.box(at(rad + t * 0.76, d, z + up / 4), (t * 0.48, 1.0, up / 2), a, "concrete")
            shell.box(at(rad + 0.03, d, z + 0.004), (0.05, 1.0, 0.008), a, "stripe")
            line.append(at(rad + t * 0.3, d, z))
        for i in range(0, len(line) - 1, 3):
            p, q = line[i], line[min(i + 3, len(line) - 1)]
            lift = lambda v, h: (v[0], v[1], v[2] + h)
            shell.beam(p, lift(p, 0.95), 0.05, "rail")
            shell.beam(lift(p, 0.95), lift(q, 0.95), 0.05, "rail")
            shell.beam(lift(p, 0.50), lift(q, 0.50), 0.035, "rail")
        if len(line) > 1:
            shell.beam(line[-1], (line[-1][0], line[-1][1], line[-1][2] + 0.95), 0.05, "rail")


def doorway(d, r, z, number=None, depth=3.0, slope=0.5, wing=0.95, plate=("sign", "paint"), cheek="concrete"):
    """관중석을 파낸 출입구. 앞(그라운드 쪽)은 트였고, 옆벽은 계단 기울기를 따라 올라가 안쪽 문에서 끝난다."""
    a = math.radians(d)
    off = lambda o, s, h: (at(r + o, d)[0] - math.sin(a) * s, at(r + o, d)[1] + math.cos(a) * s, z + h)
    high = slope * depth + 0.75
    steps = 4
    shell.box(off(depth / 2, 0, 0.01), (depth, 2 * wing, 0.02), a, "concrete")
    for k in range(steps):                                   # 계단 기울기를 따르는 옆벽
        o0, o1 = depth * k / steps, depth * (k + 1) / steps
        h = slope * o1 + 0.28
        for s_ in (-1, 1):
            shell.box(off((o0 + o1) / 2, wing * s_, h / 2 - 0.2), (o1 - o0, 0.26, h + 0.4), a, cheek)
    door = min(2.1, high - 0.25)
    shell.box(off(depth + 0.05, 0, high / 2), (0.18, 2 * wing + 0.16, high), a, cheek)
    shell.box(off(depth - 0.06, 0, door / 2), (0.06, 2 * wing - 0.6, door), a, "black")
    shell.box(off(depth - 0.11, 0, door + 0.06), (0.05, 0.5, 0.18), a, "exit")
    for s_ in (-1, 1):                                       # 난간: 옆벽 위와 안쪽 벽 위
        shell.beam(off(0, wing * s_, 0.75), off(depth, wing * s_, high + 0.75), 0.05, "rail")
        for k in range(4):
            o = depth * k / 3
            shell.beam(off(o, wing * s_, slope * o), off(o, wing * s_, slope * o + 0.78), 0.04, "rail")
        shell.beam(off(0.1, (wing - 0.12) * s_, 0.0), off(0.1, (wing - 0.12) * s_, 0.9), 0.04, "rail")
    shell.beam(off(depth, -wing, high + 0.75), off(depth, wing, high + 0.75), 0.05, "rail")
    if number:
        shell.box(off(depth - 0.05, 0, high - 0.02), (0.06, 1.5, 0.36), a, plate[0])
        shell.text(str(number), off(depth - 0.09, 0, high - 0.02), a + math.pi, 0.34, plate[1])


# --- 외야석: 담장 바로 뒤에서 바깥 벽까지 22줄 ---
OF_OUT = 96.6
of_front = lambda k: lambda d: wall_r(d) + 0.7 + (OF_OUT - wall_r(d) - 0.7) * k / OUTFIELD_ROWS
of_depth = lambda d: (OF_OUT - wall_r(d) - 0.7) / OUTFIELD_ROWS
OF_DOORS = [-45.0, -24.5, 24.5, 45.0]           # [배치도·사진] 외야 출입구 넷
of_hole = lambda d, r: any(abs(d - o) * math.radians(1) * r < 1.4 for o in OF_DOORS) and of_front(7)(d) - 0.1 < r < of_front(7)(d) + 3.3
eye = lambda d: abs(90 * math.sin(math.radians(d))) < EYE_HALF
stand("outfield", -GATE[0], GATE[0], 145 / 22, [(of_front(k), of_depth, WALL_H + 0.1 + 0.40 * k) for k in range(OUTFIELD_ROWS)],
      0.512, lambda d, k: "green", True, eye, 0.5, hole=lambda d, r: of_hole(d, r))
for d in OF_DOORS:
    r0 = of_front(7)(d)
    doorway(d, r0, WALL_H + 0.1 + 0.40 * 7, depth=3.2, slope=0.40 / of_depth(d))
OF_TOP = WALL_H + 0.1 + 0.40 * (OUTFIELD_ROWS - 1)
e = math.degrees(math.asin(EYE_HALF / 90))
for i in range(12):  # 전광판 아래 어두운 면
    a, b = -e + i * e / 6, -e + (i + 1) * e / 6
    shell.quad(at(wall_r(b) + 0.4, b, WALL_H), at(wall_r(a) + 0.4, a, WALL_H), at(94, a, 7.5), at(94, b, 7.5), "black")
for i in range(290):  # 외야 뒤 통로와 흰 난간벽, 광고띠
    a, b = -GATE[0] + i * 0.5, -GATE[0] + (i + 1) * 0.5
    shell.quad(at(OF_OUT, a, OF_TOP), at(R_OUT, a, OF_TOP), at(R_OUT, b, OF_TOP), at(OF_OUT, b, OF_TOP), "concrete")
    shell.quad(at(98.6, b, OF_TOP), at(98.6, a, OF_TOP), at(98.6, a, 13.2), at(98.6, b, 13.2), ("pad", "soft", "sign", "pad", "yellow", "white", "pad", "red_ad")[i // 9 % 8])
    shell.quad(at(R_OUT, a, 0), at(R_OUT, b, 0), at(R_OUT, b, 13.2), at(R_OUT, a, 13.2), "white")
    shell.quad(at(98.6, a, 13.2), at(R_OUT, a, 13.2), at(R_OUT, b, 13.2), at(98.6, b, 13.2), "white")

# --- 내야석: 1층·2층(파랑·주황·빨강), 3층(남색) ---
back = lambda d: abs(180 - d)                       # 홈 뒤 0, 양쪽 끝 104
D0, D1 = GATE[1], 360 - GATE[1]
PIT = (28.0, 41.8, -1.6, 24.2)                      # 더그아웃과 불펜이 있는 담장 구간
pit_lo = math.degrees(math.atan2(24.2, 1.6 + CX))
pit_hi = math.degrees(math.atan2(41.8, CX - 28.0))
HIGH = 69.0                                         # 여기까지는 1층이 더그아웃 지붕 높이에서 시작한다 [2026 개막전 사진]
in_pit = lambda d: 28.01 < back(d) <= HIGH + 0.01
Z1 = lambda d: (2.9, 0.24) if back(d) <= HIGH + 0.01 else (1.4, 0.22)   # 1층 첫 줄 높이, 한 줄 높이 (어림)
front1 = lambda d: wall_r(d) + (6.4 if in_pit(d) else 0.8)
r23 = lambda d: lerp([(0, 74.0), (60, 76.0), (80, 80.0), (104, 87.0)], back(d))
r3f = lambda d: lerp([(0, 74.0), (60, 75.5), (80, 77.5), (104, 79.5)], back(d)) - 0.90 * ((back(d) < 17.5) + (back(d) < 20.5))   # 3층 앞 끝: 가운데가 두 줄 더 내려온다 [사진. 실제는 다섯 줄쯤]
R12 = [(0, 67.5), (30, 67.6), (46, 66.6), (56, 66.2), (66, 67.2), (76, 67.4), (84, 68.5), (92, 70.5), (100, 74.5), (104, 78.0)]


@functools.lru_cache(None)
def r12(d):
    """2층 앞선: 홈 뒤는 줄 수가 일정하고 양쪽으로 매끈하게 낮아지는 곡선 [사진]. 값은 어림"""
    return sum(lerp(R12, min(104.0, abs(back(d) + o))) for o in range(-4, 5)) / 9




def clip(f, lo, hi):
    def g(d):
        r = f(d)
        return r if lo(d) - 1e-6 <= r <= hi(d) + 1e-6 else None
    return g


# [배치도] 2026년 구단 배치도에서 읽은 블록 경계(홈 뒤에서 잰 각도). 1층 101~122, 2층 201~226, 가운데는 프리미엄석
EDGE1 = [17, 22.5, 28, 35.5, 43, 51, 60, 69, 77, 84, 90.5, 97, 104]
EDGE2 = [17, 23.5, 31, 38.5, 45.5, 53, 59.5, 66.5, 73, 79, 85, 91, 97, 104]
PREM = 17.0                                        # 가운데 프리미엄석의 반각. 여기에는 2층이 없다 [2026 개막전 사진]
SIDES = ((D0, 180 - PREM), (180 + PREM, D1))
halves = lambda e: ((*SIDES[0], [180 - x for x in e[::-1]]), (*SIDES[1], [180 + x for x in e]))
lower = lambda d, k: "excite" if k < 3 and back(d) > 69.5 else "table" if back(d) < 43 else "blue" if back(d) < 60 else "red"
upper = lambda d, k: "table" if back(d) < 31 else "blue" if back(d) < 53 else "orange" if back(d) < 79 else "red"
T3, H3 = 0.90, 0.47                                # 3층 한 줄의 깊이와 높이
t85, t90 = (lambda d: 0.85), (lambda d: T3)
STAGE = 66.5                                       # 응원단상: 206·207, 220·221 블록 경계 [배치도]
stage = lambda d, r: abs(back(d) - STAGE) < 5.6 and r12(d) - 5.0 < r < r12(d) + 1.2
BLOCK2 = [(180 - (a + b) / 2, 214 - i - 1) for i, (a, b) in enumerate(zip(EDGE2, EDGE2[1:]))] + [(180 + (a + b) / 2, 214 + i) for i, (a, b) in enumerate(zip(EDGE2, EDGE2[1:]))]
DOORS2 = {d: n for d, n in BLOCK2 if n % 2 == 1 and abs(back(d) - STAGE) > 6}
DOORS3 = [D0 + 208 / 34 * b for b in range(1, 34)]           # 계단 줄 위 [사진]
door3_r = lambda d: TOP_R - T3 * (16 if back(d) < 85 else 8)


def hole2(d, r):
    if stage(d, r):
        return True
    o = min(DOORS2, key=lambda k: abs(k - d))
    return abs(d - o) * math.radians(1) * r < 1.4 and r < r12(d) + 4.2


def hole3(d, r):
    o = min(DOORS3, key=lambda k: abs(k - d))
    return abs(d - o) * math.radians(1) * r < 1.4 and door3_r(o) - 0.1 < r < door3_r(o) + 3.2


for e0, e1, z0_, up_ in ((PREM, 28, 2.9, 0.24), (28, HIGH, 2.9, 0.24), (HIGH, 104, 1.4, 0.22)):
    e_ = [e for e in EDGE1 if e0 <= e <= e1]
    rows1 = [(clip(lambda d, k=k: front1(d) + 0.85 * k, front1, lambda d: r12(d) - 1.9), t85, z0_ + up_ * k) for k in range(24)]
    if e0 > PREM:                                  # 맞닿는 각도에서는 바깥쪽 담장을 따른다
        edge_ = lambda d, e0=e0: d + (0.6 if d > 180 else -0.6) if abs(back(d) - e0) < 0.02 else d
        rows1 = [(lambda d, f=f, edge_=edge_: f(edge_(d)), t, z) for f, t, z in rows1]
    for d0_, d1_, e__ in ((180 - e1, 180 - e0, [180 - x for x in e_[::-1]]), (180 + e0, 180 + e1, [180 + x for x in e_])):
        stand("1층", d0_, d1_, e__, rows1, 0.48, lower, hole=stage)
deck2 = [(clip(lambda d, k=k: r23(d) - 2.0 - 0.85 * k, r12, r23), t85, 10.3 - 0.36 * k) for k in range(17, -1, -1)]
for d0_, d1_, e_ in halves(EDGE2):
    stand("2층", d0_, d1_, e_, deck2, 0.486, upper, hole=hole2)
# 가운데 프리미엄석: 높은 백스톱 벽 위로 여덟 줄, 좁은 블록 열 개와 넓은 계단, 줄마다 검은 책상 [2026 개막전 사진]. 치수는 어림
PT, PH, PZ, PN = 1.15, 0.44, 3.05, 8
pre_r = lambda k: lambda d: wall_r(d) + 0.55 + PT * k
EDGEP = [180 - 16.6 + 33.2 * (x - 370) / 1065 for x in (370, 467, 569, 672, 792, 902, 1014, 1130, 1239, 1335, 1435)]   # 개막전 사진에서 잰 블록 경계(픽셀)
stand("프리미엄", 180 - PREM, 180 + PREM, EDGEP, [(pre_r(k), lambda d: PT, PZ + PH * k) for k in range(PN)], 0.50, lambda d, k: "premium")


deck3 = [(clip(lambda d, k=k: TOP_R - T3 * (k + 1), r3f, lambda d: TOP_R), t90, TOP_Z - H3 * k) for k in range(26, -1, -1)]
stand("3층", D0, D1, 208 / 34, deck3, 0.5205, lambda d, k: "navy", hole=hole3)


def band(r, d0, d1, z0, z1, color, inward=True, step=1.0):
    n = round((d1 - d0) / step)
    for i in range(n):
        a, b = d0 + (d1 - d0) * i / n, d0 + (d1 - d0) * (i + 1) / n
        ra, rb = (r(a), r(b)) if callable(r) else (r, r)
        za, zb, ya, yb = (z0(a), z0(b), z1(a), z1(b)) if callable(z0) else (z0, z0, z1, z1)
        q = [at(rb, b, zb), at(ra, a, za), at(ra, a, ya), at(rb, b, yb)]
        shell.quad(*(q if inward else q[::-1]), color)


def ring(r0, r1, d0, d1, z0, z1, color, up=True, step=1.0):
    n = round((d1 - d0) / step)
    for i in range(n):
        a, b = d0 + (d1 - d0) * i / n, d0 + (d1 - d0) * (i + 1) / n
        f = lambda r, d: r(d) if callable(r) else r
        h = lambda z, d: z(d) if callable(z) else z
        q = [at(f(r0, a), a, h(z0, a)), at(f(r1, a), a, h(z1, a)), at(f(r1, b), b, h(z1, b)), at(f(r0, b), b, h(z0, b))]
        shell.quad(*(q if up else q[::-1]), color)


z3 = lambda d: TOP_Z - H3 * (TOP_R - T3 - r3f(d)) / T3   # 3층 앞 끝의 바닥 (매끈하게)
z1top = lambda d: Z1(d)[0] + Z1(d)[1] * math.floor(max(0.0, r12(d) - 1.9 - front1(d)) / 0.85)
z2low = lambda d: 10.3 - 0.36 * math.floor((r23(d) - 2.0 - r12(d)) / 0.85)
z2run = lambda d: 10.3 - 0.36 * (r23(d) - 2.0 - r12(d)) / 0.85
# 1층과 2층 사이: 통로와 흰 벽 (+ 레드석 2층 아래 띠전광판)
for lo, hi in SIDES:
    band(r12, lo, hi, z1top, z2run, "white")
for lo, hi in SIDES:
    ring(lambda d: r12(d) - 1.95, r12, lo, hi, lambda d: z1top(d) - 0.02, lambda d: z1top(d) - 0.02, "concrete")   # 1층 뒤 통로
for lo, hi in ((D0, 180 - STAGE - 5.5), (180 - STAGE + 5.5, 180 - PREM), (180 + PREM, 180 + STAGE - 5.5), (180 + STAGE + 5.5, D1)):     # 2층 앞 난간벽
    band(lambda d: r12(d) - 0.03, lo, hi, lambda d: z2run(d) - 0.35, lambda d: z2run(d) + 0.6, "white")
    band(lambda d: r12(d) + 0.12, lo, hi, lambda d: z2run(d) - 0.1, lambda d: z2run(d) + 0.6, "white", False)
    ring(lambda d: r12(d) - 0.03, lambda d: r12(d) + 0.12, lo, hi, lambda d: z2run(d) + 0.6, lambda d: z2run(d) + 0.6, "white")
for lo, hi in SIDES:
    ring(r12, lambda d: r12(d) + 0.95, lo, hi, lambda d: z2low(d) - 0.01, lambda d: z2low(d) - 0.01, "concrete")
for lo, hi in ((D0, 180 - 62), (180 + 62, D1)):
    band(lambda d: r12(d) - 0.06, lo, hi, lambda d: z2run(d) - 0.9, lambda d: z2run(d) - 0.3, "ribbon")
# 2층과 3층 사이: 기자실·스카이박스 띠, 3층 앞 난간, 네이비석 하단 띠전광판
for lo, hi in SIDES:
    ring(lambda d: r23(d) - 1.2, lambda d: r23(d) + 0.1, lo, hi, 10.3, 10.3, "concrete")
    band(lambda d: r23(d) + 0.1, lo, hi, lambda d: 10.3, lambda d: z3(d) - 0.8, "glass")
band(lambda d: r3f(d) - 0.25, D0, D1, lambda d: z3(d) - 0.9, lambda d: z3(d) + 1.1, "white")
band(lambda d: r3f(d) - 0.10, D0, D1, lambda d: z3(d) - 0.9, lambda d: z3(d) + 1.1, "white", False)
ring(lambda d: r3f(d) - 0.25, lambda d: r3f(d) - 0.10, D0, D1, lambda d: z3(d) + 1.1, lambda d: z3(d) + 1.1, "white")
ring(lambda d: r3f(d) - 0.25, lambda d: r23(d) + 0.2, D0, D1, lambda d: z3(d) - 0.9, lambda d: z3(d) - 0.9, "concrete", False)
ring(r3f, lambda d: r3f(d) + 1.0, D0, D1, lambda d: z3(d) - 0.02, lambda d: z3(d) - 0.02, "concrete")
for lo, hi in ((180 - 50, 180 - 24), (180 + 24, 180 + 50)):   # 띠전광판은 가운데를 비우고 양옆에 [사진]
    band(lambda d: r3f(d) - 0.31, lo, hi, lambda d: z3(d) - 0.8, lambda d: z3(d) + 0.1, "ribbon")
for i, d in enumerate(DOORS3):  # 3층 출입구와 앞 난간벽의 블록 번호 (301 이 1루 쪽 끝)
    r = door3_r(d)
    doorway(d, r, TOP_Z - H3 * round((TOP_R - r) / T3 - 1), f"{301 + i} {302 + i}", depth=3.0, slope=H3 / T3, plate=("yellow", "dark"), cheek="white")
for d in DOORS2:
    doorway(d, r12(d) + 0.9, z2low(d), DOORS2[d], depth=3.2, slope=0.36 / 0.85)
ring(TOP_R, TOP_R + 1.2, D0, D1, TOP_Z, TOP_Z, "concrete")
for lo, hi in ((D0 + 1, 180 - 70), (180 + 70, D1 - 1)):   # 익사이팅존(담장 앞 세 줄)과 레드석 사이의 낮은 벽
    for inward in (True, False):
        band(lambda d: front1(d) + (2.52 if inward else 2.60), lo, hi, lambda d: 1.6, lambda d: 2.9, "pad", inward)
    ring(lambda d: front1(d) + 2.52, lambda d: front1(d) + 2.60, lo, hi, 2.9, 2.9, "white")
# 강화 유리 난간: 2층 앞, 3층 앞
for low2, f, z in ((True, lambda d: r12(d) + 0.05, lambda d: z2run(d) + 0.6), (False, lambda d: r3f(d) - 0.18, lambda d: z3(d) + 1.1)):
    tall = 0.45 if low2 else 0.35
    for i in range(208):
        a, b = D0 + i, D0 + i + 1
        if low2 and back((a + b) / 2) < PREM or low2 and stage((a + b) / 2, r12(a)):
            continue
        za, zb = z(a), z(b)
        shell.quad(at(f(b), b, zb), at(f(a), a, za), at(f(a), a, za + tall), at(f(b), b, zb + tall), "clear")
        shell.beam(at(f(a), a, za), at(f(a), a, za + tall), 0.04, "steel")
        shell.beam(at(f(a), a, za + tall), at(f(b), b, zb + tall), 0.04, "steel")
# 홈 뒤 가운데: 프리미엄석 뒤 통로 → 나무색 벽 → 3층 아래로 들어간 중계실(가운데 유리)과 기자석(양옆) [2026 개막전 사진]
lo, hi = 180 - PREM, 180 + PREM
WOOD_R, WALK_Z, DESK_Z = 73.2, PZ + PH * (PN - 1), 7.6
CEIL = z3(180) - 0.95
ring(lambda d: pre_r(PN)(d) - 0.05, WOOD_R, lo, hi, WALK_Z, WALK_Z, "concrete")
band(WOOD_R, lo, hi, WALK_Z, DESK_Z + 0.55, "wood")
band(WOOD_R + 0.18, lo, hi, DESK_Z - 0.1, DESK_Z + 0.55, "wood", False)
ring(WOOD_R - 0.04, WOOD_R + 0.22, lo, hi, DESK_Z + 0.55, DESK_Z + 0.55, "white")
for i in range(35):                                                       # 나무판 이음매
    e = lo + i
    shell.beam(at(WOOD_R - 0.01, e, WALK_Z), at(WOOD_R - 0.01, e, DESK_Z + 0.5), 0.03, "bench")
ring(WOOD_R, 79.5, lo, hi, DESK_Z, DESK_Z, "concrete")
ring(WOOD_R + 0.6, 79.5, lo, hi, CEIL, CEIL, "booth", False)
for e, s_ in ((lo, 1), (hi, -1)):                                         # 양 끝의 흰 벽: 계단을 따라 올라 3층에 닿는다
    a = math.radians(e)
    for k in range(PN + 3):
        z = PZ + PH * min(k, PN - 1) + 1.0
        shell.box(at(pre_r(k)(e) + PT / 2, e, z / 2 + 0.5), (PT + 0.02, 0.28, z - 1.0), a, "white")
    shell.box(at((WOOD_R + 79.5) / 2, e, (WALK_Z + CEIL) / 2), (79.5 - WOOD_R, 0.35, CEIL - WALK_Z), a, "white")
MID = 6.0                                                                 # 가운데 중계실의 반각
for a0, a1, r_ in ((lo, 180 - MID - 1.6, 77.6), (180 - MID, 180 + MID, 74.6), (180 + MID + 1.6, hi, 77.6)):
    mid_ = r_ < 76
    band(r_, a0, a1, DESK_Z, DESK_Z + 0.8, "booth" if mid_ else "wood")     # 창 아래 벽
    ring(r_ - 0.10, r_ + 0.35, a0, a1, DESK_Z + 0.8, DESK_Z + 0.8, "white")
    band(r_, a0, a1, CEIL - 0.25, CEIL, "booth")                            # 창 위 벽
    band(r_, a0, a1, DESK_Z + 0.8, CEIL - 0.25, "clear")
    band(r_ + 1.9, a0, a1, DESK_Z, CEIL, "soft")                            # 방 안쪽 벽
    count = max(2, round((a1 - a0) / 2.4))
    for i in range(count + 1):
        e = a0 + (a1 - a0) * i / count
        a = math.radians(e)
        shell.box(at(r_, e, (DESK_Z + CEIL) / 2), (0.16, 0.14 if 0 < i < count else 0.4, CEIL - DESK_Z), a, "steel")
        if i in (0, count):
            shell.box(at(r_ + 0.95, e, (DESK_Z + CEIL) / 2), (1.9, 0.14, CEIL - DESK_Z), a, "white")
        if i < count:
            c = e + (a1 - a0) / count / 2
            a = math.radians(c)
            shell.box(at(r_ + 0.55, c, DESK_Z + 0.82), (0.6, 2.6, 0.06), a, "tabletop")
            for m in (-0.6, 0.6):
                p = at(r_ + 0.5, c, DESK_Z + 1.00)
                shell.box((p[0] - math.sin(a) * m, p[1] + math.cos(a) * m, p[2]), (0.05, 0.5, 0.32), a, "black")
            shell.box(at(r_ + 1.84, c, DESK_Z + 1.35), (0.05, 1.1, 0.6), a, "panel" if i % 2 else "sign")
            shell.box(at(r_ + 1.0, c, CEIL - 0.08), (0.28, 1.8, 0.05), a, "lamp")
for e in (180 - MID - 0.8, 180 + MID + 0.8):                              # 중계실과 기자석 사이 문
    shell.box(at(77.6, e, (DESK_Z + CEIL) / 2), (0.1, 2.2, CEIL - DESK_Z), math.radians(e), "black")
for a0, a1 in ((lo + 0.8, 180 - MID - 1.9), (180 + MID + 1.9, hi - 0.8)):  # 기자석: 회색 의자 두 줄과 흰 탁자
    for row, (rr, z) in enumerate(((74.9, DESK_Z), (76.5, DESK_Z + 0.3))):
        if row:
            ring(75.9, 77.6, a0, a1, z, z, "concrete")
            band(75.9, a0, a1, DESK_Z, z, "step")
        for g in range(3):
            c = a0 + (a1 - a0) * (g + 0.5) / 3
            half = math.degrees(0.78 / rr)
            runs.append((at(rr, c - half, z), at(rr, c + half, z), 4, PAINT.index("excite"), 0))
            a = math.radians(c)
            shell.box(at(rr - 0.62, c, z + 0.74), (0.42, 2.3, 0.05), a, "white")
            shell.box(at(rr - 0.62, c, z + 0.37), (0.10, 0.10, 0.74), a, "steel")
for b in range(10):                                                       # 프리미엄석의 검은 책상
    e0, e1 = EDGEP[b], EDGEP[b + 1]
    for k in range(PN):
        rr, z, c = pre_r(k)((e0 + e1) / 2), PZ + PH * k, (e0 + e1) / 2
        wide = math.radians(e1 - e0) * rr - 1.15
        yaw = math.atan2(at(pre_r(k)(e1 - 0.3), e1 - 0.3)[1] - at(pre_r(k)(e0 + 0.3), e0 + 0.3)[1], at(pre_r(k)(e1 - 0.3), e1 - 0.3)[0] - at(pre_r(k)(e0 + 0.3), e0 + 0.3)[0])
        shell.box(at(rr + 0.14, c, z + 0.70), (wide, 0.30, 0.04), yaw, "rail")
        shell.box(at(rr + 0.02, c, z + 0.52), (wide, 0.04, 0.38), yaw, "dark")
# 기자실·관람실 창틀
for i in range(105):
    d = D0 + 2 * i
    if back(d) < PREM:
        continue
    shell.beam(at(r23(d) + 0.02, d, 10.3), at(r23(d) + 0.02, d, z3(d) - 0.8), 0.14, "white" if i % 4 == 0 else "steel")
# 응원단상 (2024년에 넓힌 크기는 공개된 값이 없어 어림)
for side_, name in ((-1, "1루 응원단상"), (1, "3루 응원단상")):
    d = 180 + side_ * STAGE
    a = math.radians(d)
    r, z = r12(d), z2low(d) + 0.9
    q = lambda o, s_, h: (at(r + o, d)[0] - math.sin(a) * s_, at(r + o, d)[1] + math.cos(a) * s_, z + h)
    shell.box(q(-1.9, 0, -0.9), (3.6, 13.0, 1.8), a, "white")
    shell.box(q(-1.9, 0, 0.02), (3.4, 12.8, 0.05), a, "white")
    shell.box(q(0.05, 0, -0.45), (0.08, 12.8, 0.8), a, "ribbon")
    shell.box(q(-3.74, 0, -0.55), (0.06, 9.0, 0.95), a, "sign")
    shell.text(name, q(-3.79, 0, -0.55), a + math.pi, 0.72, "paint")
    for k in range(9):                            # 앞 낮은 난간과 북·음향 탁자
        shell.beam(q(-3.6, -4.4 + 1.1 * k, 0), q(-3.6, -4.4 + 1.1 * k, 0.55), 0.05, "rail")
    shell.beam(q(-3.6, -4.4, 0.55), q(-3.6, 4.4, 0.55), 0.05, "rail")
    shell.box(q(-0.8, 3.4, 0.4), (0.7, 1.8, 0.8), a, "dark")
    shell.box(q(-0.8, 3.4, 0.86), (0.5, 1.4, 0.10), a, "steel")
    for o in (-3.6, -2.5):
        shell.box(q(-0.9, o, 0.45), (0.8, 0.8, 0.9), a, "red_ad")
        shell.box(q(-0.9, o, 0.92), (0.7, 0.7, 0.04), a, "white")
    for s_ in (-5.6, 5.6):
        shell.box(q(-1.2, s_, 0.50), (0.9, 0.9, 0.95), a, "black")
        shell.box(q(-1.2, s_, 1.42), (0.8, 0.8, 0.85), a, "black")
        shell.box(q(-2.6, s_ * 0.78, 0.25), (0.6, 0.8, 0.42), a, "black")
        for o in (-3.4, -0.3):
            shell.beam(q(o, s_ * 1.14, 0), q(o, s_ * 1.14, 1.0), 0.06, "rail")
        shell.beam(q(-3.4, s_ * 1.14, 1.0), q(-0.3, s_ * 1.14, 1.0), 0.06, "rail")
        for o in (-1.5, -0.9):                    # 스피커 받침
            shell.beam(q(o, s_, -1.8), q(o, s_, 0.05), 0.10, "steel")
        shell.beam(q(-3.6, s_ * 0.5, -1.8), q(-3.6, s_ * 0.5, 0.0), 0.14, "steel")
        for k in range(4):
            shell.box(q(-2.0, s_ + math.copysign(1.1 + 0.32 * k, s_), -0.40 - 0.45 * k), (1.6, 0.34, 0.8), a, "concrete")

# --- 바깥: 뒷벽, 흰 콘크리트 띠와 기둥 ---
band(TOP_R + 0.2, D0, D1, 9.5, TOP_Z + 1.0, "concrete")
band(TOP_R + 0.4, D0, D1, 9.5, TOP_Z, "concrete", False)
band(90.0, D0, D1, 0.0, 9.5, "dark", False)
ring(89.9, 101.0, -180, 180, 0.12, 0.12, "concrete")            # 1층 통로 바닥 (그라운드 잔디가 비치지 않게)
ring(90.0, TOP_R + 0.4, D0, D1, 9.5, 9.5, "concrete", False)
for z0, z1, r in ((19.6, 21.2, 100.2), (22.9, 23.5, 100.2), (6.2, 7.6, 101.5)):
    band(r, D0, D1, z0, z1, "white", False)
    band(r - 0.5, D0, D1, z0, z1, "white")
    ring(r - 0.5, r, D0, D1, z1, z1, "white")
    ring(r - 0.5, r, D0, D1, z0, z0, "white", False)
ring(90.0, 101.4, D0, D1, 6.3, 6.3, "concrete")
for i in range(37):
    d = D0 + 208 * i / 36
    a = math.radians(d)
    shell.box(at(94.0, d, 5.0), (1.2, 1.0, 10.0), a, "white")
    shell.box(at(99.9, d, 22.0), (1.0, 0.8, 5.4), a, "white")
    shell.beam(at(94.2, d, 9.4), at(99.8, d, 19.6), 1.0, "white")
for lo, hi in ((5.0, 7.7), (8.9, 11.5)):                  # 외야 외벽: 트인 복도 두 층
    band(R_OUT + 0.06, -GATE[0], GATE[0], lo, hi, "dark", False)
    for z in (lo, hi):
        for r0, r1, up, zz in ((R_OUT, R_OUT + 0.55, True, z + 0.15), (R_OUT, R_OUT + 0.55, False, z - 0.15)):
            ring(r0, r1, -GATE[0], GATE[0], zz, zz, "white", up)
        band(R_OUT + 0.55, -GATE[0], GATE[0], z - 0.15, z + 0.15, "white", False)
    for i in range(145):
        a, b = -GATE[0] + i, -GATE[0] + i + 1
        shell.beam(at(R_OUT + 0.45, a, lo + 1.15), at(R_OUT + 0.45, b, lo + 1.15), 0.07, "steel")
for s in (1, -1):                                          # 내야와 외야 사이: 2층 통로에서 외야석 위로 오르는 계단
    d = s * (GATE[0] + GATE[1]) / 2
    a = math.radians(d)
    r_lo, r_hi = wall_r(d) + 3.0, 96.2
    for o in range(34):
        f0, f1 = o / 34, (o + 1) / 34
        r, z = r_lo + (r_hi - r_lo) * (f0 + f1) / 2, 3.2 + (OF_TOP - 3.2) * f1
        shell.box(at(r, d, z / 2), ((r_hi - r_lo) / 34, 2.6, z), a, "concrete")
        shell.box(at(r - (r_hi - r_lo) / 68 + 0.03, d, z + 0.004), (0.05, 2.6, 0.008), a, "stripe")
    side_at = lambda r, w, z: (at(r, d)[0] - math.sin(a) * w, at(r, d)[1] + math.cos(a) * w, z)
    for w in (-1.3, 1.3):
        for h in (0.5, 1.0):
            shell.beam(side_at(r_lo, w, 3.2 + h), side_at(r_hi, w, OF_TOP + h), 0.06, "rail")
        for k in range(9):
            f = k / 8
            shell.beam(side_at(r_lo + (r_hi - r_lo) * f, w, 3.2 + (OF_TOP - 3.2) * f), side_at(r_lo + (r_hi - r_lo) * f, w, 4.2 + (OF_TOP - 3.2) * f), 0.06, "rail")
    shell.box(at((r_hi + R_OUT) / 2, d, OF_TOP - 0.1), (R_OUT - r_hi, 6.4, 0.2), a, "concrete")
    shell.box(at(wall_r(d) + 1.6, d, 1.6), (2.8, 4.6, 3.2), a, "concrete")
    e = s * GATE[1]                                        # 내야석 끝벽: 층마다 문과 안내판
    ea = math.radians(e)
    on = lambda r, z: (at(r, e)[0] + math.sin(ea) * 0.07 * s, at(r, e)[1] - math.cos(ea) * 0.07 * s, z)
    for r, z, w, h, c in ((90.5, 11.2, 2.4, 2.3, "black"), (84.5, 8.6, 2.4, 2.2, "black"), (93.0, 17.6, 1.6, 2.2, "black"), (87.6, 13.6, 4.6, 1.1, "sign")):
        shell.box(on(r, z), (w, 0.10, h), ea, c)
        if c == "black":
            shell.box(on(r, z + h / 2 + 0.12), (w + 0.5, 0.5, 0.16), ea, "white")
    for k in range(7):
        shell.beam(on(81.0 + 2.2 * k, 9.2 + 1.2 * k), on(81.0 + 2.2 * k, 10.2 + 1.2 * k), 0.06, "rail")
    shell.beam(on(81.0, 10.2), on(94.2, 17.4), 0.06, "rail")
for i in range(25):  # 외야 바깥 기둥
    d = -GATE[0] + 145 * i / 24
    shell.box(at(R_OUT + 0.3, d, 6.6), (0.7, 0.9, 13.2), math.radians(d), "white")

# --- 출입구 일곱과 바깥 경사로 넷 [배치도] ---
def ramp(side, top, low):
    """2층 통로(6.3m)에서 내려와 한 번 꺾어 되돌아오는 경사로. top, low: 홈 뒤에서 잰 각도"""
    n, run = 16, low - top
    for lane, (r0, r1, za, zb) in enumerate(((101.5, 106.3, 6.3, 3.3), (106.7, 111.5, 0.1, 3.3))):
        for i in range(n):
            a, b = [180 - side * (top + run * t / n) for t in (i, i + 1)]
            ha, hb = za + (zb - za) * i / n, za + (zb - za) * (i + 1) / n
            flip = (b > a)
            put = lambda q, c: shell.quad(*(q if flip else q[::-1]), c)
            put([at(r0, a, ha), at(r1, a, ha), at(r1, b, hb), at(r0, b, hb)], "paving")
            put([at(r0, b, max(0, hb - 0.5)), at(r1, b, max(0, hb - 0.5)), at(r1, a, max(0, ha - 0.5)), at(r0, a, max(0, ha - 0.5))], "white")
            for r in (r0, r1):
                for s_ in (1, -1):
                    q = [at(r + 0.1 * s_, a, max(0, ha - 0.5)), at(r + 0.1 * s_, b, max(0, hb - 0.5)), at(r + 0.1 * s_, b, hb + 1.1), at(r + 0.1 * s_, a, ha + 1.1)]
                    put(q if s_ > 0 else q[::-1], "white")
                put([at(r - 0.1, a, ha + 1.1), at(r + 0.1, a, ha + 1.1), at(r + 0.1, b, hb + 1.1), at(r - 0.1, b, hb + 1.1)], "white")
            if i % 4 == 2 and ha > 1.5:
                shell.box(at((r0 + r1) / 2, a, ha / 2 - 0.3), (3.0, 0.6, ha - 0.4), math.radians(a), "white")
    e = 180 - side * (low + (1.6 if low > top else -1.6))
    shell.box(at(106.5, e, 3.05), (10.2, 6.2, 0.5), math.radians(e), "paving")
    shell.box(at(106.5, e, 1.4), (6.0, 0.8, 2.8), math.radians(e), "white")
    f = 180 - side * (low + (3.3 if low > top else -3.3))
    shell.box(at(106.5, f, 3.6), (10.4, 0.2, 1.6), math.radians(f), "white")


for side in (1, -1):
    ramp(side, 50, 69)
    ramp(side, 32, 15)
for deg, word, r, z in ((180, "1-1 GATE  중앙문", 101.62, 6.9), (180 - 47, "2-3 GATE  1루 출입구", 101.62, 6.9), (180 + 47, "2-1 GATE  3루 출입구", 101.62, 6.9),
                        (74.2, "1-5 GATE", 100.4, 5.0), (-74.2, "1-2 GATE", 100.4, 5.0), (43, "1-4 GATE  외야 1루", 100.4, 5.0), (-43, "1-3 GATE  외야 3루", 100.4, 5.0)):
    a = math.radians(deg)
    wide = 0.62 * len(word) + 1.0
    shell.box(at(r, deg, z), (0.12, wide, 1.3), a, "sign")
    shell.text(word, at(r + 0.09, deg, z), a, 0.85, "paint")
    if r < 101:                                   # 외야 벽의 문
        shell.box(at(R_OUT + 0.15, deg, 1.9), (0.5, 7.0, 3.8), a, "dark")
        for k in (-1, 0, 1):
            shell.box((at(100.1, deg)[0] - math.sin(a) * 3.5 * k, at(100.1, deg)[1] + math.cos(a) * 3.5 * k, 2.0), (0.5, 0.4, 4.0), a, "white")
        shell.box(at(101.0, deg, 4.15), (2.2, 8.0, 0.25), a, "white")

# --- 지붕: 내야 전체, 홈 뒤가 가장 넓다 ---
roof_in = lambda d: lerp([(0, 79.5), (60, 81.5), (104, 89.0)], back(d))
ring(roof_in, 100.4, D0, D1, 27.0, 25.0, "roof")
ring(roof_in, 100.4, D0, D1, 26.8, 24.75, "dark", False)
band(roof_in, D0, D1, 25.75, 27.1, "fascia")                                        # 앞을 두르는 청회색 금속 띠 [2026 개막전 사진]
band(lambda d: roof_in(d) + 0.25, D0, D1, 25.75, 27.0, "dark", False)
ring(roof_in, lambda d: roof_in(d) + 0.25, D0, D1, 25.75, 25.75, "dark", False)
for i in range(209):                                                               # 띠의 세로 이음
    d = D0 + i
    shell.beam(at(roof_in(d) - 0.01, d, 25.78), at(roof_in(d) - 0.01, d, 27.06), 0.035, "seam")
for i in range(53):
    d = D0 + 4 * i
    shell.beam(at(roof_in(d), d, 27.06), at(100.4, d, 25.06), 0.22, "seam")
for i in range(35):                                                                # 아랫면은 매끈한 검은색. 기둥마다 굵은 받침팔이 앞으로 뻗는다 [사진]
    d = min(max(D0 + 208 * i / 34, D0 + 0.5), D1 - 0.5)
    a = math.radians(d)
    shell.box(at(95.7, d, (TOP_Z + 24.3) / 2), (0.9, 0.95, 24.3 - TOP_Z), a, "white")
    tip = roof_in(d) + 3.0
    for k in range(4):
        f0, f1 = k / 4, (k + 1) / 4
        g = lambda f: at(95.6 + (tip - 95.6) * f, d, 24.15 + (26.15 - 24.15) * f ** 0.8)
        shell.beam(g(f0), g(f1), 0.95 - 0.2 * k, "truss")
    for side_ in (-1, 1):                                                          # 기둥에서 옆으로 벌어지는 빗받침
        e = d + 2.3 * side_
        if D0 < e < D1:
            mid_r = 95.6 + (tip - 95.6) * 0.62
            shell.beam(at(95.4, d, 23.9), at(mid_r, e, 25.62), 0.34, "truss")
    if i % 3 == 1:                                                                 # 받침팔 끝의 스피커와 투광등
        shell.box(at(tip + 1.0, d, 25.5), (0.7, 0.9, 0.6), a, "steel")

for f, w_ in ((0.12, 0.34), (0.42, 0.22), (0.62, 0.34), (0.84, 0.22)):             # 지붕을 도는 주보와 가로보
    for i in range(104):
        a, b = D0 + 2 * i, D0 + 2 * i + 2
        g = lambda d: at(roof_in(d) + (99.0 - roof_in(d)) * f, d, 26.55 - 1.85 * f)
        shell.beam(g(a), g(b), w_, "truss")

# 지붕 끝에서 외야 윗벽까지 비스듬히 내려오는 흰 덮개 [사진]. 폭과 길이는 어림
CAP = (50.0, 76.0)
for s in (1, -1):
    lo, hi = (CAP[0], CAP[1]) if s > 0 else (-CAP[1], -CAP[0])
    cap_z = lambda d: lerp([(CAP[0], 13.3), (58.0, 15.2), (CAP[1], 24.8)], abs(d))
    ring(97.0, 100.5, lo, hi, lambda d: cap_z(d) + 0.4, cap_z, "white")
    ring(97.0, 100.5, lo, hi, lambda d: cap_z(d) + 0.1, lambda d: cap_z(d) - 0.3, "concrete", False)
    band(97.0, lo, hi, lambda d: cap_z(d) + 0.1, lambda d: cap_z(d) + 0.4, "white")
    band(100.5, lo, hi, lambda d: max(13.2, cap_z(d) - 1.4), cap_z, "white", False)
    band(100.1, lo, hi, lambda d: max(13.2, cap_z(d) - 1.4), cap_z, "concrete")
    for i in range(8):
        d = lo + (hi - lo) * i / 7
        a = math.radians(d)
        shell.beam(at(97.0, d, cap_z(d) + 0.45), at(100.6, d, cap_z(d) + 0.1), 0.30, "white")
        shell.box(at(100.2, d, cap_z(d) / 2), (0.9, 0.8, cap_z(d)), a, "white")
        if cap_z(d) > 15:
            shell.beam(at(97.8, d, 11.1), at(97.8, d, cap_z(d) + 0.2), 0.40, "white")

# --- 담장: 외야 2.6m 남색 쿠션(노란 윗선), 파울 지역 ---
def fence(p, q, h, color, top=None, thick=0.25):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * thick, -dx / n * thick
    for s, o in ((1, 0), (-1, 1)):
        a, b = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        f = [(*a, 0), (*b, 0), (*b, h), (*a, h)]
        shell.quad(*(f if s < 0 else f[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top or color)


for p, q in zip(outfield, outfield[1:]):
    fence(p, q, WALL_H, "pad", "yellow")
side = [outfield[-1]] + FOUL_WALL
for k, (p, q) in enumerate(zip(side, side[1:])):
    h = WALL_H if k == 0 else 1.6 if k == 1 else 1.3 if k < 4 else 1.1
    if k >= 4:                                                             # 홈 뒤: 아래 벽, 어두운 창, 파란 윗띠 [사진]
        for u, v in ((p, q), ((q[0], -q[1]), (p[0], -p[1]))):
            lift = lambda t, z: (*t, z)
            fence(u, v, 1.25, "sky", "pad")
            deep = lambda t: (t[0] - 0.6, t[1])
            shell.quad(lift(deep(u), 2.2), lift(deep(v), 2.2), lift(deep(v), 1.2), lift(deep(u), 1.2), "window")
            shell.quad(lift(u, 3.05), lift(v, 3.05), lift(v, 2.15), lift(u, 2.15), "sky")
            shell.quad(lift(u, 2.15), lift(v, 2.15), lift(deep(v), 2.15), lift(deep(u), 2.15), "pad")
            shell.quad(lift((u[0] - 0.8, u[1]), 3.05), lift((v[0] - 0.8, v[1]), 3.05), lift(v, 3.05), lift(u, 3.05), "white")
            along = lambda f, o, z: (u[0] + (v[0] - u[0]) * f + o, u[1] + (v[1] - u[1]) * f, z)
            shell.beam(along(0, 0.04, 2.98), along(1, 0.04, 2.98), 0.12, "sky")
            shell.beam(along(0, 0.02, 1.25), along(1, 0.02, 1.25), 0.07, "white")
            bays = max(1, round(math.dist(u, v) / 5.0))
            for m in range(2 * bays + 1):                                  # 긴 창: 굵은 기둥 사이를 가는 살 하나로 나눈다
                f = m / (2 * bays)
                shell.beam(along(f, -0.12, 1.2), along(f, -0.12, 2.2), 0.08 if m % 2 else 0.36, "steel" if m % 2 else "sky")
        continue
    if k == 3:                                                             # 더그아웃 앞 9m 는 벽 없이 난간만 [사진]
        f = 9.0 / math.dist(p, q)
        q = (q[0] + (p[0] - q[0]) * f, q[1] + (p[1] - q[1]) * f)
        h = 1.15
    fence(p, q, h, "pad")
    fence((q[0], -q[1]), (p[0], -p[1]), h, "pad")
for s in (1, -1):
    n = math.hypot(29.6, 17.6)
    ux, uy = 29.6 / n, 17.6 / n * s          # 홈에서 외야 쪽으로 담장을 따라
    ox, oy = -17.6 / n, 29.6 / n * s         # 그라운드 바깥
    yaw = math.atan2(uy, ux)
    base = (-1.6, 24.2 * s)
    spot = lambda u, o, z: (base[0] + ux * u + ox * o, base[1] + uy * u + oy * o, z)
    # [2026 개막전 사진] 관중석 아래로 들어간 더그아웃(앞은 낮은 난간과 경사 차양), 그 옆 카메라석, 불펜. 위로 광고 띠가 끝까지 이어진다. 치수는 어림
    out = math.atan2(-oy, -ox)                                                    # 그라운드를 보는 방향
    FO, BO, TOPZ = 5.0, 8.3, 2.86                                                 # 광고 띠 자리, 안쪽 벽 자리, 띠 윗면
    def plate(a, b, c, d, color):                                                 # 양쪽에서 보이는 판
        shell.quad(a, b, c, d, color)
        shell.quad(d, c, b, a, color)
    def span(u0, u1, o, z0, z1, thick, color):
        shell.box(spot((u0 + u1) / 2, o, (z0 + z1) / 2), (u1 - u0, thick, z1 - z0), yaw, color)
    def slab(u0, u1, o0, o1, z, thick, color):
        shell.box(spot((u0 + u1) / 2, (o0 + o1) / 2, z - thick / 2), (u1 - u0, o1 - o0, thick), yaw, color)
    slab(0.1, 34.3, FO, 7.0, TOPZ, 0.10, "concrete")                               # 좌석 앞 바닥
    slab(0.1, 34.3, FO, BO, 2.50, 0.06, "concrete")                               # 아래 천장
    span(0.1, 34.3, BO, 0, 2.5, 0.2, "sky")                                       # 안쪽 벽
    span(0.1, 12.6, FO, 2.10, TOPZ, 0.12, "sky")                                  # 광고 띠
    span(12.6, 14.8, FO - 0.04, 1.95, TOPZ, 0.16, "white")
    shell.text("JAMSIL", spot(13.7, FO - 0.14, 2.42), out, 0.48, "sign")
    span(14.8, 34.3, FO, 1.95, TOPZ, 0.14, "ribbon")
    for k, (word, tint) in enumerate((("프로야구", "paint"), ("2026 KBO", "paint"), ("잠실야구장", "yellow"), ("SEOUL", "paint"))):
        shell.text(word, spot(17.2 + 4.9 * k, FO - 0.09, 2.40), out, 0.62, tint)
    for k in range(24):                                                           # 띠 위 검은 난간
        shell.beam(spot(0.2 + 1.48 * k, FO + 0.05, TOPZ), spot(0.2 + 1.48 * k, FO + 0.05, TOPZ + 0.85), 0.05, "rail")
    for z in (TOPZ + 0.42, TOPZ + 0.85):
        shell.beam(spot(0.2, FO + 0.05, z), spot(34.24, FO + 0.05, z), 0.05, "rail")
    for u in (0.1, 34.3):                                                         # 양 끝 벽
        span(u - 0.12, u + 0.12, (0.2 + BO) / 2, 0, TOPZ - 0.02, BO - 0.2, "sky")
    # 더그아웃
    slab(0.2, 13.7, 0.0, BO, 0.06, 0.06, "concrete")
    slab(0.4, 12.6, 5.3, BO, 0.42, 0.36, "concrete")                              # 뒤쪽 높은 단
    plate(spot(1.0, FO, 2.84), spot(12.4, FO, 2.84), spot(12.4, 1.9, 2.50), spot(1.0, 1.9, 2.50), "steel")   # 경사 차양
    span(1.0, 12.4, 1.9, 2.14, 2.52, 0.08, "sign")
    shell.text("1루  홈팀 더그아웃" if s > 0 else "3루  원정팀 더그아웃", spot(6.7, 1.84, 2.33), out, 0.30, "paint")
    for k in range(13):
        shell.beam(spot(1.0 + 0.95 * k, FO, 2.87), spot(1.0 + 0.95 * k, 1.9, 2.53), 0.05, "seam")
    for u in (1.0, 12.4):                                                         # 차양 옆 삼각 막
        plate(spot(u, FO, 2.84), spot(u, 1.9, 2.50), spot(u, 1.9, 2.14), spot(u, FO, 2.14), "sign")
    for u in (0.9, 12.6):
        shell.beam(spot(u, FO, 0), spot(u, FO, 2.5), 0.24, "sky")
    for o, floor in ((3.5, 0.06), (5.7, 0.42), (7.0, 0.42)):                      # 나무 긴 의자 세 줄
        for u0, u1 in ((1.5, 6.4), (7.0, 11.9)):
            span(u0, u1, o, floor + 0.40, floor + 0.46, 0.44, "wood")
            span(u0, u1, o + 0.24, floor + 0.52, floor + 0.88, 0.05, "wood")
            for u in (u0 + 0.3, (u0 + u1) / 2, u1 - 0.3):
                span(u - 0.05, u + 0.05, o + 0.05, floor, floor + 0.80, 0.40, "rail")
    span(1.2, 5.0, BO - 0.2, 1.50, 1.56, 0.35, "wood")                            # 헬멧 선반, 방망이 꽂이, 문
    for k in range(9):
        shell.box(spot(1.5 + 0.40 * k, BO - 0.22, 1.67), (0.24, 0.27, 0.20), yaw, "sign" if s > 0 else "dark")
        shell.beam(spot(9.4 + 0.2 * k, BO - 0.25, 0.45), spot(9.4 + 0.2 * k, BO - 0.14, 1.30), 0.05, "wood")
    span(6.2, 7.3, BO - 0.12, 0.42, 2.35, 0.06, "black")
    for u in (3.4, 9.6):
        span(u - 1.1, u + 1.1, 6.6, 2.40, 2.45, 0.16, "lamp")
    for u0, u1, o in ((0.9, 8.6, 0.05), (2.6, 10.4, 1.75)):                       # 흰 쿠션을 얹은 초록 기둥 난간 두 줄
        span(u0, u1, o, 1.00, 1.16, 0.18, "white")
        count = round((u1 - u0) / 1.9)
        for k in range(count + 1):
            u = u0 + 0.08 + (u1 - u0 - 0.16) * k / count
            span(u - 0.07, u + 0.07, o, 0.0, 1.04, 0.14, "green_top")
            if k < count and o < 1:
                span(u + 0.14, u + (u1 - u0 - 0.16) / count - 0.14, o, 0.08, 0.50, 0.06, "white")
        shell.beam(spot(u0, o, 0.68), spot(u1, o, 0.68), 0.05, "white")
    # 카메라석
    for u, o in ((10.2, 0.9), (12.0, 1.0)):
        for du, do in ((-0.4, -0.3), (0.4, -0.3), (0.0, 0.45)):
            shell.beam(spot(u + du, o + do, 0.06), spot(u, o, 1.25), 0.05, "rail")
        shell.box(spot(u, o, 1.45), (0.34, 0.75, 0.36), yaw, "black")
        shell.box(spot(u, o - 0.5, 1.45), (0.22, 0.35, 0.22), yaw, "dark")
    for u0, u1 in ((9.1, 13.6),):
        for z in (1.45, 1.75):
            shell.beam(spot(u0, 0.12, z), spot(u1, 0.12, z), 0.05, "rail")
    span(13.62, 13.78, 2.5, 0, 1.75, FO, "sky")                                   # 불펜과 가르는 파란 벽
    # 불펜: 홈 쪽 흙, 가운데 인조잔디, 외야 쪽 흙 마운드
    slab(13.8, 19.8, 0.0, FO, 0.06, 0.06, "dirt")
    slab(19.8, 30.8, 0.0, FO, 0.06, 0.06, "turf")
    slab(30.8, 34.2, 0.0, FO, 0.06, 0.06, "dirt")
    slab(13.8, 34.2, FO, BO, 0.30, 0.30, "concrete")
    for k in range(12):                                                           # 담장 위 검은 난간
        u = 13.9 + 1.845 * k
        shell.beam(spot(u, 0.12, 1.1), spot(u, 0.12, 2.0), 0.07, "rail")
    for z in (1.55, 2.0):
        shell.beam(spot(9.1 if z > 1.9 else 13.8, 0.12, z), spot(34.2, 0.12, z), 0.07, "rail")
    for u in (14.9, 18.6, 22.4):                                                  # 띠를 받치는 파란 기둥
        span(u - 0.17, u + 0.17, FO, 0, 2.0, 0.34, "sky")
    for k in range(38):                                                           # 대기석 앞 세로살 난간
        shell.beam(spot(15.1 + 0.195 * k, FO - 0.05, 0.30), spot(15.1 + 0.195 * k, FO - 0.05, 1.25), 0.025, "rail")
    shell.beam(spot(15.0, FO - 0.05, 1.25), spot(22.4, FO - 0.05, 1.25), 0.06, "rail")
    for u0, u1 in ((15.3, 18.3), (19.0, 22.0)):
        span(u0, u1, 7.2, 0.68, 0.74, 0.45, "wood")
        span(u0, u1, 7.45, 0.82, 1.20, 0.05, "wood")
        for u in (u0 + 0.3, u1 - 0.3):
            span(u - 0.05, u + 0.05, 7.2, 0.30, 0.70, 0.40, "rail")
    span(18.4, 19.4, BO - 0.12, 0.30, 2.30, 0.06, "black")
    span(22.4, 34.2, FO, 0, 1.05, 0.16, "sky")                                    # 외야 쪽 절반: 파란 벽과 창
    span(22.4, 34.2, FO + 0.10, 1.05, 1.96, 0.04, "window")
    for k in range(9):
        u = 22.5 + 1.45 * k
        span(u - 0.06, u + 0.06, FO, 1.0, 1.96, 0.16, "sky")
    for o in (1.35, 3.65):                                                        # 투구 연습 자리 둘: 18.44m
        shell.box(spot(32.6, o, 0.10), (2.6, 1.7, 0.14), yaw, "dirt")
        shell.box(spot(32.6, o, 0.18), (0.15, 0.61, 0.04), yaw, "paint")
        shell.box(spot(14.5, o, 0.075), (0.43, 0.43, 0.03), yaw, "paint")
        for w in (-0.9, 0.9):
            shell.box(spot(15.0, o + w, 0.068), (2.0, 0.06, 0.02), yaw, "paint")
    for u in (14.2, 17.0, 19.8):
        shell.beam(spot(u, 2.5, 0), spot(u, 2.5, 2.0), 0.06, "rail")
    shell.beam(spot(14.2, 2.5, 2.0), spot(19.8, 2.5, 2.0), 0.05, "rail")
    plate(spot(14.2, 2.5, 0.1), spot(19.8, 2.5, 0.1), spot(19.8, 2.5, 2.0), spot(14.2, 2.5, 2.0), "net")
    for k in range(8):                                                            # 불펜 끝에서 익사이팅존으로 오르는 계단
        shell.box(spot(34.6 + 0.3 * k, 3.4, 0.09 * (k + 1)), (0.3, 2.2, 0.18 * (k + 1)), yaw, "concrete")
    for u in (0.3, 12.6, 24.0, 34.2):                                             # 그물 기둥: 좌석 앞줄에 선다 [사진]
        shell.beam(spot(u, FO + 0.3, 2.8), spot(u, FO + 0.3, 11), 0.22, "dark")
    for x, y in ((-12.5, 16.5), (47.0, 53.5)):  # 그물 기둥
        shell.beam((x - 0.6, (y + 0.6) * s, 0), (x - 0.6, (y + 0.6) * s, 11), 0.25, "dark")
pit_ = lambda u, o: (-1.6 + (29.6 * u - 17.6 * o) / math.hypot(29.6, 17.6), 24.2 + (17.6 * u + 29.6 * o) / math.hypot(29.6, 17.6))
net = [(47.0, 53.5), (28.0, 41.8), pit_(34.2, 5.3), pit_(0.3, 5.3), (-1.6, 24.2), (-12.5, 16.5), (-15.7, 11.3), (-17.1, 5.5), (-17.6, 0.0)]
net += [(x, -y) for x, y in net[-2::-1]]
for p, q in zip(net, net[1:]):                  # 보호 그물
    low = 1.1 if min(math.hypot(*p), math.hypot(*q)) > 45 or max(p[0], q[0]) < -1.5 and max(abs(p[1]), abs(q[1])) < 25 else 2.9
    shell.quad((p[0] - 0.2, p[1], low), (q[0] - 0.2, q[1], low), (q[0] - 0.2, q[1], 10.8), (p[0] - 0.2, p[1], 10.8), "net")
    shell.beam((p[0] - 0.2, p[1], 10.8), (q[0] - 0.2, q[1], 10.8), 0.06, "dark")
for i in range(14):                             # 외야 담장 글자 (실제 광고 대신)
    d = -41 + 82 * i / 13
    r = lerp(FENCE, d)
    x, y = (r - 0.12) * math.cos(math.radians(d)), (r - 0.12) * math.sin(math.radians(d))
    j = min(range(72), key=lambda j: math.hypot((outfield[j][0] + outfield[j + 1][0]) / 2 - x, (outfield[j][1] + outfield[j + 1][1]) / 2 - y))
    (x0, y0), (x1, y1) = outfield[j], outfield[j + 1]
    n = math.atan2(-(y0 + y1), -(x0 + x1))
    n = math.atan2(-(x1 - x0), y1 - y0)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    spot_ = lambda o: ((x0 + x1) / 2 + math.cos(n) * o, (y0 + y1) / 2 + math.sin(n) * o, WALL_H * 0.5)
    word = ("잠실야구장", "서울의 봄", "2026 KBO", "JAMSIL", "홈런", "프로야구", "SEOUL")[i % 7]
    if i % 4 == 1:                              # 색 바탕 광고판
        shell.box(spot_(0.03), (0.06, 1.25 * len(word) + 1.2, 1.9), n, ("yellow", "red_ad", "sign")[i // 4 % 3])
    shell.text(word, spot_(0.09), n, 1.45, "dark" if i % 12 == 1 else "paint")
for j in range(0, 73):                          # 담장 쿠션 이음매
    x, y = outfield[j]
    k = 1 - 0.03 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.05), (x * k, y * k, WALL_H - 0.05), 0.05, "dark")
for d in (-44, 0, 44):                          # 거리 표시 (데이터 팩의 값)
    x, y = fence_at(d)
    k = 1 - 0.30 / math.hypot(x, y)
    shell.text(f"{round(lerp(FENCE, d) if d == 0 else FENCE[0][1])}m", (x * k, y * k, WALL_H * 0.55), math.pi + math.radians(d), 0.95, "paint")

for y, word in ((-4.2, "2026 KBO"), (0.0, "잠실야구장"), (4.2, "프로야구")):      # 백스톱 광고판 셋과 볼카운트 판 [사진: 자리만]
    yaw = -math.copysign(math.atan2(0.5, 5.5), y) if y else 0.0
    x = -17.6 + 0.5 * abs(y) / 5.5 + (0.12 if y else 0.22)
    shell.box((x, y, 0.75), (0.10, 4.0, 0.95), yaw, "sign")
    shell.text(word, (x + 0.07, y, 0.75), yaw, 0.62, "paint")
shell.box((-17.52, 0.0, 2.72), (0.3, 2.5, 1.25), 0, "black")                        # 볼카운트 판
for row, (word, tint) in enumerate((("B", "green_top"), ("S", "yellow"), ("O", "red_ad"))):
    z = 3.12 - 0.38 * row
    shell.text(word, (-17.35, 0.95, z), 0.0, 0.32, "paint")
    for m in range(3 - (row > 0)):
        shell.box((-17.35, 0.55 - 0.32 * m, z), (0.04, 0.18, 0.18), 0, tint)
    shell.text("HEF"[row], (-17.35, -0.95, z), 0.0, 0.32, "paint")
for y, word in ((-2.45, "KBO"), (2.45, "SEOUL")):                                     # 창 앞의 흰 판 둘
    shell.box((-17.34, y, 1.72), (0.08, 1.9, 0.72), 0, "white")
    shell.text(word, (-17.28, y, 1.72), 0.0, 0.45, "sign")
for s in (1, -1):                                                                     # 더그아웃 옆: 문과 남색 이름판
    n = math.hypot(10.9, 7.7)
    e = lambda u, o, z: (-1.6 - 10.9 / n * u + 7.7 / n * o, (24.2 - 7.7 / n * u - 10.9 / n * o) * s, z)
    yaw = math.atan2(-7.7 * s, -10.9)
    shell.box(e(2.4, 0.06, 2.60), (4.2, 0.10, 0.88), yaw, "sign")
    shell.text("KBO LEAGUE", e(2.4, 0.13, 2.60), math.atan2(-10.9 * s, 7.7), 0.50, "paint")
    shell.box(e(3.4, 0.04, 1.05), (1.15, 0.10, 2.1), yaw, "black")

# --- 전광판과 광고·조명탑 ---
XB = CX + 96.0
shell.box((XB + 1.3, 0, BOARD_Z + BOARD_H / 2 + 0.9), (2.2, 34.4, BOARD_H + 4.0), 0, "black")
shell.box((XB + 3.6, 0, 18.05), (2.4, 35.2, 17.5), 0, "white")                    # 뒤의 흰 상자와 옥상
shell.box((XB + 2.0, 0, 27.0), (5.6, 35.2, 0.4), 0, "concrete")
for k in range(33):                                                               # 뒷면의 세로 골과 층 줄눈 [항공 사진]
    shell.box((XB + 4.86, -17.28 + 1.08 * k, 18.0), (0.16, 0.22, 17.2), 0, "white")
for z in (9.5, 26.6):
    shell.box((XB + 4.88, 0, z), (0.22, 35.4, 0.3), 0, "white")
for y in (-15.0, 15.0):                                                           # 정비 문과 바깥 발판
    shell.box((XB + 4.90, y, 10.9), (0.26, 1.1, 2.1), 0, "steel")
shell.box((XB + 5.4, 0, 9.7), (1.2, 33.0, 0.12), 0, "steel")
for k in range(23):
    shell.beam((XB + 5.95, -16.5 + 1.5 * k, 9.75), (XB + 5.95, -16.5 + 1.5 * k, 10.8), 0.05, "steel")
shell.beam((XB + 5.95, -16.5, 10.8), (XB + 5.95, 16.5, 10.8), 0.06, "steel")
for y, w, c in ((-11, 4.0, "steel"), (-4.5, 3.0, "red_ad"), (1.5, 2.4, "white"), (7.5, 4.5, "steel"), (13.0, 2.0, "concrete")):
    shell.box((XB + 3.0, y, 28.0), (2.0, w, 1.7), 0, c)
for k in range(13):
    shell.beam((XB + 4.6, -17.4 + 2.9 * k, 27.2), (XB + 4.6, -17.4 + 2.9 * k, 28.3), 0.06, "steel")
shell.beam((XB + 4.6, -17.4, 28.3), (XB + 4.6, 17.4, 28.3), 0.06, "steel")
shell.box((XB + 0.10, 0, 24.85), (0.25, 34.6, 2.1), 0, "pad")                     # 화면 위 이름판과 시계
shell.text("잠실야구장", (XB - 0.06, 0, 24.85), math.pi, 1.45, "paint")
shell.text("JAMSIL BASEBALL STADIUM", (XB - 0.06, 11.4, 24.85), math.pi, 0.72, "soft")
shell.box((XB - 0.06, -12.2, 24.85), (0.10, 5.2, 1.6), 0, "black")
shell.text("18:30", (XB - 0.13, -12.2, 24.85), math.pi, 1.25, "yellow")
shell.box((XB + 0.9, 0, 9.45), (2.4, 34.4, 5.5), 0, "black")
for k, (word, c) in enumerate((("프로야구", "sign"), ("2026 KBO", "soft"), ("SEOUL", "green_top"), ("JAMSIL", "red_ad"), ("잠실야구장", "sign"))):
    y = -13.7 + 6.85 * k                                                          # 화면 아래 광고 다섯 칸
    shell.box((XB - 0.36, y, 10.7), (0.12, 6.5, 2.2), 0, c)
    shell.text(word, (XB - 0.45, y, 10.7), math.pi, 1.15, "dark" if c == "soft" else "paint")
for i in range(14):                                                               # 배터스아이: 어두운 가로 루버와 옆벽
    f = (i + 0.5) / 14
    w = 17.2 - 0.6 * (1 - f)
    xa = wall_r(0) + CX + 0.6 + (94 - wall_r(0) - 0.6) * f
    shell.box((xa, 0, WALL_H + (7.5 - WALL_H) * f + 0.18), (0.12, 2 * w, 0.30), 0, "net_dark")
for s in (1, -1):
    for i in range(6):
        f0, f1 = i / 6, (i + 1) / 6
        x0, x1 = wall_r(0) + CX + 0.4 + 17.4 * f0, wall_r(0) + CX + 0.4 + 17.4 * f1
        shell.box(((x0 + x1) / 2, 17.45 * s, (WALL_H + 5.2 * f1 + 0.9) / 2), (x1 - x0 + 0.02, 0.45, WALL_H + 5.2 * f1 + 0.9), 0, "pad")
        shell.box(((x0 + x1) / 2, 17.45 * s, WALL_H + 5.2 * f1 + 0.95), (x1 - x0 + 0.02, 0.60, 0.12), 0, "white")
for k in range(9):                                                                # 테두리 철골
    y = -17.6 + 4.4 * k
    shell.beam((XB + 0.2, y, 2.0), (XB + 0.2, y, 7.0), 0.18, "rail")
for s in (1, -1):
    shell.box((XB + 1.2, 17.5 * s, 16.85), (2.6, 0.5, 20.1), 0, "white")
shell.box((XB + 1.6, 0, 3.4), (3.0, 34.0, 6.8), 0, "white")
for y in (-12, 0, 12):
    shell.beam((XB + 3.3, y, 26.7), (XB + 3.3, y, 35.7), 0.16, "steel")
    for k in range(5):                                                            # 깃발
        wave = lambda u: 0.22 * math.sin(u * 4.0)
        a, b = k * 0.6, (k + 1) * 0.6
        q = [(XB + 3.3 + wave(a), y + a, 33.7), (XB + 3.3 + wave(b), y + b, 33.7), (XB + 3.3 + wave(b), y + b, 35.5), (XB + 3.3 + wave(a), y + a, 35.5)]
        c = {-12: "sign", 0: "white", 12: "red_ad"}[y]
        shell.quad(*q, c)
        shell.quad(*q[::-1], c)
for s in (1, -1):
    d = 27.0 * s                                # [사진] 홈에서 약 17도
    a = math.radians(d)
    for k in (-1, 0, 1):
        p = at(101.8, d)
        shell.box((p[0] - math.sin(a) * 10.0 * k, p[1] + math.cos(a) * 10.0 * k, 20.0), (1.3, 1.3, 40.0), a, "white")
    for k in (-1, 1):
        p = at(101.3, d)
        c = (p[0] - math.sin(a) * 5.0 * k, p[1] + math.cos(a) * 5.0 * k, 24.0)
        shell.box(c, (0.5, 8.6, 12.4), a, "white")
        shell.box((c[0] - math.cos(a) * 0.28, c[1] - math.sin(a) * 0.28, 24.0), (0.08, 8.1, 11.9), a, "sign" if k * s > 0 else "panel")
        shell.text("JAMSIL" if k * s > 0 else "SEOUL", (c[0] - math.cos(a) * 0.36, c[1] - math.sin(a) * 0.36, 24.6), a + math.pi, 1.9, "paint")
        shell.text("2026 KBO" if k * s > 0 else "프로야구", (c[0] - math.cos(a) * 0.36, c[1] - math.sin(a) * 0.36, 21.8), a + math.pi, 1.2, "paint")
    q = lambda o, r, z: (at(r, d)[0] - math.sin(a) * o, at(r, d)[1] + math.cos(a) * o, z)
    for h in range(30):                         # 가운데 기둥을 따라 오르는 사다리 철골
        shell.beam(q(-0.5 if h % 2 else 0.5, 102.9, 1.0 + 1.05 * h), q(0.5 if h % 2 else -0.5, 102.9, 2.05 + 1.05 * h), 0.10, "steel")
    for o in (-0.55, 0.55):
        shell.beam(q(o, 102.9, 0), q(o, 102.9, 33.0), 0.14, "steel")
    for k in (-1, 0):
        for z in (9.0, 16.6):
            shell.beam(q(10 * k, 102.2, z), q(10 * k + 10, 102.2, z), 0.35, "white")
    for z in (32.2, 34.0, 37.4):                # 조명 받침대와 걷는 길
        shell.box(q(0, 100.9, z), (2.4, 28.0, 0.25), a, "white")
    for k in range(15):                         # 조명 뒤: 막힌 판이 아니라 트인 철골 [항공 사진]
        shell.beam(q(-13.86 + 1.98 * k, 101.5, 32.3), q(-13.86 + 1.98 * k, 101.5, 37.4), 0.14, "white")
        if k < 14:
            z0, z1 = (34.1, 37.3) if k % 2 else (37.3, 34.1)
            shell.beam(q(-13.86 + 1.98 * k, 101.5, z0), q(-11.88 + 1.98 * k, 101.5, z1), 0.09, "steel")
    for z in (33.2, 35.1, 36.3):
        shell.beam(q(-13.9, 101.5, z), q(13.9, 101.5, z), 0.11, "white")
    for k in (-1, 1):                           # 광고판 뒤의 틀과 가로살
        for o in (-4.2, -1.4, 1.4, 4.2):
            shell.beam(q(5.0 * k + o, 101.64, 17.8), q(5.0 * k + o, 101.64, 30.2), 0.16, "steel")
        for z in (17.9, 20.9, 24.0, 27.1, 30.1):
            shell.beam(q(5.0 * k - 4.3, 101.68, z), q(5.0 * k + 4.3, 101.68, z), 0.12, "steel")
    for k in range(11):
        shell.beam(q(-13.8 + 2.76 * k, 99.8, 32.3), q(-13.8 + 2.76 * k, 99.8, 33.4), 0.07, "steel")
        shell.beam(q(-13.8 + 2.76 * k, 101.4, 34.0), q(-13.8 + 2.76 * k, 99.9, 37.4), 0.14, "steel")
    shell.beam(q(-13.9, 99.8, 33.4), q(13.9, 99.8, 33.4), 0.07, "steel")
    for row in range(2):
        for k in range(21):
            shell.box(q(-13.0 + 1.30 * k, 100.15, 35.0 + 1.35 * row), (0.55, 1.05, 1.05), a, "dark")
            shell.box(q(-13.0 + 1.30 * k, 99.86, 35.0 + 1.35 * row), (0.06, 0.92, 0.92), a, "lamp")
for b in (-76, -33, 33, 76):                    # 내야 지붕 뒤 조명탑 넷
    d = 180 + b
    a = math.radians(d)
    p = at(97.5, d)
    w = lambda o, z, r=0.0: (p[0] - math.sin(a) * o + math.cos(a) * r, p[1] + math.cos(a) * o + math.sin(a) * r, z)
    for o in (-8, 0, 8):
        for r in (-1.2, 1.2):
            shell.beam(w(o + 1.6, 24.8, r), w(o, 30.6, r), 0.3, "steel")
            shell.beam(w(o - 1.6, 24.8, r), w(o, 30.6, r), 0.3, "steel")
    shell.box(w(0, 30.6), (2.6, 27.0, 0.25), a, "steel")
    for o in range(7):                          # 흰 격자틀 [사진]
        for rr in (-0.5, 0.45):
            shell.beam(w(-13.2 + 4.4 * o, 30.6, rr), w(-13.2 + 4.4 * o, 37.9, rr), 0.14, "white")
    for row in range(7):
        for k in range(21):
            f = -1 if math.cos(a) * (CX + 20 - p[0]) + math.sin(a) * -p[1] < 0 else 1   # 그라운드 쪽
            shell.box(w(-12.5 + 1.25 * k, 31.3 + 1.02 * row, 0.8 * f), (0.45, 0.72, 0.66), a, "steel")
            shell.box(w(-12.5 + 1.25 * k, 31.3 + 1.02 * row, 1.07 * f), (0.06, 0.60, 0.54), a, "lamp")
        shell.beam(w(-13.3, 30.85 + 1.02 * row), w(13.3, 30.85 + 1.02 * row), 0.12, "white")

# --- 그라운드: 외야 흙 트랙, 파울 쪽 붉은 트랙, 홈 뒤 인조잔디. 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
for p, q in zip(outfield, outfield[1:]):
    f = lambda t: tuple(k * (1 - 5.0 / math.hypot(*t)) for k in t)
    a, b = f(p), f(q)
    field.quad((*a, 0.012), (*p, 0.012), (*q, 0.012), (*b, 0.012), "dirt")
for s in (1, -1):
    inner = [(67.6, 69.0), (46.5, 48.0), (29.0, 37.0), (3.5, 22.6)]   # [사진] 홈과 나란한 곳에서 시작해 폴 앞 흙 트랙과 만난다
    outer = [(70.0, 71.2), (47.0, 53.5), (28.0, 41.8), (6.1, 28.8)]                                  # 더그아웃 앞은 초록 인조잔디 [사진]
    for i in range(3):
        q = [(*inner[i], 0.014), (*outer[i], 0.014), (*outer[i + 1], 0.014), (*inner[i + 1], 0.014)]
        q = [(x, y * s, z) for x, y, z in q]
        field.quad(*(q if s > 0 else q[::-1]), "track")
turf = [(6.1, 28.8), (3.5, 22.6), (-1.0, 11.0), (-1.8, 7.5), (-2.8, 3.5), (-3.2, 0.0)]
rim = [(6.1, 28.8), (-1.6, 24.2), (-12.5, 16.5), (-15.7, 11.3), (-17.1, 5.5), (-17.6, 0.0)]
for s in (1, -1):
    for i in range(5):
        q = [(*rim[i], 0.0105), (*turf[i], 0.0105), (*turf[i + 1], 0.0105), (*rim[i + 1], 0.0105)]
        q = [(x, y * s, z) for x, y, z in q]
        field.quad(*(q if s < 0 else q[::-1]), "turf")

# --- 주변: 올림픽주경기장, 아파트와 고층 건물, 가로수, 산. 위치는 방향만 맞춘 어림 배경 ---
import random
rnd = random.Random(2026)
for r0, r1, n in ((99.0, 240.0, 96), (240.0, 3000.0, 96)):   # 구장 둘레의 포장면
    for i in range(n):
        a, b = 360 * i / n, 360 * (i + 1) / n
        city.quad(at(r0, a, 0.06), at(r1, a, 0.06), at(r1, b, 0.06), at(r0, b, 0.06), "road")


def building(x, y, w, l, h, yaw, color):
    city.box((x, y, h / 2), (w, l, h), yaw, color)
    for k in range(1, int(h / 3.2)):
        city.box((x, y, k * 3.2), (w + 0.25, l * 0.94, 1.3), yaw, "window")
        city.box((x, y, k * 3.2), (w * 0.8, l + 0.25, 1.3), yaw, "window")


for _ in range(70):                             # 앞(남쪽)과 왼쪽(동쪽): 판상형 아파트
    x, y = rnd.uniform(230, 900), rnd.uniform(-900, 250)
    if math.hypot(x - CX, y) > 210:
        building(x, y, 12, rnd.uniform(35, 70), rnd.uniform(30, 48), 0.25, rnd.choice(("paint", "concrete", "white")))
# 이름난 건물 둘은 실제 방향과 거리 그대로 (지도 좌표에서 계산)
for k in range(24):                             # 롯데월드타워: 위로 갈수록 좁아지는 555m
    f, g_ = k / 24, (k + 1) / 24
    half = lambda t: 36 * (1 - 0.80 * t ** 1.7)
    for i in range(12):
        a, b = math.tau * i / 12, math.tau * (i + 1) / 12
        e = lambda t, h: (-705 + half(h) * math.cos(t), -2598 + half(h) * math.sin(t), 555 * h)
        city.quad(e(a, f), e(b, f), e(b, g_), e(a, g_), "glasswall")
for z, k in ((85, 0), (165, 4), (228, 8)):      # 트레이드타워: 계단처럼 좁아지는 228m
    building(660 + k, 874, 44 - 2 * k, 50 - 3 * k, z, 0.35, "glasswall")
building(243, 1034, 46, 46, 176, 0.35, "tower")
for k in range(60):                             # 탄천과 둔치 길
    x0, x1 = -900 + 40 * k, -860 + 40 * k
    city.quad((x0, 395, 0.12), (x1, 395, 0.12), (x1, 455, 0.12), (x0, 455, 0.12), "water")
    city.quad((x0, 372, 0.12), (x1, 372, 0.12), (x1, 395, 0.12), (x0, 395, 0.12), "lawn")
    city.quad((x0, 455, 0.12), (x1, 455, 0.12), (x1, 478, 0.12), (x0, 478, 0.12), "lawn")
for x0, w in ((232, 26),):                      # 남쪽 올림픽로
    for k in range(50):
        y = -600 + 24 * k
        city.box((x0 + w / 2, y, 0.13), (0.3, 9.0, 0.05), 0, "lane")
    city.quad((x0, -900, 0.11), (x0 + w, -900, 0.11), (x0 + w, 900, 0.11), (x0, 900, 0.11), "curb")
for _ in range(34):                             # 오른쪽(서쪽): 삼성동 고층 건물
    x, y = rnd.uniform(-100, 900), rnd.uniform(520, 1300)
    if math.hypot(x - 660, y - 874) < 90:
        continue
    building(x, y, rnd.uniform(25, 45), rnd.uniform(25, 45), rnd.uniform(45, 190), rnd.uniform(0, 1), rnd.choice(("tower", "concrete", "panel")))
for i in range(64):                             # 올림픽주경기장
    a, b = math.tau * i / 64, math.tau * (i + 1) / 64
    e = lambda t, f, z: (-285 + 105 * f * math.cos(t), -10 + 130 * f * math.sin(t), z + 7 * math.sin(t) ** 2 * (z > 20))
    city.quad(e(a, 1, 0), e(b, 1, 0), e(b, 1.08, 27), e(a, 1.08, 27), "concrete")
    city.quad(e(a, 1.08, 27), e(b, 1.08, 27), e(b, 0.72, 31), e(a, 0.72, 31), "roof")
    city.box(e(a, 1.07, 14), (2.5, 2.0, 28), a, "white")
trees = []                                      # 활엽수: (x, y, 크기). 모형은 parts.tree
def grove(n, r0, r1, a0, a1):
    for _ in range(n):
        a, r = math.radians(rnd.uniform(a0, a1)), rnd.uniform(r0, r1)
        x, y = CX + r * math.cos(a), r * math.sin(a)
        if x > -150 and all((x - t[0]) ** 2 + (y - t[1]) ** 2 > 22 for t in trees):
            trees.append((x, y, rnd.uniform(0.75, 1.35)))


grove(260, 127, 175, 28, 170)                   # [사진] 1루·우익수 쪽은 숲, 전광판 뒤와 3루 쪽은 드문드문
grove(130, 124, 165, -40, 28)
grove(110, 128, 190, -110, -40)
grove(150, 168, 220, -80, 60)
grove(260, 290, 420, -75, 60)                  # 아시아공원
for i in range(120):                            # 둘레 보도블록
    a, b = 3 * i, 3 * (i + 1)
    city.quad(at(99.0, a, 0.09), at(122.0, a, 0.09), at(122.0, b, 0.09), at(99.0, b, 0.09), "paving")
for k in range(5):                              # 보도블록 줄눈
    for i in range(120):
        a, b = 3 * i, 3 * (i + 1)
        r = 103 + 4.5 * k
        city.quad(at(r, a, 0.10), at(r + 0.25, a, 0.10), at(r + 0.25, b, 0.10), at(r, b, 0.10), "curb")
for i in range(120):
    city.box(at(110.5, 3 * i, 0.06), (23.0, 0.25, 0.09), math.radians(3 * i), "curb")
for i in range(90):                             # 풀밭 띠
    a, b = 28 + i * 100 / 90, 28 + (i + 1) * 100 / 90
    city.quad(at(125.0, a, 0.10), at(178.0, a, 0.10), at(178.0, b, 0.10), at(125.0, b, 0.10), "lawn")
for row in range(7):                            # 홈 뒤와 1루 쪽 주차장
    for k in range(34):
        x, y = -135 + 13 * row, -215 + 2.6 * k
        city.box((x, y, 0.08), (5.0, 0.12, 0.05), 0, "paint")
        if rnd.random() < 0.45:
            c = rnd.choice(("paint", "dark", "steel", "concrete", "paint", "red_ad", "sign"))
            city.box((x, y + 1.3, 0.62), (4.5, 1.8, 0.75), 0, c)
            city.box((x - 0.2, y + 1.3, 1.22), (2.4, 1.6, 0.5), 0, "dark")
ridge = lambda t: 110 + 60 * math.sin(3 * t + 1) + 45 * math.sin(7 * t) + 20 * math.sin(17 * t)
for i in range(120):
    a, b = math.tau * i / 120, math.tau * (i + 1) / 120
    P = lambda t, r, z: (r * math.cos(t), r * math.sin(t), z)
    city.quad(P(b, 2600, 0), P(a, 2600, 0), P(a, 3100, max(30, ridge(a))), P(b, 3100, max(30, ridge(b))), "hill")

# --- 홈 뒤 잔디의 KBO 로고: 두 팀이 함께 쓰는 중립 구장이라 구단 대신 리그 표시. 글자가 관중석 쪽이라 홈 뒤 관중석에서 바로 읽힌다. 흰 바탕 없이 색만 칠한다 ---
MARK = (
    (181,375,175,300,182,220,205,150,245,90,300,45,360,15,430,0,490,5,543,18,510,35,488,58,560,50,620,62,680,95,730,145,765,205,783,265,782,328,
     755,285,710,235,650,195,580,170,500,158,430,160,360,172,300,200,245,245,205,305,188,350),
    (192,104,150,118,100,150,60,200,38,255,33,310,40,360,55,404,30,385,8,356,3,410,12,480,40,545,80,600,130,640,190,668,250,680,310,675,370,652,425,605,
     460,545,478,485,473,425,450,380,420,352,386,342,425,326,400,300,365,278,320,266,280,270,255,285,240,300,290,300,335,320,370,355,393,400,400,455,
     390,505,365,550,325,585,280,608,230,617,185,612,147,602,210,604,270,592,230,550,190,490,160,420,143,350,141,280,150,210,168,155),
    (163,692,215,705,280,712,350,707,420,692,490,662,550,615,600,550,630,480,645,410,640,350,620,290,595,250,565,231,545,237,537,260,545,290,570,330,
     600,365,616,395,613,438,580,420,545,385,517,352,553,341,530,310,500,285,480,255,472,228,485,212,510,206,550,212,600,230,660,262,720,305,765,355,
     795,410,802,460,795,530,770,610,730,675,672,724,675,690,668,658,640,710,600,750,540,785,470,808,400,815,330,808,260,780,205,735))
oval = lambda w, h, x=0.5: [(x + w * math.cos(math.tau * i / 28), 0.5 + h * math.sin(math.tau * i / 28)) for i in range(28)]
LETTERS = (
    [[(0, 0), (0, 1), (.30, 1), (.30, .63), (.58, 1), (.95, 1), (.53, .53), (.98, 0), (.62, 0), (.30, .40), (.30, 0)]],
    [[(0, 0), (0, 1), (.62, 1), (.82, .93), (.89, .76), (.83, .58), (.68, .52), (.87, .43), (.93, .25), (.84, .07), (.62, 0)],
     [(.30, .61), (.30, .79), (.53, .79), (.59, .70), (.53, .61)], [(.30, .21), (.30, .41), (.55, .41), (.62, .31), (.55, .21)]],
    [oval(0.52, 0.52), oval(0.22, 0.28)])


def lay(loops, color="paint", z=0.020):
    """바닥 그림: (오른쪽, 위) 미터 좌표의 윤곽들(첫째가 겉, 나머지는 구멍)을 잔디에 눕힌다."""
    flat_ = [p for loop in loops for p in loop]
    if color not in field.slots:
        field.slots.append(color)
    n = len(field.v)
    field.v += [(LOGO_X + v, u, z) for u, v in flat_]
    for t in tessellate_polygon([[Vector((u, v, 0)) for u, v in loop] for loop in loops]):
        a, b, c = (field.v[n + i] for i in t)
        up = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]) > 0
        field.f.append(tuple(n + i for i in (t if up else t[::-1])))
        field.m.append(field.slots.index(color))


LOGO_X = -9.3                                      # 로고 한가운데
emblem = lambda part: [((x - 402) * 5.6 / 815, 0.95 + (408 - y) * 5.6 / 815) for x, y in zip(part[::2], part[1::2])]
SHADE = (                                          # 공식 컬러판의 짙고 옅은 부분 (그러데이션을 두 색으로 줄임)
    ((192,104,150,118,100,150,60,200,38,255,33,310,40,360,55,404,80,480,130,545,200,590,270,592,230,550,190,490,160,420,143,350,141,280,150,210,168,155), "kbo_dark"),
    ((181,375,178,325,205,245,270,175,360,138,450,130,540,148,580,170,500,158,430,160,360,172,300,200,245,245,205,305,188,350), "kbo_amber"),
    ((565,231,545,237,537,260,545,290,570,330,600,365,616,395,613,438,580,420,545,385,517,352,553,341,530,310,500,285,480,255,472,228,485,212,510,206,550,212,590,226), "kbo_sky"))
for part, color in zip(MARK, ("kbo_yellow", "kbo_red", "kbo_blue")):
    lay([emblem(part)], color, 0.024)
for part, color in SHADE:
    lay([emblem(part)], color, 0.028)
for k, letter in enumerate(LETTERS):
    word = [[((-1.62 + 1.12 * k + u + 0.22 * (v - 0.5)) * 1.6, -4.15 + 1.75 * v) for u, v in loop] for loop in letter]
    lay(word, "kbo_sky", 0.024)
for s in (1, -1):                                  # 대기 타석 원 [사진]
    for i in range(36):
        a, b = math.tau * i / 36, math.tau * (i + 1) / 36
        c = (-4.6, 15.2 * s)
        field.quad(*[(c[0] + q * math.cos(t), c[1] + q * math.sin(t), 0.020) for q, t in ((0.82, a), (0.92, a), (0.92, b), (0.82, b))], "paint")

# --- 홈 뒤 인조잔디 위의 흰 깔개 [사진] ---
for s in (1, -1):
    c = (4.2, 15.0 * s)
    u, w = (math.sqrt(0.5), math.sqrt(0.5) * s), (math.sqrt(0.5), -math.sqrt(0.5) * s)
    g = lambda i, j, z=0.016: (c[0] + u[0] * i + w[0] * j, c[1] + u[1] * i + w[1] * j, z)
    q = [g(-4.2, -1.5), g(4.2, -1.5), g(4.2, 1.5), g(-4.2, 1.5)]
    field.quad(*(q if s < 0 else q[::-1]), "paint")
    field.flat("2026 KBO", g(0, 0, 0.022), math.radians(45 * s), 1.6, "sign")

# --- 저장 ---
bpy.ops.wm.read_factory_settings(use_empty=True)
objects = [m.build() for m in (shell, field, city)] + [p.build() for p in parts.all_parts()]
os.makedirs(OUT, exist_ok=True)
for ob in objects:
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR",
                             add_leaf_bones=False, bake_anim=False)
inl = os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuJamsilSeats.inl")
with open(inl, "w", encoding="utf-8", newline="\n") as f:
    f.write("// tools/stadium/jamsil.py 가 만든다. 직접 고치지 않는다.\n")
    f.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 번호, 외야 여부\n")
    f.write("constexpr const TCHAR* JamsilPaint[] = {" + ", ".join(f'TEXT("{COL[c]}")' for c in PAINT) + "};\n")
    f.write(f"constexpr int16 JamsilFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
    f.write("constexpr int16 JamsilRows[][9] = {\n")
    for a, b, c, t, o in runs:
        f.write("\t{" + ", ".join(str(round(k * 100)) for k in (*a, *b)) + f", {c}, {t}, {o}}},\n")
    f.write("};\n")
    f.write("constexpr int16 JamsilTrees[][3] = { // x, y (m), 크기 (%)\n")
    for x, y, k in trees:
        f.write(f"\t{{{round(x)}, {round(y)}, {round(k * 100)}}},\n")
    f.write("};\n")
print("좌석", seat_count, sum(seat_count.values()), "줄", len(runs))
for ob in objects:
    print(ob.name, "면", len(ob.data.polygons))

# --- 검사: 외야 담장이 팩의 값과 같은가 ---
worst = max(abs(math.hypot(*p) - lerp(FENCE, math.degrees(math.atan2(p[1], p[0])))) for p in outfield)
print(f"담장 오차 최대 {worst * 100:.2f} cm")
assert worst < 0.01

if PREVIEW:
    import mathutils
    g = Mesh("ground")
    COL.update(grass="3F7A32", asphalt="6E6E6A")
    g.quad((-3000, -3000, -0.05), (3000, -3000, -0.05), (3000, 3000, -0.05), (-3000, 3000, -0.05), "asphalt")
    for k in range(-13, 13):
        y = k * 9
        g.quad((-30, y, 0), (130, y, 0), (130, y + 9, 0), (-30, y + 9, 0), "grass")
    COL["soil"] = "B07A4C"
    for c, r, z, col in (((18.44, 0), 29, 0.01, "soil"), ((0, 0), 4, 0.04, "soil")):
        for i in range(48):
            p = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if p[0][0] > abs(p[0][1]) - 3 or r < 5:
                g.quad((*c, z), p[0], p[1], (*c, z), col)
    g.quad((1.5, 0, 0.02), (19.4, -17.9, 0.02), (37.3, 0, 0.02), (19.4, 17.9, 0.02), "grass")
    g.build()
    made = {o.name: o for o in objects}
    for o in objects[3:]:
        o.hide_render = True
    dyed = {}
    def dye(name, color):
        key = (name, color)
        if key not in dyed:
            me = made[name].data.copy()
            mat = me.materials[0].copy()
            lin = [((int(color[i:i + 2], 16) / 255 + 0.055) / 1.055) ** 2.4 for i in (0, 2, 4)]
            mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*lin, 1)
            me.materials[0] = mat
            dyed[key] = me
        return dyed[key]
    for p, q, n, t, _ in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0]) if n > 1 else math.atan2(p[1], p[0] - CX) + math.pi / 2
        yaw += math.pi / 2 if math.cos(yaw + math.pi / 2) * (CX - p[0]) + math.sin(yaw + math.pi / 2) * -p[1] > 0 else -math.pi / 2
        for k in range(n):
            f = k / max(1, n - 1)
            ob = bpy.data.objects.new("c", dye("SM_ChairUp", COL[PAINT[t]]))
            ob.location = (p[0] + (q[0] - p[0]) * f, -(p[1] + (q[1] - p[1]) * f), p[2] + (q[2] - p[2]) * f)
            ob.rotation_euler = (0, 0, -yaw)
            bpy.context.collection.objects.link(ob)
    for name in ("clear", "net"):
        for m in bpy.data.materials:
            if m.name.startswith(name + "_"):
                m.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.2 if name == "clear" else 0.12
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 800
    sc.view_settings.view_transform = "Standard"
    w = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.9, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    sc.world = w
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3
    sun.rotation_euler = (0.7, 0.3, 0.5)
    bpy.context.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(cam)
    sc.camera = cam
    cam.data.clip_end = 8000
    for name, eye_, to, lens in (("air_cf", (270, 0, 150), (40, 0, 0), 30), ("home_upper", (-38, 0, 19), (90, 0, 6), 20),
                                 ("top", (-60, 0, 190), (42, 0, 0), 28), ("outside", (-150, 60, 8), (20, 0, 14), 26),
                                 ("outfield_seat", (118, 48, 12), (10, 0, 6), 22),
                                 ("stage", (24, 56, 8.5), (56, 80, 6.5), 22), ("orange", (70, 76.5, 12.6), (10, 56, 6), 20)):
        a, b = mathutils.Vector((eye_[0], -eye_[1], eye_[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location = a
        cam.rotation_euler = (b - a).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = lens
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)
