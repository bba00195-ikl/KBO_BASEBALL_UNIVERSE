"""창원NC파크 모형 생성. 근거와 추정값 구분은 docs/27_CHANGWON_NC_PARK.md.

  blender -b --factory-startup --python tools/stadium/changwon.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [위 사진] 2025년 3월 바로 위에서 찍은 사진에서 잰 값, [전경] 홈 뒤 사진에 카메라를 맞춰 잰 값, [자료] 보도와 구단 안내, [어림] 확인하지 못한 값
"""
import bisect
import json
import math
import os
import random
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ads  # noqa: E402
import cars as carkit  # noqa: E402
import kit  # noqa: E402
import nightlights  # noqa: E402
from terrain import Terrain  # noqa: E402
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None
FAST = bool(PREVIEW and os.environ.get("CHANGWON_FAST"))
HERE = os.path.dirname(os.path.abspath(__file__))
TEX = {k for k in ("cwtapt", "cwtapt2", "cwtoff", "cwtlow", "cwtlow2", "cwtroof") if os.path.exists(os.path.join(HERE, "cw_tex", k + ".png"))}   # [사용자 지시] 주변 건물 외벽·지붕 그림 (ChatGPT 로 실제 사진을 보고 만든 반복 그림)

kit.COL.update(white="D9DCDD", steel="C4C8CA", net="20242A", rail="22282E", bench="8A5F41", lamp="F4F3E6", yellow="E0A91C", stripe="C9A93A", window="55616D", clear="C8D8DC",
               lawn="4E6B36", paving="7F7E7C",
               cwstep="5E6266", cwaisle="C3C6C6", cwconc="B7B6B0", cwslab="CFCEC8", cwsoffit="A9ABAA", cwdark="2B3036", cwroom="50555B", cwwarm="4C3D31", cwramp="1F3852", cwpenblue="2C5C9A", cwpad="1D3964", cwnavy="16264A", cwblue="1F57A8", cwled="2C589C",
               cwrail="D7DADC", cwtable="55504A", cwdesk="8F9397", cwcurb="D8D6CE", cwnet="101215", cwledb="34506E", cwledc="2A4866", cwledd="3A5A7A", cwpurple="6A5FA0", cwyellowb="C9A820", cwcourt="3E7A52", cwclay2="A8483C", cwbush="4C5A34", cwterrace="55753A", cwroof="C9CAC6", cwframe="ECEDEB", cwpanel="232A36", cwlampf="8E9396", cwtruss="DADCDB", cwglass="5B7486", cwmull="C9CCCE",
               cwtrack="7A4836", cwbox="59636B", cweye="33567A", cwband="6E4531", cwwalk="93938F", cwroofred="A5483A", cwroofblue="4A6C96", cwturf="2E6A3A", cwfloor="B2B3AE", cwfacade="AFACA4", cwlouver="A8A69E", cwsign="F2F3F1", cwboard="0B0D11", cwframed="20252E", cworange="D9642B", cwbronze="6A4A34",
               cwasphalt="55585B", cwtapt="C9C3B8", cwtapt2="BDB5A8", cwtoff="B9BBBA", cwtlow="BFB3A3", cwtlow2="9C9C98", cwtroof="8E918F", cwcity="8B8D8A", cwwood="34472B", cwfar="5F7480", cwsea="6A8093", cwclay="A8744A", cwapt="E2E1DC", cwaptb="CBD1D6", cwaptc="B8AE9F", cwrooftop="607A6A", cwroofgray="9A9C9B", cwbrick="A5705A",
               cwteal="7FBBA6", cwgap="8C8F90", cwtan="C9BDA8", cwtand="8F8173", cwred="8E3A28", cwmart="E6E6E2", cwmartb="2E62A8", cwold="E4E6E6", cwolds="3A6CA0", cwplaza="A7A7A2", cwbark="5B4A3A", cwhedge="3E5A30", cwdry="8A6F47", cwwater="4A626A", cwbank="5B7040", cwpath="A8674E", cwflower="C9A42E", cwflowerb="B23A36", cwseatold="5F7188", cwfabric="DCDDDA", cwtower2="4A5056", cwfade="6888A3", cwbrown="5F4030", cwpole="B8262E")

kit.COL.update(cwdugled="3C6AA8", cwdugpic="7D97B2", cwdugpicb="8C949C", cwdeck="9A9EA0", cwhotel="D3C7B2", cwtowerw="CBC3B6", cwtowerd="8E8A84", cwball="ECEDEC", cwballin="D6D8DA", cwseam="B3262C", cwstatuea="A9C2EA", cwstatueb="5E8AE0", cwdmarka="4F86B0", cwdmarkb="0B1A38", cwdmarkc="B8925F", cwdmarkd="E6E5E0")
for keys, k in (("cwcity", 0.50), ("cwplaza cwwalk", 0.56), ("cwasphalt", 0.82), ("cwfloor cwcurb", 0.68), ("cwapt cwaptb cwaptc cwmart cwtan cwtand cwbrick cwteal cwrooftop cwroofgray cwold cwmartb cworange", 0.68),
                ("cwfacade cwroof cwslab cwsoffit cwconc cwaisle cwstep cwlouver cwframe cwtruss cwdry cwband cwtrack cwolds", 0.84), ("cwpad cwnavy cwblue cweye", 0.78), ("cwfade cwbrown", 0.66)):
    for key in keys.split():                                           # 게임의 낮 빛에서 사진의 밝기가 되도록 낮춘다
        kit.COL[key] = "".join(f"{round(int(kit.COL[key][i:i + 2], 16) * k):02X}" for i in (0, 2, 4))

pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_changwon")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100
MAP = json.load(open(os.path.join(HERE, "changwon_map.json"), encoding="utf-8"))


def lerp(table, x):
    xs = [p[0] for p in table]
    i = bisect.bisect_right(xs, x)
    if i == 0:
        return table[0][1]
    if i == len(xs):
        return table[-1][1]
    (a, p), (b, q) = table[i - 1], table[i]
    return p + (q - p) * (x - a) / (b - a)


def fence_at(deg, off=0.0):
    r = lerp(FENCE, deg) + off
    return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


def inside(p, x, y):
    c = False
    for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1]):
        if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
            c = not c
    return c


val = lambda v, s: v(s) if callable(v) else v


class Curve:
    """관중석이 따라가는 선. s 는 가운데(홈 또는 중견수)에서 잰 거리로 1루 쪽이 +, o 는 바깥쪽 거리"""

    def __init__(self, pts, soft):
        p = []
        for a, b in zip(pts, pts[1:]):
            n = max(1, round(math.dist(a, b) / 0.5))
            p += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]
        p.append(pts[-1])
        for _ in range(2 if soft else 0):
            w = round(soft / 0.5)
            q = []
            for i in range(len(p)):
                k = min(w, i, len(p) - 1 - i)
                part = p[i - k:i + k + 1]
                q.append((sum(a for a, _ in part) / len(part), sum(b for _, b in part) / len(part)))
            p = q
        self.p, run = p, [0.0]
        for a, b in zip(p, p[1:]):
            run.append(run[-1] + math.dist(a, b))
        mid = min(range(len(p)), key=lambda i: abs(p[i][1]))
        self.s = [r - run[mid] for r in run]
        self.lo, self.hi = self.s[0], self.s[-1]
        self.n = []
        for i in range(len(p)):
            a, b = p[max(0, i - 1)], p[min(len(p) - 1, i + 1)]
            k = math.dist(a, b)
            n = ((b[1] - a[1]) / k, -(b[0] - a[0]) / k)
            self.n.append(n if n[0] * (p[i][0] - 35) + n[1] * p[i][1] > 0 else (-n[0], -n[1]))
        m = len(p) // 2
        t = (p[m + 1][0] - p[m][0], p[m + 1][1] - p[m][1])
        self.ccw = self.n[m][0] * t[1] - self.n[m][1] * t[0] > 0       # 바깥 x 진행 방향이 위쪽인가

    def look(self, s):
        i = min(max(bisect.bisect_right(self.s, s) - 1, 0), len(self.s) - 2)
        f = (s - self.s[i]) / (self.s[i + 1] - self.s[i])
        mix = lambda u, v: (u[0] + (v[0] - u[0]) * f, u[1] + (v[1] - u[1]) * f)
        n = mix(self.n[i], self.n[i + 1])
        k = math.hypot(*n)
        return mix(self.p[i], self.p[i + 1]), (n[0] / k, n[1] / k)

    def at(self, s, o, z=0.0):
        p, n = self.look(s)
        return p[0] + n[0] * o, p[1] + n[1] * o, z

    def yaw(self, s):
        n = self.look(s)[1]
        return math.atan2(n[1], n[0])

    def inv(self, x, y):
        i = min(range(0, len(self.p)), key=lambda i: (self.p[i][0] - x) ** 2 + (self.p[i][1] - y) ** 2)
        p, n = self.p[i], self.n[i]
        return self.s[i], (x - p[0]) * n[0] + (y - p[1]) * n[1]


def span(a, b, step):
    n = max(1, math.ceil((b - a) / step - 1e-6))
    return [(a + (b - a) * i / n, a + (b - a) * (i + 1) / n) for i in range(n)]


def strip(m, c, s0, s1, a, b, color, step=2.0, skip=lambda s: False):
    """선을 따라가는 면. a, b 는 (바깥 거리, 높이)이고 a→b 의 왼쪽이 앞면이다: 안→바깥이면 위, 아래→위면 그라운드 쪽"""
    for u, v in span(s0, s1, step):
        if skip((u + v) / 2):
            continue
        q = [c.at(u, val(a[0], u), val(a[1], u)), c.at(u, val(b[0], u), val(b[1], u)), c.at(v, val(b[0], v), val(b[1], v)), c.at(v, val(a[0], v), val(a[1], v))]
        m.quad(*(q if c.ccw else q[::-1]), color)


def slab(m, c, s0, s1, o0, o1, z0, z1, color, step=2.0, under=None):
    strip(m, c, s0, s1, (o0, z1), (o1, z1), color, step)
    strip(m, c, s0, s1, (o1, z0), (o0, z0), under or color, step)
    strip(m, c, s0, s1, (o0, z0), (o0, z1), color, step)
    strip(m, c, s0, s1, (o1, z1), (o1, z0), color, step)


def rail(m, c, s0, s1, o, z, h, color="cwrail", bars=2, post=2.4, w=0.05):
    for k in range(bars):
        for u, v in span(s0, s1, 4.0):
            m.beam(c.at(u, val(o, u), val(z, u) + h * (k + 1) / bars), c.at(v, val(o, v), val(z, v) + h * (k + 1) / bars), w, color)
    for u, _ in span(s0, s1, post):
        m.beam(c.at(u, val(o, u), val(z, u)), c.at(u, val(o, u), val(z, u) + h), w, color)


def both(m, q, color):
    """양면 판. 두 면을 3cm 띄운다"""
    u, v = [q[2][i] - q[0][i] for i in range(3)], [q[3][i] - q[1][i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    k = 0.015 / (math.hypot(*n) or 1.0)
    m.quad(*[tuple(p[i] + n[i] * k for i in range(3)) for p in q], color)
    m.quad(*[tuple(p[i] - n[i] * k for i in range(3)) for p in q[::-1]], color)


def area_of(p):
    return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1])) / 2


def flat_poly(m, p, z, color):
    """오목할 수도 있는 바닥. 귀 자르기로 세모로 나눈다"""
    p = [tuple(k) for k in p]
    p = p if area_of(p) > 0 else p[::-1]
    guard = 0
    while len(p) > 2 and guard < 6000:
        for i in range(len(p)):
            guard += 1
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-6:
                continue
            if any(inside([a, b, c], *k) for k in p if k not in (a, b, c)):
                continue
            m.quad((*a, z), (*b, z), (*c, z), (*((c[0] + a[0]) / 2, (c[1] + a[1]) / 2), z), color)
            p.pop(i)
            break
        else:
            break


def walls(m, p, z0, z1, color):
    p = p if area_of(p) > 0 else p[::-1]
    for a, b in zip(p, p[1:] + p[:1]):
        m.quad((*b, z1), (*a, z1), (*a, z0), (*b, z0), color)


def smooth(p, cut):
    """모서리를 둥글린다. cut: 꼭짓점 번호 → 깎기 시작하는 거리 (m)"""
    out = []
    for i, b in enumerate(p):
        a, c, r = p[i - 1], p[(i + 1) % len(p)], cut.get(i)
        if not r:
            out.append(b)
            continue
        u, v = [tuple(b[k] + (e[k] - b[k]) * min(0.45, r / math.dist(b, e)) for k in (0, 1)) for e in (a, c)]
        out += [tuple((1 - t) ** 2 * u[k] + 2 * t * (1 - t) * b[k] + t * t * v[k] for k in (0, 1)) for t in (0, 0.2, 0.4, 0.6, 0.8, 1)]
    return out


mirror = lambda p: [(x, -y) for x, y in p[::-1] if y > 0] + p            # 홈에서 1루 폴대까지의 선을 3루 쪽까지
shell, field, city = Mesh("SM_Changwon_Shell"), Mesh("SM_Changwon_Field"), Mesh("SM_Changwon_City")
runs, seat_count, rnd = [], {}, random.Random(2019)
art = ads.Ads("Changwon")                                             # 이 컴퓨터에만 있는 2026시즌 광고 그림. 없으면 구장 이름 글자로 대신한다
if FAST:                                                              # 빠른 미리보기: 그늘 굽기를 건너뛴다
    Mesh.shade = lambda self, me, **k: None


def piece(path, d0, d1):
    """꺾은선에서 d0~d1 구간. 사이의 꺾이는 점을 모두 담는다"""
    out, run = [], 0.0
    for p, q in zip(path, path[1:]):
        n = math.dist(p, q)
        for d in (d0, d1):
            if run - 1e-9 <= d <= run + n + 1e-9:
                f = (d - run) / n
                out.append((d, (p[0] + (q[0] - p[0]) * f, p[1] + (q[1] - p[1]) * f)))
        if d0 < run + n < d1:
            out.append((run + n, q))
        run += n
    out.sort()
    return [p for i, (d, p) in enumerate(out) if i == 0 or d - out[i - 1][0] > 1e-6]


length = lambda path: sum(math.dist(p, q) for p, q in zip(path, path[1:]))


def along(c, s0, s1, o, step=1.0):
    """곡선을 따라가는 점들. s0 이 읽는 쪽의 왼쪽 끝"""
    n = max(1, math.ceil(abs(s1 - s0) / step))
    return [c.at(s0 + (s1 - s0) * i / n, o)[:2] for i in range(n + 1)]


def inset(path, d, center=(35.0, 0.0)):
    """그라운드 쪽으로 d 만큼 당긴 꺾은선"""
    out = []
    for i, p in enumerate(path):
        a, b = path[max(0, i - 1)], path[min(len(path) - 1, i + 1)]
        n = math.dist(a, b)
        x, y = (b[1] - a[1]) / n, -(b[0] - a[0]) / n
        k = d if x * (center[0] - p[0]) + y * (center[1] - p[1]) > 0 else -d
        out.append((p[0] + x * k, p[1] + y * k))
    return out


def rows_of(name, path, z0, z1, mesh=None, glow=False):
    """왼쪽에서 오른쪽으로 가는 선을 그림 비율에 맞는 칸으로 고르게 되풀이해 채운다"""
    if name not in art.tiles:
        return False
    n = max(1, round(length(path) / ((z1 - z0) * art.tiles[name]["ratio"])))
    for i in range(n):
        art.wall(mesh or shell, name, piece(path, length(path) * i / n, length(path) * (i + 1) / n), z0, z1, glow)
    return True


def lath(path, z0, z1, thick, color):
    """선을 따라 세운 얇은 판"""
    for p, q in zip(path, path[1:]):
        shell.box(((p[0] + q[0]) / 2, (p[1] + q[1]) / 2, (z0 + z1) / 2), (math.dist(p, q) + thick * 0.4, thick, z1 - z0), math.atan2(q[1] - p[1], q[0] - p[0]), color)

# --- 윤곽 [위 사진: 홈에서 담장까지 530픽셀 = 122m, 두 폴대도 오차 0.5m 안] ---
outfield = sorted({-45 + 90 * i / 90 for i in range(91)} | {a for a, _ in FENCE})
outfield = [fence_at(d) for d in outfield]
DUG0, DUG1 = (-7.0, 16.6), (11.2, 36.0)                                # 더그아웃 앞선
FOUL = [(-14.7, 0.0), (-14.5, 5.5), (-13.0, 9.6), DUG0, DUG1, (14.8, 37.3), (35.7, 44.6), (43.7, 46.9), (71.418, 71.418)]   # 파울 지역 담장 [2025-03 바로 위 사진: 더그아웃 끝에서 곧게 가다 43.7 m에서 꺾여 폴로]
BACK = [(-39.5, 0.0), (-39.4, 6.0), (-38.9, 12.0), (-37.6, 17.5), (-35.8, 22.0), (-33.5, 26.0), (-4.5, 54.3), (30.0, 75.3), (72.0, 75.3)]                             # 1층 관중석의 맨 뒤
B = Curve(mirror(BACK), 2.5)                                          # [위 사진] 1층 맨 뒤 경계는 곧은 사선: 홈 뒤만 둥글게(점을 촘촘히), 모서리는 짧게 다듬는다
C = Curve([fence_at(-45), fence_at(-7.33), fence_at(7.33), fence_at(45)], 1.5)
PITFIELD = [(x, y) for x, y in mirror(FOUL)] + outfield[::-1][1:-1]     # 그라운드
# 굴착형 구장: 그라운드(높이 0)는 바깥 광장·도로보다 SUNK 만큼 낮다. 정문으로 들어오면 한 바퀴 도는 통로에 닿고,
# 1층 관중석을 따라 그라운드로 내려간다 [자료: 지하 1층·지상 4층, 360도 개방형 통로, 클럽하우스는 지면보다 약 2 m 낮음].
# SUNK 6.3 m 는 [추정값]: 정문·외야 통로 사진에서 사람 키와 계단 단수로 어림했다. 단면도·공사 사진으로 확인한 숫자가 아니다.
# 바꾸면 바깥 땅(BASE), 외벽 밑단(ZG), 통로(ZC)와 1층 관중석이 함께 움직인다. 지형 지도(changwon_map.json)의 높이는 BASE 위에 더한다
SUNK = 6.3
ZC = SUNK + 0.2                                                        # 한 바퀴 도는 통로의 높이 [자료: 360도 개방형 통로]
P1, R1, N1 = 0.85, 0.215, 34                                          # 1층: 줄 깊이, 단차, 줄 수. 첫 줄은 그라운드와 거의 같은 높이 [자료]
UP0, UP1 = -106.0, 114.0                                              # 위층이 이어지는 범위. 3루 끝에는 유리 건물이 붙는다
EYE = 10.0                                                            # 백스크린 반너비 [위 사진]


def dug_poly(s):
    (x0, y0), (x1, y1) = DUG0, DUG1
    n = math.dist(DUG0, DUG1)
    ux, uy = (x1 - x0) / n, (y1 - y0) / n
    return [(x, y * s) for x, y in ((x0, y0), (x1, y1), (x1 - uy * 5.2, y1 + ux * 5.2), (x0 - uy * 5.2, y0 + ux * 5.2))]


DUGS = [dug_poly(1), dug_poly(-1)]
blocked = lambda x, y: inside(PITFIELD, x, y) or inside(DUGS[0], x, y) or inside(DUGS[1], x, y)

# --- 관중석 ---
RUN_GAP = 0.55                                                        # 의자 사이 [어림]


def tier(curve, key, edges, n, spot, ok, paint, pitch, desk=lambda s, k: None, aisle=1.2, step_color="cwstep", front=None, cell=1.0, seat=lambda s, k: True):
    """spot(줄) → (줄 앞의 바깥 거리, 높이). ok(s, 줄): 그 자리에 좌석이 있는가. front(s, 줄): 맨 앞줄 바닥이 닿는 벽까지의 거리"""
    for u, v in span(edges[0], edges[-1], cell):
        mid = (u + v) / 2
        rows = [k for k in range(n) if ok(mid, k)]
        for k in rows:
            o, z = spot(k)
            first = k == rows[0]
            o0 = front(mid, k) if first and front else o
            strip(shell, curve, u, v, (o0, z), (o + pitch + 0.02, z), step_color, 9)
            if not first:
                strip(shell, curve, u, v, (o, spot(k - 1)[1]), (o, z), step_color, 9)
    for e0, e1 in zip(edges, edges[1:]):
        for k in range(n):
            o, z = spot(k)
            width = math.dist(curve.at(e0, o), curve.at(e1, o))
            many = int((width - aisle) / RUN_GAP)
            chunk, kind = [], None

            def flush():
                if not chunk:
                    return
                runs.append((chunk[0], chunk[-1], len(chunk), kind[0]))
                seat_count[key] = seat_count.get(key, 0) + len(chunk)
                if kind[1]:                                            # 의자 앞의 긴 탁자: 상판, 앞판, 다리
                    (x0, y0, z0), (x1, y1, _) = chunk[0], chunk[-1]
                    w = math.dist((x0, y0), (x1, y1)) + (0.40 if kind[1] == "cwbronze" else 0.22)   # [17차 채점] 테이블석은 두 자리마다 따로 떨어진 탁자
                    s, _ = curve.inv((x0 + x1) / 2, (y0 + y1) / 2)
                    a = curve.yaw(s)
                    x, y = (x0 + x1) / 2 - math.cos(a) * 0.72, (y0 + y1) / 2 - math.sin(a) * 0.72
                    shell.box((x, y, z0 + 0.72), (0.42, w, 0.05), a, kind[1])
                    shell.box((x - math.cos(a) * 0.16, y - math.sin(a) * 0.16, z0 + 0.52), (0.03, w - 0.1, 0.34), a, "cwbronze" if kind[1] == "cwbronze" else "cwtable")
                    for t in (-0.46, 0.46):
                        shell.box((x - math.sin(a) * t * w, y + math.cos(a) * t * w, z0 + 0.36), (0.05, 0.05, 0.72), a, "cwrail")
                chunk.clear()

            for i in range(many + 1):
                s = e0 + (e1 - e0) * (0.5 + (i - (many - 1) / 2) * RUN_GAP / width)
                tint = desk(s, k) if i < many else None
                good = i < many and ok(s, k) and seat(s, k) and not (tint and k % 2 == 0)
                now = (paint(s, k), tint) if good else None
                if chunk and (not good or now != kind or len(chunk) == (4 if kind[1] == "cwbronze" else 2 if kind[1] else 8)):
                    flush()
                if good:
                    kind = now
                    chunk.append(curve.at(s, o + pitch * 0.62, z))
            flush()
    for e in edges[1:-1]:                                             # 통로 계단: 밝은 디딤판, 노란 줄눈 대신 어두운 모서리, 난간
        line = []
        for k in range(n):
            if not ok(e, k) or not seat(e, k):
                continue
            o, z = spot(k)
            a = curve.yaw(e)
            rise = z - spot(k - 1)[1] if k else spot(1)[1] - z
            shell.box(curve.at(e, o + pitch * 0.25, z - rise * 0.25 + 0.02), (pitch * 0.5, aisle, rise * 0.5 + 0.04), a, "cwaisle")
            shell.box(curve.at(e, o + pitch * 0.75, z + 0.01), (pitch * 0.5, aisle, 0.04), a, "cwaisle")
            shell.box(curve.at(e, o + 0.03, z + 0.045), (0.05, aisle, 0.01), a, "stripe")
            line.append(curve.at(e, o + 0.3, z))
        for i in range(0, len(line) - 1, 4):                           # 계단 가운데 손잡이
            p, q = line[i], line[min(i + 3, len(line) - 1)]
            up = lambda v: (v[0], v[1], v[2] + 0.92)
            shell.beam(p, up(p), 0.045, "cwrail")
            shell.beam(q, up(q), 0.045, "cwrail")
            shell.beam(up(p), up(q), 0.045, "cwrail")


spot1 = lambda k: (-P1 * (N1 - k), ZC - R1 * (N1 - max(k, 5)) - 0.05)   # 1층: 맨 뒤 통로에서 거꾸로 맞춘다. 담장이 꺾인 곳만 앞 다섯 줄이 더 있다(거의 평평)


def ok1(s, k):
    o = spot1(k)[0]
    return not blocked(*B.at(s, o - 0.35)[:2])


def front1(s, k):
    o = spot1(k)[0]
    while o > -40 and not blocked(*B.at(s, o - 0.2)[:2]):
        o -= 0.2
    return o


def floor1(s):
    """맨 앞줄 바닥의 높이"""
    return next((spot1(k)[1] for k in range(N1) if ok1(s, k)), ZC)


half = [0.0, 8.0, 16.0, 23.5, 31.0, 38.5, 47.0, 55.5, 64.0, 72.5, 80.5, 88.5, 96.5, 104.5, 113.0, 121.5, 130.0, 138.5, B.hi - 0.4]   # [위 사진] 홈 뒤 가운데 계단부터 약 8 m마다 계단이 있다
edges1 = [-e for e in half[::-1] if e > 0] + half
CROSS = 8                                                              # [위 사진] 홈 뒤 곡선 구간은 앞에서 아홉째 줄이 가로 통로
cross1 = lambda s, k: not (k == CROSS and abs(s) < 31.0)
premium = lambda s: abs(s) < 5.6                                       # 113구역 앞쪽: 남색 가죽 특별석 180석 [자료]


def desk1(s, k):
    if abs(s) < 16 and any(not ok1(s, k - j) for j in range(1, 7)):     # 홈 바로 뒤 앞줄: 갈색 긴 책상 [전경]
        return "cwbronze"
    if abs(s) < 5.6:
        return "cwdesk" if k > 24 else None
    if -65.5 < s < 29.5:                                               # 중앙 테이블석과 3루 테이블석 [좌석 배치도 112~117구역]
        return "cwdesk"
    if -89.5 < s < -65.5:                                              # 3루 미니테이블석 [118, 119구역]
        return "cwdesk"
    return None


tier(B, "1층", edges1, N1, spot1, ok1, lambda s, k: 1 if premium(s) and k < 25 else 0, P1, desk1, 1.25, front=front1, seat=cross1)
strip(shell, B, -31.0, 31.0, (spot1(CROSS)[0], spot1(CROSS)[1] + 0.012), (spot1(CROSS)[0] + P1 + 0.02, spot1(CROSS)[1] + 0.012), "cwaisle", 1.0,
      skip=lambda s: not ok1(s, CROSS))
IN = dict(step=1.0)
strip(shell, B, B.lo, B.hi, (-0.02, ZC - 0.05 - R1), (-0.02, ZC), "cwstep", 1.0)   # 맨 뒷줄 뒤의 턱
strip(shell, B, B.lo, B.hi, (-0.02, ZC), (3.2, ZC), "cwfloor", 2.0)
rail(shell, B, B.lo + 1, B.hi - 1, 0.25, ZC, 1.05)

# 위층. 2층 9줄, 3층과 4층은 유리방 앞의 두 줄 [2019년 노을 사진, 좌석 배치도]
Z2, R2, P2 = 11.35, 0.42, 0.85
spot2 = lambda k: (1.5 + P2 * k, Z2 + R2 * k)
always = lambda s, k: True
up_edges = [UP0 + (UP1 - UP0) * i / 19 for i in range(20)]
desk2 = lambda s, k: "cwdesk" if abs(s) < 42 else None
tier(B, "2층", up_edges, 9, spot2, always, lambda s, k: 0, P2, desk2, 1.2, cell=2.0)
slab(shell, B, UP0, UP1, 0.60, 1.50, 10.15, Z2, "cwslab", under="cwsoffit")
strip(shell, B, UP0, UP1, (12.0, 10.15), (1.5, 10.15), "cwsoffit")
strip(shell, B, UP0, UP1, (9.15, 15.1), (12.0, 15.1), "cwfloor")
strip(shell, B, UP0, UP1, (0.50, 10.10), (0.50, 11.30), "cwled")       # 2층 난간을 따라 도는 띠 전광판, 약 200m [자료]
strip(shell, B, UP0, UP1, (0.50, 11.30), (0.62, 11.30), "cwdark")
if rows_of("ring", along(B, UP1 - 3.4, UP0 + 3.4, 0.46, 2.0), 10.13, 11.27, glow=True):   # [2026년 사진] 띠 전광판: 되풀이하는 광고, 양 끝은 시계
    for s0, s1 in ((UP1 - 3.4, UP1), (UP0, UP0 + 3.4)):
        strip(shell, B, s0, s1, (0.47, 10.13), (0.47, 11.27), "cwboard")
        shell.text("18:30", B.at((s0 + s1) / 2, 0.44, 10.70), B.yaw((s0 + s1) / 2) + math.pi, 0.80, "cwsign")
else:
    for k in range(13):
        s = UP0 + 9 + (UP1 - UP0 - 18) * k / 12
        shell.text(("CHANGWON NC PARK", "창원NC파크", "GAME DAY")[k % 3], B.at(s, 0.46, 10.70), B.yaw(s) + math.pi, 0.80, "cwsign")
for u, v in span(UP0, UP1, 2.0):                                       # 유리 난간
    both(shell, [B.at(u, 0.72, 11.35), B.at(v, 0.72, 11.35), B.at(v, 0.72, 12.25), B.at(u, 0.72, 12.25)], "clear")
rail(shell, B, UP0, UP1, 0.72, Z2, 0.95, bars=1, post=2.0)

for key, zb, o0, back in (("3층", 17.0, 8.7, 12.0), ("4층", 21.0, 9.2, 12.4)):
    spot = lambda k, zb=zb, o0=o0: (o0 + 0.45 + 0.9 * k, zb + 0.45 + 0.35 * k)
    slab(shell, B, UP0, UP1, o0, o0 + 0.35, zb, zb + 1.30, "cwslab", under="cwsoffit")
    strip(shell, B, UP0, UP1, (back, zb), (o0 + 0.35, zb), "cwsoffit")
    tier(B, key, up_edges, 2, spot, always, lambda s, k: 0, 0.9, aisle=1.4, cell=2.0)
    strip(shell, B, UP0, UP1, (o0 + 2.20, zb + 0.82), (back, zb + 0.82), "cwfloor")
    strip(shell, B, UP0, UP1, (o0 + 2.2, zb + 0.5), (o0 + 2.2, zb + 0.82), "cwstep")
    rail(shell, B, UP0, UP1, o0 + 0.17, zb + 1.30, 0.28, bars=1, post=3.0)
    zr = zb + 0.82
    ceil, deep = zb + 4.0, 14.7
    strip(shell, B, UP0, UP1, (back, zr), (deep, zr), "cwfloor")
    strip(shell, B, UP0, UP1, (deep, ceil), (back, ceil), "cwsoffit")
    strip(shell, B, UP0, UP1, (deep, zr), (deep, ceil), "cwwarm")        # [2019년 사진] 안쪽의 밝은 갈색 벽
    for n_, (s, e) in enumerate(span(UP0, UP1, 20.0)):
        sort = (n_ + 2 * (key == "4층")) % 4                             # 짙은 유리방, 트인 라운지, 불 켜진 유리방
        room = sort not in (1, 2)
        a = B.yaw(s)
        shell.box(B.at(s, (back + deep) / 2 - 0.1, (zr + ceil) / 2), (deep - back + 0.5, 0.45, ceil - zr), a, "cwslab")
        if room:                                                       # 앞은 유리, 문 한 쌍과 가는 창틀
            both_ = [(u, v) for u, v in span(s + 0.3, e - 0.3, 1.6)]          # [2019년 사진] 좁은 창틀이 촘촘하다
            for i, (u, v) in enumerate(both_):
                if sort:                                               # 불 켜진 방은 유리를 그리지 않아야 안이 보인다
                    both(shell, [B.at(u, back, zr), B.at(v, back, zr), B.at(v, back, ceil), B.at(u, back, ceil)], "cwbox")
                shell.beam(B.at(u, back - 0.04, zr), B.at(u, back - 0.04, ceil), 0.09, "cwmull")
            slab(shell, B, s + 0.3, e - 0.3, back - 0.08, back, zr + 2.25, zr + 2.34, "cwmull", 4.0)
            slab(shell, B, s + 0.3, e - 0.3, back - 0.10, back, ceil - 0.35, ceil, "cwslab", 4.0)
        else:                                                          # 기둥, 높은 탁자, 안쪽 문
            for q in (0.25, 0.5, 0.75):
                shell.box(B.at(s + (e - s) * q, back + 0.1, (zr + ceil) / 2), (0.42, 0.42, ceil - zr), a, "cwslab")
            slab(shell, B, s + 1.0, e - 1.0, back + 0.4, back + 0.8, zr + 0.98, zr + 1.04, "cwbronze", 4.0)
            for q in (0.2, 0.5, 0.8):
                shell.box(B.at(s + (e - s) * q, deep - 0.06, zr + 1.1), (0.08, 1.5, 2.2), a, "cwdark")
        if sort in (1, 2):                                             # 안쪽 벽: 짙은 칸과 밝은 칸, 벽 화면, 칸막이
            for i in range(6):
                q = (i + 0.5) / 6
                if i % 2 == (n_ % 2):
                    shell.box(B.at(s + (e - s) * q, deep - 0.05, (zr + ceil) / 2), (0.08, (e - s) / 6 - 0.1, ceil - zr), a, "cwroom")
                    shell.box(B.at(s + (e - s) * q, deep - 0.12, zr + 1.9), (0.06, 1.5, 0.9), a, "cwdark")
                shell.box(B.at(s + (e - s) * i / 6, deep - 0.7, (zr + ceil) / 2), (1.4, 0.18, ceil - zr), a, "cwslab")
            slab(shell, B, s + 0.3, e - 0.3, back + 0.2, deep, ceil - 0.42, ceil - 0.36, "cwroom", 4.0)
        for q in (0.12, 0.3, 0.5, 0.7, 0.88):                          # 천장의 길쭉한 등
            shell.box(B.at(s + (e - s) * q, back + 1.2, ceil - 0.04), (0.16, 1.3, 0.05), a, "lamp")
strip(shell, B, UP0, UP1, (12.0, 15.1), (12.0, 17.0), "cwroom")
HOME_SIGN = along(B, 26.0, -26.0, 8.62, 0.5)                             # [2026년 사진] 홈 뒤 3층 콘크리트 띠의 남색 글자, 전체 약 36 m
art.wall(shell, "hs", piece(HOME_SIGN, length(HOME_SIGN) / 2 - 18.0, length(HOME_SIGN) / 2 + 18.0), 16.92, 18.42)
Z5 = 25.0                                                             # 지붕 바닥판
slab(shell, B, UP0, UP1, 8.3, 15.0, Z5, Z5 + 0.75, "cwroof", under="cwsoffit")
for e in (UP0, UP1):                                                  # 위층의 양 끝 벽: 층마다 바닥판의 두께가 보인다
    side = [B.at(e, 12.0, ZC), B.at(e, 15.0, ZC), B.at(e, 15.0, Z5), B.at(e, 12.0, Z5)]
    both(shell, side, "cwfacade")
    both(shell, [B.at(e, 0.6, 10.15), B.at(e, 12.0, 10.15), B.at(e, 12.0, 15.1), B.at(e, 0.6, 11.4)], "cwslab")
    for zb, o0 in ((17.0, 8.7), (21.0, 9.2)):
        both(shell, [B.at(e, o0, zb), B.at(e, 12.2, zb), B.at(e, 12.2, zb + 0.9), B.at(e, o0, zb + 1.3)], "cwslab")
for s, _ in span(UP0 + 1, UP1 - 1, 8.0):                               # 통로의 둥근 기둥
    for i in range(8):
        a0, a1 = math.tau * i / 8, math.tau * (i + 1) / 8
        x, y, _ = B.at(s, 2.2)
        e = lambda a, z: (x + 0.42 * math.cos(a), y + 0.42 * math.sin(a), z)
        shell.quad(e(a0, ZC), e(a1, ZC), e(a1, 10.15), e(a0, 10.15), "cwconc")

# 통로 안쪽 매점: 어두운 안과 줄지은 간판 [어림: 자리와 크기]
strip(shell, B, UP0, UP1, (12.0, ZC), (12.0, 10.15), "cwroom")
for k, (u, v) in enumerate(span(UP0 + 2, UP1 - 2, 7.4)):               # 매점 사이의 벽기둥, 문, 메뉴판 불빛
    a = B.yaw(u)
    shell.box(B.at(u, 11.75, 8.3), (0.5, 0.9, 3.7), a, "cwconc")
    shell.box(B.at(u + 1.0, 11.88, 7.65), (0.08, 0.9, 2.2), a, "cwwarm")
    shell.box(B.at((u + v) / 2, 7.0, 10.08), (0.22, 4.5, 0.06), a, "lamp")
SHOP = ("FOOD", "카페", "CHANGWON", "매점", "STORE", "치킨", "BEER", "분식")
for k, (u, v) in enumerate(span(UP0 + 2, UP1 - 2, 7.4)):
    s, a = (u + v) / 2, B.yaw((u + v) / 2)
    shell.box(B.at(s, 11.85, 9.35), (0.25, 5.8, 0.85), a, ("cwnavy", "cwbronze", "cwblue", "cworange")[k % 4])
    shell.text(SHOP[k % 8], B.at(s, 11.70, 9.35), a + math.pi, 0.55, "cwsign")
    shell.box(B.at(s, 11.80, 7.05), (0.45, 5.6, 1.1), a, "cwconc")
    shell.box(B.at(s, 11.95, 8.2), (0.06, 5.4, 1.2), a, "window")

# 지붕 [2025년 위 사진: 꺾이는 점을 하나씩 잼, 2019년 노을 사진, 항공 사진]
# 바닥판 앞 끝에 선 기둥이 그라운드 쪽으로 내민 철골. 곧은 긴 구간 넷과 짧은 판 일곱이 이어지고 양 끝은 흰 삼각 판이다
CAN_IN = [(33.5, -76.3), (-4.4, -55.6), (-32.1, -28.5), (-37.1, -21.5), (-40.4, -12.8), (-42.0, -4.8), (-42.0, 3.8), (-40.8, 12.1), (-37.4, 19.8), (-32.7, 26.9), (-3.8, 54.9), (33.5, 74.9)]
CAN_OUT = [(29.4, -83.7), (-8.7, -62.4), (-37.1, -31.6), (-42.9, -23.9), (-46.9, -14.1), (-49.1, -5.4), (-49.1, 4.4), (-46.9, 14.0), (-42.9, 23.2), (-37.4, 30.9), (-8.1, 62.0), (29.1, 82.3)]
CAN_RUN = [0.0]
for p, q in zip(CAN_IN, CAN_IN[1:]):
    CAN_RUN.append(CAN_RUN[-1] + math.dist(p, q))
CAN_Z = lambda w: 31.2 - 0.9 * w                                       # 그라운드 쪽이 조금 높다


def canopy(s, w, dz=0.0):
    """s: 안쪽 선을 따라 3루 끝에서 잰 거리, w: 안쪽 선 0 ~ 바깥 선 1"""
    i = min(max(bisect.bisect_right(CAN_RUN, s) - 1, 0), len(CAN_IN) - 2)
    f = (s - CAN_RUN[i]) / (CAN_RUN[i + 1] - CAN_RUN[i])
    p, q = [[u[k] + (v[k] - u[k]) * f for k in (0, 1)] for u, v in ((CAN_IN[i], CAN_IN[i + 1]), (CAN_OUT[i], CAN_OUT[i + 1]))]
    return p[0] + (q[0] - p[0]) * w, p[1] + (q[1] - p[1]) * w, CAN_Z(w) + dz


ROWS_ = 12                                                            # [위 사진] 작은 직사각형 판이 촘촘하다
for i, (s0, s1) in enumerate(zip(CAN_RUN, CAN_RUN[1:])):
    e0, e1 = s0 + 0.28, s1 - 0.28                                      # 꺾이는 곳마다 판 사이가 벌어지고 흰 틀이 보인다
    cols = span(e0, e1, 1.9)
    for u, v in cols:
        for k in range(ROWS_):
            w0, w1 = 0.03 + 0.95 * k / ROWS_, 0.03 + 0.95 * (k + 1) / ROWS_
            both(shell, [canopy(u + 0.06, w0 + 0.005), canopy(u + 0.06, w1 - 0.005), canopy(v - 0.06, w1 - 0.005), canopy(v - 0.06, w0 + 0.005)], "cwpanel")
    for j, (u, v) in enumerate(cols):
        shell.beam(canopy(u, 0.0, -0.10), canopy(u, 1.0, -0.10), 0.12 if j else 0.34, "cwframe")
        if j % 2 == 0:
            shell.beam(canopy(u, -0.12, -0.55), canopy(u, 1.0, -0.35), 0.16, "cwtruss")     # 판을 받치는 보
    shell.beam(canopy(e1, 0.0, -0.10), canopy(e1, 1.0, -0.10), 0.34, "cwframe")
    for k in range(ROWS_ + 1):
        w = 0.03 + 0.95 * k / ROWS_
        shell.beam(canopy(e0, w, -0.06), canopy(e1, w, -0.06), 0.30 if k in (0, ROWS_) else 0.09, "cwframe")
    inner = [canopy(s0, -0.16, 0.10), canopy(s0, 0.02, 0.06), canopy(s1, 0.02, 0.06), canopy(s1, -0.16, 0.10)]
    both(shell, inner, "cwframe")                                      # 앞 끝의 넓은 흰 띠
    both(shell, [canopy(s0, -0.16, 0.10), canopy(s1, -0.16, 0.10), canopy(s1, -0.16, -0.42), canopy(s0, -0.16, -0.42)], "cwframe")
    both(shell, [canopy(s0, 1.0, 0.0), canopy(s1, 1.0, 0.0), canopy(s1, 1.0, -0.36), canopy(s0, 1.0, -0.36)], "cwframe")
    both(shell, [canopy(s0, 0.975, 0.03), canopy(s1, 0.975, 0.03), canopy(s1, 1.10, 0.02), canopy(s0, 1.10, 0.02)], "cwframe")   # [위 사진] 판 줄 뒤쪽의 넓은 흰 테
    for w, dz in ((-0.10, -2.3), (0.22, -2.1)):                        # 앞 끝 밑의 정비 통로
        shell.beam(canopy(s0, w, dz), canopy(s1, w, dz), 0.16, "cwtruss")
    shell.beam(canopy(s0, 0.97, 0) [:2] + ((Z5 + 0.75) + 1.15,), canopy(s1, 0.97, 0)[:2] + ((Z5 + 0.75) + 1.15,), 0.30, "cwtruss")      # 기둥 밑을 잇는 흰 난간
for s, _ in span(0.6, CAN_RUN[-1] - 0.6, 3.8):                           # 통로를 매단 줄
    shell.beam(canopy(s, -0.10, -0.4), canopy(s, -0.10, -2.3), 0.10, "cwtruss")
    shell.beam(canopy(s, 0.22, -0.4), canopy(s, 0.22, -2.1), 0.10, "cwtruss")
    shell.beam(canopy(s, -0.10, -2.3), canopy(s, 0.22, -2.1), 0.10, "cwtruss")
for s, v in span(1.0, CAN_RUN[-1] - 1.0, 8.2):                           # 기둥, 앞으로 뻗은 빗살, 뒤로 당기는 줄
    for s_ in ((s, v) if v > CAN_RUN[-1] - 1.1 else (s,)):
        foot = lambda w, z=(Z5 + 0.75): (*canopy(s_, w)[:2], z)
        shell.beam(foot(1.03), canopy(s_, 1.03, -0.3), 0.42, "cwtruss")
        shell.beam(foot(1.03, (Z5 + 0.75) + 0.3), canopy(s_, 0.22, -2.1), 0.26, "cwtruss")
        shell.beam(foot(1.03, (Z5 + 0.75) + 2.6), canopy(s_, 0.50, -0.4), 0.20, "cwtruss")
        shell.beam(canopy(s_, 0.22, -2.1), canopy(s_, 0.50, -0.4), 0.16, "cwtruss")
        shell.beam(foot(1.45), canopy(s_, 1.0, -0.3), 0.18, "cwtruss")
        shell.box(foot(1.03, (Z5 + 0.75) + 0.15), (0.9, 0.9, 0.3), 0, "cwconc")
for pts in ([(33.5, -76.3), (29.4, -83.7), (31.3, -85.3), (43.3, -80.1), (34.6, -75.7)], [(33.5, 74.9), (29.1, 82.3), (29.8, 83.5), (43.0, 79.2), (34.4, 74.0)]):   # 양 끝의 흰 삼각 판과 격자
    zt = lambda q: 31.2 - 0.9 * min(1, max(0, math.dist(q, pts[0]) / 8.5 if q in pts[1:3] else 0))
    for k in range(1, len(pts) - 1):
        both(shell, [(*pts[0], zt(pts[0])), (*pts[k], zt(pts[k])), (*pts[k + 1], zt(pts[k + 1])), (*pts[0], zt(pts[0]))], "cwframe")
    for a, b in zip(pts, pts[1:] + pts[:1]):
        shell.beam((*a, zt(a) - 0.12), (*b, zt(b) - 0.12), 0.28, "cwframe")
    for k in range(1, 6):
        f = k / 6
        a, b = [tuple(u[j] + (v[j] - u[j]) * f for j in (0, 1)) for u, v in ((pts[0], pts[3]), (pts[2], pts[3]))]
        shell.beam((*a, 31.2), (*b, 30.3 + 0.9 * f), 0.07, "cwlouver")
CAN_LEN = CAN_RUN[-1]
for c0, c1 in ((4, 12), (23, 41), (49, 66), (70, 86), (91, 107)):         # 조명: 앞 끝 밑에 묶음마다 세 줄 [노을 사진: 끝은 짧은 묶음]
    for s0, s1 in ((c0, c1), (CAN_LEN - c1, CAN_LEN - c0)):
        for u, v in span(s0, s1, 1.05):
            s = (u + v) / 2
            (x0, y0, _), (x1, y1, _) = canopy(s, 0), canopy(s, 1)
            a = math.atan2(y1 - y0, x1 - x0)
            for j in range(3):
                x, y, z = canopy(s, -0.07 + 0.075 * j, -1.05 - 0.10 * j)
                shell.box((x, y, z), (0.34, 0.80, 0.46), a, "cwframe")
                shell.box((x - math.cos(a) * 0.19, y - math.sin(a) * 0.19, z - 0.03), (0.05, 0.72, 0.38), a, "lamp")

# --- 파울 지역 담장: 관중석 앞 바닥보다 1m 높은 남색 쿠션 벽 ---
def low_wall(p, q, h0, h1, color="cwpad", thick=0.28):
    n = math.dist(p, q)
    ox, oy = (q[1] - p[1]) / n, -(q[0] - p[0]) / n
    if ox * (p[0] - 35) + oy * p[1] < 0:
        ox, oy = -ox, -oy
    mid = (p[0] + q[0]) / 2 + ox * thick / 2, (p[1] + q[1]) / 2 + oy * thick / 2
    shell.box((*mid, min(h0, h1) / 2), (n, thick, min(h0, h1)), math.atan2(q[1] - p[1], q[0] - p[0]), color)
    if abs(h0 - h1) > 0.01:
        a, b, lo = (p, h0), (q, h1), min(h0, h1)
        for o in (0.0, thick):
            g = lambda e, z: (e[0] + ox * o, e[1] + oy * o, z)
            both(shell, [g(p, lo - 0.01), g(q, lo - 0.01), g(q, h1), g(p, h0)], color)
        both(shell, [(*p, h0), (p[0] + ox * thick, p[1] + oy * thick, h0), (q[0] + ox * thick, q[1] + oy * thick, h1), (*q, h1)], color)


def wall_top(x, y):
    s, _ = B.inv(x, y)
    return max(1.15, min(floor1(s) + 1.0, ZC + 1.0))


HIGH_PAD = [(0.0, 3.4), (14.5, 3.4), (20.0, 2.6), (26.0, 1.85), (31.0, 1.4), (36.0, 1.15), (40.0, 1.15)]   # [2026년 사진] 폴에서 잰 거리 → 쿠션 높이
for side in (1, -1):
    for p, q in zip(FOUL, FOUL[1:]):
        if p == DUG0:
            continue
        for i, (u, v) in enumerate(span(0, 1, 1.5 / math.dist(p, q))):
            a, b = [(p[0] + (q[0] - p[0]) * t, (p[1] + (q[1] - p[1]) * t) * side) for t in (u, v)]
            h0, h1 = wall_top(*a), wall_top(*b)
            n = math.dist(p, q)
            wx, wy = -(q[1] - p[1]) / n, (q[0] - p[0]) / n * side        # 그라운드 쪽
            if (35.0 - p[0]) * wx - p[1] * side * wy < 0:
                wx, wy = -wx, -wy
            if p[0] > 11.0:                                            # 더그아웃 너머: 관중석 단의 모서리가 담장 앞으로 비어져 나오지 않게 25 cm 앞으로
                a, b = (a[0] + wx * 0.25, a[1] + wy * 0.25), (b[0] + wx * 0.25, b[1] + wy * 0.25)
            if q == FOUL[-1]:                                          # [2026년 사진] 폴 쪽은 3.4 m 남색 쿠션이 홈 쪽으로 낮아지고, 그 위는 콘크리트
                g0, g1 = [lerp(HIGH_PAD, math.dist(e, (q[0], q[1] * side))) for e in (a, b)]
                if max(h0 - g0, h1 - g1) > 0.05:
                    n = math.dist(a, b)
                    ox, oy = (b[1] - a[1]) / n * 0.05 * side, -(b[0] - a[0]) / n * 0.05 * side
                    ox, oy = (ox, oy) if oy * side > 0 else (-ox, -oy)
                    low_wall((a[0] + ox, a[1] + oy), (b[0] + ox, b[1] + oy), max(h0, g0 - 0.05), max(h1, g1 - 0.05), "cwconc")
                h0, h1 = g0, g1
            low_wall(a, b, h0, h1, thick=0.40)
    end = [(71.418, 71.418 * side), (72.0, 75.3 * side)]
    both(shell, [(*end[0], 0), (*end[1], 0), (*end[1], ZC + 1.0), (*end[0], ZC + 1.0)], "cwpad")
    flat_poly(shell, [(72.0, 75.4 * side), B.at(B.hi * side, 26.0)[:2], C.at(C.hi * side, 26.0)[:2], C.at(C.hi * side, 10.6)[:2]], ZC - 0.04, "cwfloor")
    flat_poly(shell, [(71.418, 71.418 * side), (72.0, 75.2 * side), B.at(B.hi * side, 3.0)[:2], C.at(C.hi * side, 11.0)[:2]], ZC, "cwfloor")
for side in (1, -1):                                                  # [2026년 사진] 파울 담장의 광고: 폴 쪽 높은 쿠션, 더그아웃 옆 낮은 담장
    mark = "fr" if side > 0 else "fl"
    high = inset([(x, y * side) for x, y in (FOUL[-1], FOUL[-2])], 0.28)
    low = inset([(x, y * side) for x, y in (FOUL[-2], FOUL[-3], FOUL[-4])], 0.29)
    high, low = (high, low) if side > 0 else (high[::-1], low[::-1])
    art.wall(shell, mark, piece(high, 0.0, 24.5) if side > 0 else piece(high, 7.0, 22.8), 0.0, 3.4)
    rows_of(mark + "low", low, 0.32, 1.04)
BS = [(-7.0, 16.6), (-13.0, 9.6), (-14.5, 5.5), (-14.7, 0.0), (-14.5, -5.5), (-13.0, -9.6), (-7.0, -16.6)]   # 홈 뒤 담장: 그라운드에서 볼 때 왼쪽이 1루
bs = lambda d0, d1, o: piece(inset(BS, o), length(inset(BS, o)) / 2 + d0, length(inset(BS, o)) / 2 + d1)
lath(bs(-9.0, 9.0, 0.03), 0.06, 1.03, 0.08, "cwboard")                  # [2026년 사진] 포수 뒤 화면 18 m, 그 위의 남색 난간 띠
lath(bs(-9.1, 9.1, 0.02), 1.03, 1.37, 0.14, "cwnavy")
for d in (-9.1, 9.1):
    x, y = bs(min(d, 0), max(d, 0), 0.02)[0 if d < 0 else -1]
    shell.box((x, y, 0.70), (0.30, 0.30, 1.40), math.atan2(y, x + 60), "cwnavy")
if art:
    art.wall(shell, "bs", bs(-8.9, 8.9, 0.09), 0.10, 1.00, True)
    rows_of("bsband", bs(-9.0, 9.0, 0.11), 1.05, 1.35)
    lath(bs(-6.7, 3.4, -0.06), 1.36, 1.80, 0.08, "cwdark")               # 띠 위의 작은 고정판 다섯
    art.wall(shell, "bsdesk", bs(-6.7, 3.4, 0.0), 1.38, 1.79)
    for d0, d1 in ((-14.6, -9.35), (9.35, 14.6)):
        art.wall(shell, "bsside", bs(d0, d1, 0.04), 0.14, 0.95)
else:
    shell.text("CHANGWON NC PARK", (-14.58, 0, 0.55), 0.0, 0.62, "cwsign")

# 더그아웃 [위 사진: 파란 지붕 약 26m]
for side in (1, -1):
    n = math.dist(DUG0, DUG1)
    ux, uy = (DUG1[0] - DUG0[0]) / n, (DUG1[1] - DUG0[1]) / n
    g = lambda u, o, z: (DUG0[0] + ux * u - uy * o, (DUG0[1] + uy * u + ux * o) * side, z)
    yaw, face = math.atan2(uy * side, ux), math.atan2(-ux * side, uy)
    PIT = 5.6                                                          # 홈 쪽 끝은 지붕 없이 트인 계단과 사진석 [전경]
    m = (PIT + n) / 2
    shell.box(g(m, 3.85, 2.42), (n - PIT, 3.3, 0.36), yaw, "cwblue")    # 지붕. 앞쪽 2m 는 지붕이 없다 [전경]
    shell.box(g(m, 3.95, 2.62), (n - PIT - 0.5, 2.7, 0.06), yaw, "cwdugled")   # [전경] 지붕 위 전체가 짙은 파란 화면, 글자와 사진 칸
    if not art.ground(shell, "dugroof", g(m, 3.95, 2.665), face, 2.7, n - PIT - 0.5):   # [2026년 사진] 파란 인쇄판에 흰 로고만
        shell.flat("CHANGWON" if side > 0 else "GYEONGNAM", g(m, 3.95, 2.67), yaw + math.pi if side < 0 else yaw, 1.6, "cwsign")
    shell.box(g(m, 2.22, 2.36), (n - PIT, 0.18, 0.62), yaw, "cwnavy")
    shell.box(g(n / 2, 5.1, 1.2), (n, 0.2, 2.4), yaw, "cwroom")     # [37차 채점] 검은 구멍처럼 보이지 않게 회색 뒷벽 [32차 채점] 안쪽 뒷벽은 그늘: 앞면과 깊이 차이가 보이게
    shell.box(g(n / 2, 2.6, 0.06), (n, 5.0, 0.08), yaw, "cwstep")
    shell.box(g((PIT + n) / 2, 4.55, 0.45), (n - PIT - 1.0, 0.7, 0.12), yaw, "cwnavy")   # 뒷벽 앞 긴 의자
    shell.box(g((PIT + n) / 2, 4.85, 0.75), (n - PIT - 1.0, 0.1, 0.5), yaw, "cwnavy")
    shell.box(g(n - 0.15, 2.6, 1.2), (0.3, 5.0, 2.4), yaw, "cwnavy")
    shell.box(g(PIT, 3.7, 1.2), (0.3, 2.8, 2.4), yaw, "cwnavy")
    shell.box(g(0.15, 2.6, 1.35), (0.3, 5.0, 2.7), yaw, "cwconc")
    for k in range(6):                                                 # 트인 계단: 안쪽 좌석 높이까지 오른다
        shell.box(g(PIT - 2.2, 2.5 + 0.42 * k, 0.16 * (k + 1)), (3.4, 0.46, 0.32 * (k + 1)), yaw, "cwdark")
        shell.box(g(PIT - 2.2, 2.30 + 0.42 * k, 0.32 * (k + 1) + 0.01), (3.4, 0.06, 0.02), yaw, "cwaisle")
    for u in (PIT - 3.95, PIT - 0.45):                                 # 계단 손잡이
        shell.beam(g(u, 2.3, 1.2), g(u, 4.8, 2.9), 0.06, "cwrail")
        for q in (0.0, 0.5, 1.0):
            shell.beam(g(u, 2.3 + 2.5 * q, 0.1), g(u, 2.3 + 2.5 * q, 1.2 + 1.7 * q), 0.06, "cwrail")
    for z in (3.0, 3.35, 3.7):                                         # 콘크리트 턱 위의 회색 난간: 홈 쪽 좌석과의 경계
        shell.beam(g(0.15, 0.4, z), g(0.15, 9.0, z + 1.2), 0.06, "cwrail")
    for k in range(6):
        o = 0.4 + 1.72 * k
        shell.beam(g(0.15, o, 2.0), g(0.15, o, 3.7 + 1.2 * (o - 0.4) / 8.6), 0.06, "cwrail")
    for u in (1.2, 3.0, 4.8):                                          # 사진석의 남색 틀
        shell.beam(g(u, 0.1, 0), g(u, 0.1, 2.1), 0.14, "cwnavy")
    shell.beam(g(1.2, 0.1, 2.1), g(4.8, 0.1, 2.1), 0.14, "cwnavy")
    for o, h in ((4.3, 0.50), (2.9, 0.34)):
        shell.box(g(m, o, h), (n - PIT - 2, 0.46, 0.10), yaw, "cwblue")
        shell.box(g(m, o + 0.25, h + 0.35), (n - PIT - 2, 0.07, 0.42), yaw, "cwblue")
    reads = lambda a, b, o: [g(u, o, 0)[:2] for u in ((b, a) if side > 0 else (a, b))]   # 그라운드에서 읽는 왼쪽 → 오른쪽
    rows_of("dugfascia", reads(PIT + 0.05, n - 0.05, 2.105), 2.07, 2.65)
    rows_of("dugwall", reads(PIT + 0.3, n - 0.35, 4.97), 1.02, 2.22)
    for a, b in ((PIT + 0.3, PIT + 6.2), (PIT + 7.4, n - 7.0), (n - 5.8, n - 0.4)):   # [2026년 사진] 앞쪽 세 토막: 낮은 쿠션, 그 위로 트인 칸, 어깨 높이의 띠. 사이가 나가는 문
        shell.box(g((a + b) / 2, 0.14, 0.31), (b - a, 0.22, 0.62), yaw, "cwpad")
        shell.box(g((a + b) / 2, 0.14, 1.52), (b - a, 0.16, 0.44), yaw, "cwnavy")
        for q in range(5):
            u = a + 0.07 + (b - a - 0.14) * q / 4
            shell.beam(g(u, 0.14, 0.6), g(u, 0.14, 1.32), 0.13, "cwnavy")
        rows_of("dugpad", reads(a + 0.02, b - 0.02, 0.01), 0.07, 0.57)
        rows_of("dugrail", reads(a + 0.02, b - 0.02, 0.04), 1.32, 1.72)
        shell.box(g((a + b) / 2, 1.1, 0.48), (b - a - 0.6, 0.42, 0.10), yaw, "cwbronze")   # 앞줄의 긴 의자
        shell.box(g((a + b) / 2, 1.1, 0.24), (b - a - 0.8, 0.10, 0.44), yaw, "cwdark")
    for k in range(8):
        shell.box(g(PIT + 1.5 + (n - PIT - 3) * k / 7, 3.4, 2.21), (1.2, 0.16, 0.05), yaw, "lamp")
    for k in range(0 if art else 9):                                   # 뒷벽의 장비 칸. 그림이 있으면 바둑판 로고 벽
        shell.box(g(PIT + 1.2 + (n - PIT - 2.4) * k / 8, 4.92, 1.55), (1.5, 0.16, 1.1), yaw, "cwbronze" if k % 3 else "cwblue")
    for u in (PIT + 6.8, n - 6.4):                                     # 나가는 문의 계단 두 단
        for q in (0, 1):
            shell.box(g(u, 0.35 + 0.35 * q, 0.12 - 0.04 * q), (1.1, 0.35, 0.24 - 0.08 * q), yaw, "cwaisle")
    for u in (PIT + 0.1, PIT + 6.8, n - 6.4, n - 0.4):
        shell.beam(g(u, 2.25, 0), g(u, 2.25, 2.3), 0.13, "cwnavy")
    for k in range(12):                                                # 헬멧과 배트 통
        shell.box(g(PIT + 2.0 + k * 0.35, 4.75, 1.45), (0.26, 0.22, 0.24), yaw, "cwnavy")
    rail(shell, B, *((lambda a: (min(a), max(a)))([B.inv(*DUGS[0 if side > 0 else 1][i])[0] for i in (2, 3)])), lambda s, side=side: B.inv(*DUGS[0 if side > 0 else 1][2])[1] + 0.4, 2.5, 0.9)
# 보호 그물: 홈 뒤는 높고, 양옆은 낮다
NET = [(-15.0, 0.0), (-14.8, 5.5), (-13.3, 9.8), (-7.6, 17.0), (11.0, 36.6), (14.6, 37.8), (35.5, 45.1)]
for p, q in zip(mirror(NET), mirror(NET)[1:]):
    h0, h1 = [11.0 if x < -5 else 11.0 - 4.0 * (x + 5) / 41 for x in (p[0], q[0])]
    both(shell, [(*p, 1.1), (*q, 1.1), (*q, h1), (*p, h0)], "cwnet")   # [26차 채점] 막은 투명하고 가는 격자선만 (M_KbuNet)
    shell.beam((*p, h0), (*q, h1), 0.02, "cwroom")
    # [16차 채점] 가는 격자 막대는 화면에서 계단처럼 끊겨 보여 뺐다. 반투명 그물면과 위 테두리만 둔다
for x, y in [(11.0, 36.6), (35.5, 45.1)]:
    for side in (1, -1):
        shell.beam((x, y * side, 0), (x, y * side, 12.0 if x < 20 else 8.0), 0.09, "cwroom")
for side in (1, -1):                                                   # [전경] 그물을 위에서 잡아 주는 가는 케이블: 지붕 앞 끝에서 그물 기둥 꼭대기로
    for (x0, y0), (x1, y1, z1) in (((-37.4, 19.8), (11.0, 36.6, 12.0)), ((-32.7, 26.9), (35.5, 45.1, 8.0)), ((-40.8, 12.1), (-7.6, 17.0, 11.0))):
        shell.beam((x0, y0 * side, 31.0), (x1, y1 * side, z1), 0.012, "cwdark")

# --- 외야 담장과 관중석 [위 사진] ---
def fence(p, q, h, color, top=None, thick=0.3):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * thick, -dx / n * thick
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top or color)


PEN0, PEN1 = 64.0, C.hi - 0.3                                          # 불펜: 폴대 옆 27m
SILL, WIN0, WIN1 = 1.85, 64.4, 87.5                                     # [2026년 사진] 불펜 앞 담장: 아래 1.85 m 만 막히고 위는 안이 보이는 창
for p, q in zip(outfield, outfield[1:]):
    near = [abs(C.inv(*e)[0]) for e in (p, q)]
    if min(near) > WIN0 and max(near) < WIN1:
        fence(p, q, SILL, "cwpad", "cwnavy")
    elif max(near) < 24.2:                                             # 가운데: 2.65 m 쿠션 위로 그물이 트이고 노란 줄만 3.3 m 에 있다
        fence(p, q, 2.65, "cwpad", "cwnavy")
        both(shell, [(*p, 2.65), (*q, 2.65), (*q, WALL_H), (*p, WALL_H)], "net")
        shell.beam((*p, 2.6), (*p, WALL_H), 0.05, "cwrail")
    else:
        fence(p, q, WALL_H, "cwpad", "cwnavy")
for side in (1, -1):
    u, v = sorted((WIN0 * side, WIN1 * side))
    m = [abs(C.inv(*e)[0]) for e in outfield if C.inv(*e)[0] * side > 0]
    a_, b_ = min(k for k in m if k > WIN0), max(k for k in m if k < WIN1)
    for k in range(13):                                                # 창 사이의 기둥
        s = side * (a_ + (b_ - a_) * k / 12)
        shell.box(C.at(s, 0.12, (SILL + WALL_H) / 2), (0.20, 0.16, WALL_H - SILL), C.yaw(s), "cwnavy")
    slab(shell, C, *sorted((a_ * side, b_ * side)), 0.02, 0.24, WALL_H - 0.24, WALL_H - 0.02, "cwnavy", 1.0)
    for s in (24.95 + 0.35, 63.5 + 0.35):                              # 띠 전광판 양 끝의 물 빠진 기둥
        slab(shell, C, *sorted(((s - 0.35) * side, (s + 0.35) * side)), -0.09, 0.0, 0.0, WALL_H - 0.02, "cweye", 1.0)
slab(shell, C, C.lo + 0.1, C.hi - 0.1, -0.03, 0.30, WALL_H - 0.02, WALL_H + 0.06, "stripe", 1.0)   # [2026년 사진] 담장 맨 위의 노란 줄
PD = 8.0                                                              # 불펜 깊이 [위 사진: 7.6~8m]
LED0, LED1, LEDZ0, LEDZ1 = 25.65, 63.5, 1.76, 3.10                      # [2026년 사진] 띠 전광판은 3.3 m 담장 안의 위쪽 1.3 m. 가운데 모서리와 불펜 앞에는 없다
for side in (1, -1):
    s0, s1 = sorted((LED0 * side, LED1 * side))                        # 그라운드에서 볼 때 왼쪽(3루)부터
    k0, k1 = sorted((10.0 * side, 24.0 * side))
    who = "r" if side > 0 else "l"
    slab(shell, C, s0, s1, -0.05, 0.0, LEDZ0 - 0.03, LEDZ1 + 0.03, "cwboard", 1.0)
    if art:
        path = along(C, s0 + 0.04, s1 - 0.04, -0.07)
        for i in range(3):
            art.wall(shell, "led", piece(path, length(path) * i / 3, length(path) * (i + 1) / 3), LEDZ0, LEDZ1, True)
        art.wall(shell, "of" + who, along(C, s0, s1, -0.03), 0.0, LEDZ0 - 0.03)       # 고정 광고 여섯
        art.wall(shell, "tv" + who, along(C, k0, k1, -0.04), 0.0, 2.62)      # 가운데 모서리
        art.wall(shell, "pen" + who, along(C, *sorted((WIN0 * side, WIN1 * side)), -0.03), 0.0, SILL)   # 불펜 앞 긴 글
        art.panel(shell, "n101", C.at(90.25 * side, -0.05, 2.92), C.yaw(90.25 * side) + math.pi, 0.36)
    else:
        for k, s in enumerate((29.0, 38.5, 48.0, 57.5)):
            a = C.yaw(s * side)
            shell.text(("CHANGWON NC PARK", "창원NC파크")[(k + (side > 0)) % 2], C.at(s * side, -0.08, 2.43), a + math.pi, 0.70, "cwsign")
            shell.text(("CHANGWON NC PARK", "창원NC파크")[(k + (side < 0)) % 2], C.at(s * side, -0.04, 0.95), a + math.pi, 0.90, "cwsign")
        for s in (70.0, 81.0):
            shell.text("CHANGWON NC PARK", C.at(s * side, -0.04, 0.95), C.yaw(s * side) + math.pi, 0.95, "cwsign")
        for s, t in ((18.0, "123"), (90.0, "101")):
            shell.text(t, C.at(s * side, -0.05, 2.35 if s < 20 else 2.75), C.yaw(s * side) + math.pi, 0.45, "cwsign")
for side in (-1, 1):                                                  # [전경] 노란 폴대, 높이 약 28m
    x, y = fence_at(45 * side, 0.15)
    shell.beam((x, y, 0), (x, y, 28.0), 0.40, "yellow")
    ux, uy = -0.42, -0.42 * side                                       # [2026년 사진] 옆 날개는 맨 위 6 m 에만 세 칸
    both(shell, [(x, y, 22.0), (x + ux, y + uy, 22.0), (x + ux, y + uy, 28.0), (x, y, 28.0)], "net")
    for k in range(4):
        shell.beam((x, y, 22.03 + 1.98 * k), (x + ux, y + uy, 22.03 + 1.98 * k), 0.09, "yellow")
    shell.beam((x + ux, y + uy, 22.0), (x + ux, y + uy, 28.0), 0.09, "yellow")
    a = math.atan2(-y, -x) + 0.0
    for q in range(12):                                                # 16~22 m 의 붉은 띠: 폴을 감싼 원통. 글자는 홈 쪽 면에
        t0, t1 = a + math.tau * q / 12, a + math.tau * (q + 1) / 12
        e = lambda t, z: (x + 0.32 * math.cos(t), y + 0.32 * math.sin(t), z)
        shell.quad(e(t0, 16.0), e(t1, 16.0), e(t1, 21.0), e(t0, 21.0), "cwpole")
        shell.quad(e(t0, 21.0), e(t1, 21.0), e(t1, 22.0), e(t0, 22.0), "cwsign")
    art.panel(shell, "pole", (x + 0.345 * math.cos(a), y + 0.345 * math.sin(a), 19.0), a, 6.0)

# 우측 외야 고정석: 130~135구역 15줄
P3, R3 = 0.90, 0.205
spot3 = lambda k: (1.05 + P3 * k, WALL_H + 0.15 + R3 * k)
out_edges = [EYE + 0.3, 19.5, 31.0, 40.5, 50.0, 59.0, PEN0 - 0.4]                 # [위 사진] 계단 자리를 하나씩 잼: 블록 폭이 9.5~11.5 m로 서로 다르다
tier(C, "우측 외야", out_edges, 15, spot3, lambda s, k: True, lambda s, k: 0, P3, aisle=1.3)
strip(shell, C, EYE, PEN0, (0.3, WALL_H + 0.15), (1.05, WALL_H + 0.15), "cwstep")
OUT_R = 1.05 + P3 * 15
strip(shell, C, EYE, PEN0, (OUT_R, spot3(14)[1]), (OUT_R, ZC), "cwstep")
strip(shell, C, EYE, PEN0, (OUT_R, ZC), (OUT_R + 3.0, ZC), "cwfloor")
rail(shell, C, EYE + 0.3, PEN0, OUT_R + 0.25, ZC, 1.05)
for k in range(11):                                                   # 뒤쪽 통로의 작은 탁자 [위 사진: 한 줄]
    s = EYE + 5 + 4.6 * k
    for o in (1.9,):
        a = C.yaw(s)
        shell.box(C.at(s, OUT_R + o, ZC + 0.74), (0.8, 1.6, 0.07), a, "cwtable")
        shell.box(C.at(s, OUT_R + o, ZC + 0.37), (0.18, 0.18, 0.74), a, "cwdark")
        for e in (-0.95, 0.95):
            shell.box(C.at(s, OUT_R + o + e * 0.8, ZC + 0.44), (0.30, 1.5, 0.06), a, "cwtable")
            shell.box(C.at(s, OUT_R + o + e * 0.8, ZC + 0.22), (0.08, 1.1, 0.42), a, "cwdark")

# 좌측 외야 잔디석: 129구역, 흰 턱으로 나뉜 여섯 단
STEPS, DEEP = 6, 2.65
for k in range(STEPS):
    o, z = 0.9 + DEEP * k, WALL_H + 0.10 + 0.53 * k
    strip(shell, C, -PEN0, -EYE, (o + 0.22, z), (o + DEEP, z), "cwterrace", 2.0)
    slab(shell, C, -PEN0, -EYE, o, o + 0.34, z - 0.55, z + 0.08, "cwcurb", 2.0)
strip(shell, C, -PEN0, -EYE, (0.3, WALL_H + 0.1), (0.9, WALL_H + 0.1), "cwcurb")
for side, c in ((-1, "cwterrace"), (1, "cwconc")):                     # 가운데 낮은 담장 위로 보이는 첫 단의 앞면
    slab(shell, C, *sorted((EYE * side, 25.5 * side)), 0.55, 0.60, 2.0, WALL_H + 0.09, c)
OUT_L = 0.9 + DEEP * STEPS
slab(shell, C, -PEN0, -EYE, OUT_L, OUT_L + 0.5, ZC - 0.8, ZC + 0.06, "cwcurb")
strip(shell, C, -PEN0, -EYE, (OUT_L + 0.5, ZC), (OUT_L + 3.0, ZC), "cwfloor")
for s in (-PEN0 + 0.8, -EYE - 0.9):                       # 잔디석을 오르는 계단: 양 끝에만 [위 사진]
    for k in range(STEPS * 3):
        o, z = 0.9 + DEEP * k / 3, WALL_H + 0.10 + 0.53 * k / 3
        shell.box(C.at(s, o + DEEP / 6, z - 0.1), (DEEP / 3, 1.5, 0.45), C.yaw(s), "cwaisle")
    if s != -37.0:
        e = -0.8 if s < -40 else 0.8
        shell.beam(C.at(s + e, 1.0, WALL_H + 1.0), C.at(s + e, OUT_L, ZC + 0.95), 0.045, "cwrail")
        for k in range(7):
            o = 1.0 + (OUT_L - 1.0) * k / 6
            z = WALL_H + 0.1 + (ZC - WALL_H - 0.1) * k / 6
            shell.beam(C.at(s + e, o, z), C.at(s + e, o, z + 0.92), 0.045, "cwrail")

# 불펜 [2019년 사진: 남색 벽으로 두른 인조잔디, 폴대 쪽 끝의 흙 마운드]
for side in (1, -1):
    u, v = sorted((PEN0 * side, PEN1 * side))
    mu = (u + v) / 2
    a = C.yaw(mu)
    back_z = spot3(8)[1] if side > 0 else ZC                             # 1루 쪽은 불펜 뒤로 외야석이 그대로 이어진다 [위 사진]
    strip(shell, C, u, v, (0.3, 0.05), (PD, 0.05), "cwturf", 9)
    strip(shell, C, u, v, (PD, 0.0), (PD, back_z), "cwpad", 9)
    for e in (PEN0 * side, PEN1 * side):
        both(shell, [C.at(e, 0.3, 0), C.at(e, PD, 0), C.at(e, PD, back_z + 0.9), C.at(e, 0.3, WALL_H + 0.9)], "cwpad")
    if side < 0:
        slab(shell, C, u, v, PD, PD + 3.0, ZC - 0.5, ZC, "cwfloor")
        rail(shell, C, u, v, PD + 0.2, ZC, 1.05)
    strip(shell, C, *sorted(((PEN1 - 9.5) * side, PEN1 * side)), (0.3, 0.07), (PD, 0.07), "cwpenblue", 9)
    for e in (2.6, 5.4):                                              # 투수판과 홈: 인조잔디 위에 흰 판만
        near, far = (PEN1 - 3.0) * side, (PEN1 - 3.0 - 18.44) * side
        shell.box(C.at(near, e, 0.11), (0.61, 0.15, 0.03), a, "cwsign")
        shell.box(C.at(far, e, 0.08), (0.43, 0.43, 0.03), a, "cwsign")
    shell.box(C.at(mu, PD - 0.8, 0.45), (0.45, 9.0, 0.08), a, "cwblue")
    for s0, s1, z0, z1, c, body, ink, mark in ((-88.0, -76.15, 2.75, 5.45, "cwyellowb", "FAMILY DAY", "cwnavy", "sg1"), (-76.1, -64.25, 2.75, 5.45, "cwnavy", "창원NC파크", "cwsign", "sg2")) if side < 0 else ((64.8, 87.5, 2.95, 5.15, "cwnavy", "CHANGWON NC PARK", "cwsign", "sg3"),):   # [2026년 사진] 불펜 뒤 벽에 걸린 간판
        slab(shell, C, s0, s1, PD - 0.16, PD - 0.04, z0, z1, c, 2.0)
        if not art.wall(shell, mark, along(C, s0, s1, PD - 0.18, 2.0), z0, z1):
            shell.text(body, C.at((s0 + s1) / 2, PD - 0.20, (z0 + z1) / 2), C.yaw((s0 + s1) / 2) + math.pi, 1.2, ink)
    if side > 0:                                                       # 외야석 뒤쪽 일곱 줄이 불펜 뒤까지 [위 사진]
        tier(C, "불펜 뒤", [u + 0.4, mu, v - 0.6], 7, lambda k: spot3(k + 8), lambda s, k: True, lambda s, k: 0, P3, aisle=1.3)
        strip(shell, C, u + 0.4, v - 0.6, (OUT_R, spot3(14)[1]), (OUT_R, ZC), "cwstep")
        strip(shell, C, u + 0.4, v - 0.6, (OUT_R, ZC), (OUT_R + 3.0, ZC), "cwfloor")
        rail(shell, C, u + 0.4, v - 0.6, OUT_R + 0.25, ZC, 1.05)
        both(shell, [C.at(v - 0.6, PD, back_z), C.at(v - 0.6, OUT_R, back_z), C.at(v - 0.6, OUT_R, ZC + 0.9), C.at(v - 0.6, PD, back_z + 0.9)], "cwstep")
    else:                                                              # 3루 쪽: 불펜 뒤의 짧은 좌석 [128구역]
        rows = 4
        tier(C, "불펜 뒤", [u + 0.5, mu, v - 0.5], rows, lambda k: (PD + 3.4 + 0.9 * k, ZC + 0.35 * (k + 1)), lambda s, k: True, lambda s, k: 0, 0.9)
        for e in (u + 0.5, v - 0.5):
            both(shell, [C.at(e, PD + 3.4, ZC), C.at(e, PD + 3.4 + 0.9 * rows, ZC), C.at(e, PD + 3.4 + 0.9 * rows, ZC + 0.35 * rows), C.at(e, PD + 3.4, ZC + 0.35)], "cwstep")
        strip(shell, C, u + 0.5, v - 0.5, (PD + 3.4 + 0.9 * rows, ZC + 0.35 * rows), (PD + 3.4 + 0.9 * rows, ZC), "cwstep")

# 백스크린 [위 사진, 전경]: 남색 비탈 두 면 사이로 어두운 통로
X0 = lerp(FENCE, 0) + 0.3
EX1, EZ1 = 143.5, 8.6
for side in (-1, 1):
    y0, y1 = sorted((2.5 * side, EYE * side))
    q = [(X0, y0, WALL_H + 0.25), (EX1, y0, EZ1), (EX1, y1, EZ1), (X0, y1, WALL_H + 0.25)]
    both(shell, q, "cwfade")                                           # 매끈한 비탈 두 면 [전경]
    for y in (y0, y1):
        both(shell, [(X0, y, 0), (EX1, y, 0), (EX1, y, EZ1), (X0, y, WALL_H + 0.25)], "cwnavy")
    for y in [y0 + (y1 - y0) * k / 12 for k in range(1, 12)]:          # [2026년 사진] 촘촘한 세로 이음매
        shell.beam((X0, y, WALL_H + 0.25), (EX1, y, EZ1), 0.05, "cweye")
shell.box(((X0 + EX1) / 2, 0, 0.6), (EX1 - X0, 5.0, 1.2), 0, "cwdark")
shell.box((EX1 - 0.4, 0, 2.3), (0.4, 5.0, 4.6), 0, "cwdark")              # [전경] 어두운 문은 아래쪽만, 그 위는 파란 벽
shell.box((EX1 - 0.4, 0, SUNK + 0.3), (0.4, 5.0, 4.0), 0, "cwfade")
shell.box((EX1 + 1.2, 0, 5.6), (2.0, 31.6, 11.2), 0, "cwfade")          # [2026년 사진] 물 빠진 회청색 벽
for y0, y1 in ((-14.9, -10.0), (-9.2, -4.25)):                          # 왼쪽의 검은 창 둘
    shell.box((EX1 + 0.19, (y0 + y1) / 2, 10.33), (0.08, y1 - y0, 1.15), 0, "cwdark")
shell.box((EX1 + 0.17, 13.75, 10.45), (0.10, 2.5, 1.05), 0, "cwboard")  # 오른쪽의 주황 숫자 시계
shell.text("6:30", (EX1 + 0.10, 13.75, 10.45), math.pi, 0.95, "cworange")
for y in (-15.6, -9.6, -3.9, 3.9, 9.4, 15.6):                           # 벽의 세로 띠
    shell.box((EX1 + 0.17, y, 8.6), (0.08, 0.22, 5.2), 0, "cwfade")

# 전광판 [자료: 화면 33.1 x 18m, 전경: 화면 14.6~32.6m]
BX, SW, SH, SZ = 146.0, 33.1, 18.0, 14.6
shell.box((BX + 1.6, 0, 23.55), (3.0, 34.7, 19.1), 0, "cwframed")        # [2026년 사진] 검은 테: 옆 0.8 m, 위아래 0.5 m
shell.box((BX + 0.06, 0, SZ + SH / 2), (0.06, SW, SH), 0, "cwboard")
art.panel(shell, "maker", (BX + 0.05, 15.2, 14.29), math.pi, 0.42)
for side in (-1, 1):                                                  # 화면 아래 글자 판 두 장, 사이 7 m 는 비어 있다 [2026년 사진]
    shell.box((BX + 0.10, side * 9.65, 12.48), (0.24, 12.05, 2.45), 0, "cwnavy")
    if not art.panel(shell, "bd1" if side < 0 else "bd2", (BX - 0.04, side * 9.65, 12.48), math.pi, 2.40, 12.0):
        shell.text("CHANGWON" if side < 0 else "NC PARK", (BX - 0.05, side * 9.65, 12.48), math.pi, 1.5, "cwsign")
    shell.beam((BX + 1.2, side * 9.65, 11.0), (BX + 1.2, side * 9.65, 14.1), 0.8, "cwfade")
shell.box((BX + 0.10, 0, 11.9), (0.24, 7.2, 1.5), 0, "cwfade")
TOPZ = 33.1
SZ0 = 36.6                                                             # [2026년 사진] 전광판 위 글자판: 가는 은색 기둥 위에 떠 있다
arch = lambda y: 39.05 + 1.15 * (max(0.0, abs(y) - 2.6) / 8.45) ** 1.6   # 글자판의 윗선: 바깥쪽 끝이 위로 휜 활 모양


def sign_text(body, y, z, size, width, color, x=BX + 0.30):
    """글자를 가로 width(m)에 맞게 좁혀 쓴다. 사진의 글자는 좁고 굵다"""
    n = len(shell.v)
    shell.text(body, (x, y, z), math.pi, size, color)
    ys = [v[1] for v in shell.v[n:]]
    k = width / max(1e-3, max(ys) - min(ys))
    shell.v[n:] = [(v[0], y + (v[1] - y) * k, v[2]) for v in shell.v[n:]]


for u, v in ((-12.5, 12.5),):                                          # 남색 사다리꼴 덮개
    f, b = [[(x, u, TOPZ), (x, v, TOPZ), (x, v - 0.85, TOPZ + 0.85), (x, u + 0.85, TOPZ + 0.85)] for x in (BX + 0.3, BX + 2.8)]
    both(shell, f, "cwnavy")
    both(shell, b, "cwnavy")
    for i in range(1, 4):
        both(shell, [f[i], f[(i + 1) % 4], b[(i + 1) % 4], b[i]], "cwnavy")
for y0, y1, body, mark in ((-11.05, -2.6, "CHANGWON", "top1"), (2.6, 11.05, "PARK", "top2")):
    N = 12
    ys = [y0 + (y1 - y0) * i / N for i in range(N + 1)]
    f, b = BX + 0.60, BX + 1.10
    for i, (u, v) in enumerate(zip(ys, ys[1:])):                       # 활 모양 판
        shell.quad((f, u, SZ0), (f, u, arch(u)), (f, v, arch(v)), (f, v, SZ0), "cwnavy")
        shell.quad((b, v, SZ0), (b, v, arch(v)), (b, u, arch(u)), (b, u, SZ0), "cwnavy")
        shell.quad((f, u, arch(u)), (b, u, arch(u)), (b, v, arch(v)), (f, v, arch(v)), "cwnavy")
        shell.quad((f, v, SZ0), (b, v, SZ0), (b, u, SZ0), (f, u, SZ0), "cwnavy")
        if mark in art.tiles:
            art._draw(shell, mark, [(f - 0.03, u, SZ0), (f - 0.03, u, arch(u)), (f - 0.03, v, arch(v)), (f - 0.03, v, SZ0)], False, i / N, (i + 1) / N)
    for y in (y0, y1):
        both(shell, [(f, y, SZ0), (b, y, SZ0), (b, y, arch(y)), (f, y, arch(y))], "cwnavy")
    if mark not in art.tiles:                                          # 그림이 없으면 글자를 활 모양에 맞춰 늘인다
        k = len(shell.v)
        sign_text(body, (y0 + y1) / 2, 0.0, 2.6, (y1 - y0) - 0.8, "cwsign", f - 0.05)
        zs = [p[2] for p in shell.v[k:]]
        lo, hi = min(zs), max(zs)
        shell.v[k:] = [(p[0], p[1], SZ0 + 0.35 + (p[2] - lo) / (hi - lo) * (arch(p[1]) - SZ0 - 0.7)) for p in shell.v[k:]]
    for k in range(5):                                                 # 받침 기둥 다섯
        y = y0 + 0.3 + (y1 - y0 - 0.6) * k / 4
        shell.beam((BX + 0.9, y, TOPZ + 0.8), (BX + 0.9, y, SZ0), 0.15, "steel")
for grow_, x, c in ((1.0, 0.72, "cwsign"), (0.87, 0.66, "cwfade"), (0.80, 0.60, "cwsign")):   # 가운데의 흰 테를 두른 홈플레이트
    pent = [(y * grow_, 37.35 + (z - 37.35) * grow_) for y, z in ((-2.33, 39.35), (2.33, 39.35), (2.33, 36.70), (0.0, 34.30), (-2.33, 36.70))]
    for q in ((0, 1, 2, 4), (4, 2, 3, 3)):
        both(shell, [(BX + x, *pent[i]) for i in q], c)
    if x == 0.72:
        for a, b in zip(pent, pent[1:] + pent[:1]):
            both(shell, [(BX + x, *a), (BX + x, *b), (BX + x + 0.4, *b), (BX + x + 0.4, *a)], c)
if not art.panel(shell, "ncnavy", (BX + 0.56, 0.0, 37.95), math.pi, 1.95, 3.45):
    sign_text("nc", 0.0, 38.05, 3.2, 3.3, "cwnavy", BX + 0.56)
shell.beam((BX + 0.9, 0, TOPZ + 0.8), (BX + 0.9, 0, 34.5), 0.24, "cwsign")
for y in (-13.6, -6.9, 6.9, 13.6):                                     # 가는 피뢰침
    shell.beam((BX + 2.0, y, TOPZ), (BX + 2.0, y, 36.6 if abs(y) > 10 else 42.0), 0.05, "steel")
for y in (-15.0, -5.0, 5.0, 15.0):                                     # 뒤 기둥
    shell.beam((BX + 2.6, y, 0), (BX + 2.6, y, 33.5), 0.8, "cwtruss")
    shell.beam((BX + 6.5, y, ZC), (BX + 3.0, y, 26.0), 0.45, "cwtruss")
shell.box((BX + 3.3, 0, 23.0), (0.3, 34.0, 20.0), 0, "cwnavy")          # 광장에서 보이는 뒷면
if art.panel(shell, "emblem", (BX + 3.5, 0, 23.0), 0.0, 10.0):          # [2026년 사진] 뒷면: 영문 한 줄과 둥근 구단 마크
    art.panel(shell, "homeof", (BX + 3.5, 0, 29.6), 0.0, 1.15)
else:
    shell.text("CHANGWON NC PARK", (BX + 3.6, 0, 24.0), 0.0, 3.0, "cwsign")

# 조명탑 두 기 [전경: 기둥 사이 4.5m, 등판 11.4 x 7m, 꼭대기 42m]
for s, o in ((-35.0, 19.5), (41.0, 19.0)):                             # [2026년 홈 뒤 사진에 카메라를 맞춰 다시 잼]
    x, y, _ = C.at(s, o)
    a = math.atan2(-y, 30 - x)
    g = lambda f, w, z: (x + math.cos(a) * f - math.sin(a) * w, y + math.sin(a) * f + math.cos(a) * w, z)
    shell.box(g(0, 0, ZC + 0.6), (3.2, 8.0, 1.2), a, "cwconc")
    t = a - math.radians(22) * (1 if s < 0 else -1)                    # [2026년 사진] 조명탑 밑 상자 간판: 양쪽 모두, 바깥으로 조금 돌아 있어 안쪽 옆면도 보인다
    size, z0, z1 = ((4.6, 9.4), 4.8, 10.3) if s < 0 else ((4.6, 8.4), 5.6, 10.5)
    bx, by, _ = g(4.6 if s < 0 else 1.5, 0, 0)
    shell.box((bx, by, (z0 + z1) / 2), (*size, z1 - z0), t, "cwpurple" if s < 0 or not art else "cwframe")
    who = "box1" if s < 0 else "box2"
    if not art.panel(shell, who, (bx + math.cos(t) * (size[0] / 2 + 0.03), by + math.sin(t) * (size[0] / 2 + 0.03), (z0 + z1) / 2), t, z1 - z0, size[1]):
        shell.text("창원NC파크", (bx + math.cos(t) * (size[0] / 2 + 0.05), by + math.sin(t) * (size[0] / 2 + 0.05), (z0 + z1) / 2), t, 1.3, "cwsign")
    for q in (t + math.pi / 2, t - math.pi / 2):
        art.panel(shell, who + "s", (bx + math.cos(q) * (size[1] / 2 + 0.03), by + math.sin(q) * (size[1] / 2 + 0.03), (z0 + z1) / 2), q, z1 - z0, size[0])
    for w in (-2.8, 2.8):
        for i in range(12):
            t0, t1 = math.tau * i / 12, math.tau * (i + 1) / 12
            e = lambda t, z, r: g(r * math.cos(t), w + r * math.sin(t), z)
            shell.quad(e(t0, ZC, 0.60), e(t1, ZC, 0.60), e(t1, 41.0, 0.42), e(t0, 41.0, 0.42), "cwsign")
    for z in (14.0, 20.0, 26.0, 32.0):
        shell.beam(g(0, -2.8, z), g(0, 2.8, z), 0.22, "cwsign")
    shell.box(g(0.50, 0, 38.55), (0.12, 13.3, 7.7), a, "cwdark")       # [41차 채점] 검은 바탕에 등기구가 하나하나 보이게 [34·35차 채점] 뒤판은 회색: 검은 격자가 두드러지지 않게
    for j in range(7):
        z = 35.4 + 1.05 * j
        shell.beam(g(0.55, -6.4, z - 0.5), g(0.55, 6.4, z - 0.5), 0.12, "cwtruss")
        for i in range(11):
            w = -5.85 + 1.17 * i
            shell.box(g(0.75, w, z), (0.40, 0.84, 0.80), a, "cwlampf")      # [35차 채점: 옅은 중간 회색] [21차 채점] 등기구 하나하나: 회색 틀, 사이의 어두운 틈
            shell.box(g(0.97, w, z - 0.02), (0.05, 0.60, 0.58), a, "lamp")    # [41차 채점] 등 사이 틈을 조금 넓혀 명암이 갈리게
    for w in (-6.4, -2.8, 2.8, 6.4):
        shell.beam(g(0.5, w, 34.6), g(0.5, w, 42.4), 0.16, "cwtruss")
    for z in (34.6, 38.5, 42.4):
        shell.beam(g(0.1, -6.4, z), g(0.1, 6.4, z), 0.10, "cwtruss")
        rail_z = z
    shell.beam(g(0, 0, 42.4), g(0, 0, 46.5), 0.08, "cwtruss")

# 3루 끝의 유리 건물과 보조 전광판 [2019년 사진]
MALL = [(31.0, -78.6), (51.5, -78.6), (55.5, -85.0), (55.5, -104.0), (27.0, -104.0), (27.0, -82.0)]
walls(shell, MALL, 10.6, 25.0, "cwglass")                              # [19차 채점] 가운데층도 위층과 같은 어두운 유리
INSET = [(41.5 + (x - 41.5) * 0.90, -91.0 + (y + 91.0) * 0.90) for x, y in MALL]   # [2019년 사진] 맨 아래층은 기둥 뒤로 들어간 어두운 안쪽
walls(shell, INSET, ZC - 1, 10.6, "cwdark")
for a, b, d, e in zip(MALL, MALL[1:] + MALL[:1], INSET, INSET[1:] + INSET[:1]):
    both(shell, [(*a, 10.6), (*b, 10.6), (*e, 10.6), (*d, 10.6)], "cwsoffit")
grow = lambda p, k: [(41.5 + (x - 41.5) * k, -91.0 + (y + 91.0) * k) for x, y in p]
for z, h, k, c in ((10.6, 0.9, 1.045, "cwslab"), (15.4, 0.8, 1.03, "cwslab"), (22.4, 0.5, 1.03, "cwslab"), (25.0, 1.5, 1.11, "cwslab")):
    p = grow(MALL, k)
    walls(shell, p, z, z + h, c)
    flat_poly(shell, p, z + h, "cwroof" if z > 20 else c)
    for a, b, d, e in zip(p, p[1:] + p[:1], MALL, MALL[1:] + MALL[:1]):
        both(shell, [(*a, z), (*b, z), (*e, z), (*d, z)], "cwsoffit")
for a, b in zip(MALL, MALL[1:] + MALL[:1]):                             # 유리의 세로 창살
    n = math.dist(a, b)
    for i in range(int(n / 1.6) + 1):
        x, y = a[0] + (b[0] - a[0]) * min(1, i * 1.6 / n), a[1] + (b[1] - a[1]) * min(1, i * 1.6 / n)
        shell.beam((x, y, 10.6), (x, y, 25.0), 0.13, "cwmull")
for a, b in zip(MALL, MALL[1:] + MALL[:1]):                             # 맨 아래층은 기둥만 두고 들어가 있다, 가운데층에는 불 켜진 식당 [2019년 사진]
    n, yaw = math.dist(a, b), math.atan2(b[1] - a[1], b[0] - a[0])
    ux, uy = (b[0] - a[0]) / n, (b[1] - a[1]) / n
    on = lambda u, o, z: (a[0] + ux * u + uy * o, a[1] + uy * u - ux * o, z)
    k_ = 1 if (on(n / 2, 1, 0)[0] - 41.5) ** 2 + (on(n / 2, 1, 0)[1] + 91) ** 2 > (on(n / 2, -1, 0)[0] - 41.5) ** 2 + (on(n / 2, -1, 0)[1] + 91) ** 2 else -1
    for i in range(int(n / 5) + 1):
        shell.beam(on(min(n, 5 * i), 0.55 * k_, ZC - 0.5), on(min(n, 5 * i), 0.55 * k_, 10.6), 0.7, "cwconc")
    for i in range(int(n / 2.2)):
        shell.box(on(1.1 + 2.2 * i, 0.2 * k_, 13.4), (0.12, 0.2, 2.7), yaw, "cwdark")
    for i in range(int(n / 1.6)):                                      # [31차 채점] 유리 너머 안쪽: 칸마다 밝기가 다른 방과 천장선
        for j, z in enumerate((17.6, 20.6, 23.6)):
            h_ = (i * 7 + j * 3 + int(n)) % 5
            if h_ < 3:
                shell.box(on(0.8 + 1.6 * i, 0.04 * k_, z), (1.35, 0.03, 2.2), yaw, ("cwroom", "cwroom", "cwwarm")[h_])   # [32차 채점] 검은 칸은 빼고 대비를 줄인다
        shell.box(on(0.8 + 1.6 * i, 0.05 * k_, 19.1), (1.45, 0.03, 0.18), yaw, "cwmull")
        shell.box(on(0.8 + 1.6 * i, 0.05 * k_, 22.1), (1.45, 0.03, 0.18), yaw, "cwmull")
tilt = math.radians(101)                                              # 화면은 홈 쪽으로 조금 돌아 있다
sx, sy, sz = 40.6, -76.4, 21.1                                         # [노을 사진] 화면은 가로로 길고 3층 높이쯤: 16.4 x 5 m
g = lambda f, w, z: (sx + math.cos(tilt) * f - math.sin(tilt) * w, sy + math.sin(tilt) * f + math.cos(tilt) * w, z)
for hw, hz, f, c in ((8.2, 2.55, 0.45, "cwframed"), (7.9, 2.25, 0.49, "cwled")):   # [2026년 사진] 그라운드에서 볼 때 오른쪽 끝이 밑으로 갈수록 비스듬히 잘려 있다
    q = [g(f, w, sz + z) for w, z in ((hw, -hz), (hw, hz), (-hw, hz), (-hw + 0.9, -hz))]
    shell.quad(*q, c)
    if c == "cwframed":
        r = [g(-0.45, w, sz + z) for w, z in ((hw, -hz), (hw, hz), (-hw, hz), (-hw + 0.9, -hz))]
        for i in range(4):
            both(shell, [q[i], q[(i + 1) % 4], r[(i + 1) % 4], r[i]], c)
        both(shell, r, c)
shell.text("CHANGWON NC PARK", g(0.53, 0, sz + 0.8), tilt, 1.4, "cwsign")
shell.text("GAME DAY", g(0.53, 0, sz - 1.2), tilt, 1.1, "cwsign")
for w in (-6, 0, 6):
    shell.beam(g(-0.4, w, sz), g(-2.2, w, sz), 0.3, "cwtruss")

for z, h, w, c, mark in ((15.6, 1.6, 10.4, "cwboard", "mall1"), (11.05, 1.85, 9.9, "cwbrown", "mall2")):   # [2026년 사진] 화면 아래 두 층의 가게 띠
    shell.box((46.2, -77.75, z), (w, 0.5, h), 0, c)
    art.panel(shell, mark, (46.2, -77.47, z), math.pi / 2, h - 0.04, w - 0.04)

# 1·3루 1층 맨 뒤의 간판 네 장씩 [2026년 사진]: 마지막 줄 뒤, 통로 난간 앞
for side, who, spans in ((1, "rb", ((147.2, 138.8), (137.5, 129.4), (128.0, 120.0), (118.6, 111.5))), (-1, "lb", ((112.0, 118.4), (119.6, 128.0), (129.2, 137.6), (138.8, 147.4)))):
    for k, (s0, s1) in enumerate(spans):
        lo, hi = sorted((s0 * side, s1 * side))
        low = ZC + 0.42                                                  # 마지막 줄 등받이 위
        top = low + (1.55 if side > 0 else 1.95)
        slab(shell, B, lo, hi, 0.03, 0.16, ZC - 0.25, top, "cwdark", 2.0)
        art.wall(shell, f"{who}{k + 1 if side < 0 else k % 2 + 1}", along(B, hi, lo, 0.01, 2.0), low, top - 0.03)

# 우익 폴 뒤 바깥의 큰 판 다섯 장 [2026년 사진 두 장에서 잰 자리]: 그라운드에서 볼 때 왼쪽이 외야
OUTER = lambda d: (-45.0 + 0.95 * (138.2 - d * 0.9981), 0.95 * (86.1 + d * 0.0616))   # 홈 뒤 사진의 시선을 따라 5% 당겨 뒤의 주차 건물(지적도 자리)과 겹치지 않게 한다
for k, (d0, d1, z0) in enumerate(((0.0, 7.3, 7.75), (7.6, 15.0, 7.75), (15.4, 22.7, 7.75), (23.2, 30.5, 7.75), (30.6, 33.3, 7.9), (33.4, 44.2, 7.9))):
    p, q = OUTER(d0), OUTER(d1)
    lath([(p[0], p[1] + 0.12), (q[0], q[1] + 0.12)], z0, 14.5, 0.16, "cwnavy" if k == 4 else "cwframe" if art else "cwnavy")
    if k != 4 and not art.wall(shell, f"big{k + 1 if k < 4 else 5}", [p, q], z0, 14.5):
        shell.text("창원NC파크", ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2 - 0.02, 11.2), -math.pi / 2, 1.4, "cwsign")
    for e in (p, q):
        shell.beam((e[0], e[1] + 0.35, ZC - 0.3), (e[0], e[1] + 0.35, 14.4), 0.22, "cwtruss")
        shell.beam((e[0], e[1] + 2.6, ZC - 0.3), (e[0], e[1] + 0.35, 11.5), 0.14, "cwtruss")

# --- 바깥벽 [항공 사진, 위 사진]: 둥근 벽이 아니라 각진 면이 이어진다. 막힌 콘크리트 면, 트인 복도 면, 세로 창이 난 탑이 번갈아 나온다 ---
FO, ZG = 15.0, SUNK                                                    # 외벽 밑단 = 바깥 땅 높이
TOP = Z5 + 0.75
strip(shell, B, UP0, UP1, (FO, Z5), (FO, ZG - 2), "cwconc", 2.0)
FACETS = [((21.5, 91.5), (6.0, 84.0), "strip", 0), ((6.0, 84.0), (0.2, 89.0), "wall", 2.8), ((0.2, 89.0), (-26.0, 73.5), "tower", 2.8), ((-26.0, 73.5), (-33.5, 54.0), "open", 0), ((-33.5, 54.0), (-50.5, 53.0), "wall", 3.2),
          ((-50.5, 53.0), (-62.5, 31.0), "tower", 3.2), ((-62.5, 31.0), (-66.0, -1.0), "open", 0), ((-66.0, -1.0), (-57.5, -31.0), "strip", 0), ((-57.5, -31.0), (-43.0, -52.0), "open", 0)]
OFFICE = [(50.0, -97.0), (39.0, -106.5), (6.0, -106.5), (-50.0, -76.0), (-45.5, -61.0), (-24.0, -66.0)]
FRONT = [FACETS[0][0]] + [q for _, q, _, _ in FACETS]


def facet(p, q, kind, extra):
    """벽 한 면. o 는 바깥쪽이 +"""
    n = math.dist(p, q)
    ux, uy = (q[0] - p[0]) / n, (q[1] - p[1]) / n
    ox, oy = (uy, -ux) if uy * p[0] - ux * p[1] > 0 else (-uy, ux)
    yaw, face, top = math.atan2(uy, ux), math.atan2(oy, ox), TOP + 0.9 + extra
    D = 0.0 if kind == "open" else 1.6 if kind == "tower" else 0.9   # [항공 사진] 막힌 벽은 트인 복도보다 앞으로 나와 있다
    on = lambda u, o, z: (p[0] + ux * u + ox * (o + D), p[1] + uy * u + oy * (o + D), z)
    if kind != "open":
        shell.box(on(n / 2, -0.4 - D / 2, (top + ZG - 2) / 2), (n, 0.8 + D, top - ZG + 2), yaw, "cwfacade")
        for z in (10.6, 14.9, 19.2, 23.5):                             # 거푸집 이음매
            shell.box(on(n / 2, 0.0, z), (n, 0.05, 0.07), yaw, "cwlouver")
        for k in range(1, int(n / 3.6)):
            shell.box(on(3.6 * k, 0.0, (top + ZG) / 2), (0.05, 0.05, top - ZG), yaw, "cwlouver")
    if kind != "open":                                                 # 앞으로 나온 판과 들어간 판, 밑단과 갓돌
        for a, b in (((0.0, 0.14), (0.32, 0.41), (0.59, 0.68), (0.88, 1.0)) if kind == "tower" else ((0.0, 0.16), (0.34, 0.52), (0.92, 1.0))):
            shell.box(on(n * (a + b) / 2, 0.15, (top + 11.4) / 2), (n * (b - a), 0.5, top - 11.4), yaw, "cwfacade")
        shell.box(on(n / 2, 0.25, top - 0.25), (n + 0.5, 1.1, 0.5), yaw, "cwslab")
        shell.box(on(n / 2, 0.45, 10.9), (n, 1.3, 0.35), yaw, "cwslab")
        shell.box(on(n / 2, 0.05, ZG + 0.6), (n, 0.3, 1.2), yaw, "cwlouver")
        w = min(10.0, n * 0.45)                                        # [항공 사진, 17차 채점] 아래층 출입구와 튀어나온 작은 지붕
        shell.box(on(n / 2, 1.4, ZG + 3.85), (w, 2.8, 0.28), yaw, "cwslab")   # 바깥 땅 높이가 ZG
        shell.box(on(n / 2, 1.4, ZG + 4.0), (w - 0.3, 2.5, 0.04), yaw, "cwroof")
        shell.box(on(n / 2, 0.28, ZG + 1.75), (w * 0.72, 0.16, 3.5), yaw, "cwdark")
        for e in (-1, 1):
            shell.beam(on(n / 2 + e * (w / 2 - 0.35), 2.55, ZG), on(n / 2 + e * (w / 2 - 0.35), 2.55, ZG + 3.7), 0.11, "cwrail")
    if kind in ("strip", "tower"):                                     # 세로로 길게 이은 좁은 창
        for k in range(2 if kind == "strip" else 3):
            u = n * ((0.62, 0.84)[k] if kind == "strip" else (0.22, 0.50, 0.78)[k])
            shell.box(on(u, 0.02, 16.6), (1.5, 0.12, 15.4), yaw, "cwdark")
            for j in range(9):
                shell.box(on(u, 0.08, 9.8 + 1.72 * j), (1.2, 0.10, 1.15), yaw, "cwglass")
                shell.box(on(u, 0.12, 9.0 + 1.72 * j), (1.5, 0.16, 0.32), yaw, "cwslab")
    if kind == "strip":                                                # 밑은 기둥만 두고 비운다
        shell.box(on(n * 0.28, 0.02, 8.6), (n * 0.42, 0.10, 4.4), yaw, "cwroom")
        for k in range(4):
            shell.box(on(n * (0.09 + 0.126 * k), 0.12, 8.6), (0.7, 0.5, 4.6), yaw, "cwconc")
    if kind == "open":                                                 # 트인 복도: 바닥판, 난간벽, 안쪽 벽, 기둥
        for z0_, z1_ in ((ZG, 10.6), (10.6, 14.6), (14.6, 18.6), (18.6, 22.4), (22.4, TOP)):   # [41차 채점] 한 장짜리 검은 벽에 둥근 얼룩이 져 층마다 나눈 회색 벽으로
            shell.box(on(n / 2, -7.0, (z0_ + z1_) / 2), (n, 0.4, z1_ - z0_), yaw, "cwroom")
        # [21차 채점] 안쪽 벽을 7 m 뒤로, 어둡게   # [항공 사진] 안쪽은 그늘져 깊고 어둡다
        for j, z in enumerate((10.6, 14.6, 18.6, 22.4)):
            shell.box(on(n / 2, -3.5, z), (n, 7.0, 0.45), yaw, "cwslab")
            shell.box(on(n / 2, 0.15, z + 0.72), (n, 0.40, 1.25), yaw, "cwfacade")
            shell.box(on(n / 2, 0.16, z - 0.30), (n, 0.55, 0.22), yaw, "cwslab")
            for k in range(int(n / 5)):
                shell.box(on(2.5 + 5 * k, -4.5, z - 0.27), (1.4, 0.22, 0.06), yaw, "lamp")
            for k in range(int(n / 5)):                                # [42차 채점] 문·창은 벽에 붙인 얇은 판으로: 떠 있는 상자는 둥근 그림자 얼룩을 남긴다
                if (j + k) % 3 == 0:
                    shell.box(on(2.5 + 5 * k, -6.79, z + 1.7), (1.8, 0.02, 2.3), yaw, "cwglass")
        shell.box(on(n / 2, -0.2, TOP - 0.4), (n, 0.4, 2.6), yaw, "cwfacade")
        for k in range(int(n / 7) + 1):
            shell.box(on(min(n - 0.4, 0.4 + 7 * k), 0.0, (TOP + ZG) / 2), (0.85, 1.1, TOP - ZG), yaw, "cwconc")
            shell.box(on(min(n - 0.4, 0.4 + 7 * k), -6.3, (TOP + ZG) / 2), (0.6, 0.6, TOP - ZG), yaw, "cwconc")
        shell.box(on(n / 2, -3.5, ZG + 0.06), (n, 7.0, 0.12), yaw, "cwfloor")
    return on, n, yaw, face


for p, q, kind, extra in FACETS:
    on, n, yaw, face = facet(p, q, kind, extra)
    if extra == 3.2 and kind == "tower":
        shell.text("CHANGWON NC PARK", on(n / 2, 0.45, TOP + 2.0), face, 1.9, "cwnavy")
# [카카오 위성지도, 10 m = 78 화소, 북쪽 위] 홈 뒤 높은 탑 아래 4층 옥상(R/F)이 1루 관중석 지붕과 바깥벽 사이로 길게 이어진다.
# 그 옥상 전체가 전동 카트장 '아이언카트'(2022~). 위성지도 화소 → 모형 좌표: 홈(1035, 260), 화면 아래 오른쪽이 중견수(+x), 아래 왼쪽이 1루(+y)
def kakao_raw(px, py):
    dx, dy = px - 1035, py - 260
    return (dx + dy) / 11.03, (dy - dx) / 11.03


def lerp_u(u, pts):
    for (u0, v0), (u1, v1) in zip(pts, pts[1:]):
        if u <= u1 or (u1, v1) == pts[-1]:
            w = max(0.0, min(1.0, (u - u0) / (u1 - u0)))
            return v0 + (v1 - v0) * w


# 길이 방향 u = x + y, 너비 방향 v = x - y. 위성지도의 바깥벽·관중석 지붕 끝과 모형의 바깥벽·지붕 끝을 같은 u 에서 맞대어, 연석 줄을 모형 옥상 안에 비율대로 옮긴다
REAL_OUT = [(-16.0, -101.0), (11.8, -101.6), (17.2, -91.6), (36.3, -91.6)]
DECK = [(-56.2, 40.6), (-49.7, 52.1), (-32.7, 53.2), (-28.6, 64.7), (-22.4, 58.0), (-23.9, 56.2), (-27.5, 52.7), (-31.0, 49.2), (-34.6, 45.7), (-38.2, 42.2), (-42.1, 38.4), (-47.3, 31.4)]
MODEL_OUT = [(x + y, x - y) for x, y in DECK[:4]]


def kakao(px, py):
    x, y = kakao_raw(px, py)
    u, v = x + y, x - y
    ro, mo = lerp_u(u, REAL_OUT), lerp_u(u, MODEL_OUT)
    v = -80.3 + (v + 83.4) / (ro + 83.4) * (mo + 80.3)
    return (u + v) / 2, (u - v) / 2


KZ = TOP + 0.1                                                         # 카트장 바닥: 탑 지붕(TOP+3)보다 낮은 4층 옥상
TOWER = [(-57.0, 41.0), (-62.5, 31.0), (-48.0, 24.0), (-47.3, 31.4)]   # 카트장 위쪽 끝을 막는 높은 탑 (원래 탑 모양에서 카트장 자리를 잘라 냄)
for tower in ([(6.0, 84.0), (0.2, 89.0), (-26.0, 73.5), (-19.0, 63.0)], TOWER):   # 탑의 옥상과 안쪽 벽
    flat_poly(shell, tower, TOP + 3.0, "cwroof")
    for a, b in zip(tower[2:], tower[3:] + tower[:1]):
        both(shell, [(*a, TOP), (*b, TOP), (*b, TOP + 3.9), (*a, TOP + 3.9)], "cwfacade")
a, b = TOWER[3], TOWER[0]                                               # 카트장 쪽 탑 벽 (위쪽에 흑백 체크 띠) [사진]
both(shell, [(*a, TOP), (*b, TOP), (*b, TOP + 3.9), (*a, TOP + 3.9)], "cwfacade")
n, ang = math.dist(a, b), math.atan2(b[1] - a[1], b[0] - a[0])
for k in range(int(n / 0.5)):
    f = (k + 0.5) / int(n / 0.5)
    x, y = a[0] + (b[0] - a[0]) * f + 0.12, a[1] + (b[1] - a[1]) * f + 0.12
    for v in range(2):
        shell.box((x, y, TOP + 3.55 - 0.25 * v), (0.5, 0.04, 0.25), ang, "cwdark" if (k + v) % 2 else "cwball")
for k, (a, b) in enumerate(zip(DECK, DECK[1:] + DECK[:1])):           # 관중석 지붕 쪽 가장자리: 낮은 벽 위의 유리 난간과 쇠 손잡이 (바깥벽 쪽과 탑 쪽은 빼고)
    if k < 4 or k == len(DECK) - 1:
        continue
    n, ang = math.dist(a, b), math.atan2(b[1] - a[1], b[0] - a[0])
    mid = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    shell.box((*mid, KZ + 0.25), (n, 0.3, 0.5), ang, "cwfacade")
    shell.box((*mid, KZ + 0.95), (n, 0.03, 0.9), ang, "clear")
    shell.box((*mid, KZ + 1.42), (n, 0.08, 0.06), ang, "cwrail")
    for q in range(int(n / 1.5) + 1):
        f = min(1.0, q * 1.5 / n)
        shell.box((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, KZ + 0.95), (0.06, 0.06, 0.95), ang, "cwrail")
EDGE = FRONT + [OFFICE[4], OFFICE[5], (6.0, -84.0), (30.0, -100.0)]


def reach(s):
    """지붕 안쪽 선에서 바깥벽까지의 거리"""
    (x, y, _), (nx, ny) = B.at(s, 0), B.look(s)[1]
    best = 15.0
    for (x0, y0), (x1, y1) in zip(EDGE, EDGE[1:]):
        det = (x1 - x0) * -ny + nx * (y1 - y0)
        if abs(det) < 1e-9:
            continue
        o = ((x0 - x) * -(y1 - y0) + (x1 - x0) * (y0 - y)) / -det
        f = (nx * (y0 - y) - ny * (x0 - x)) / -det
        if -0.01 <= f <= 1.01 and 15.0 < o < 40:
            best = max(best, o)
    return best


for u, v in span(UP0 + 1, UP1 - 1, 2.0):                               # 각진 벽까지 이어지는 옥상
    a, b = reach(u), reach(v)
    if max(a, b) > 15.1:
        q = [B.at(u, 14.9, TOP + 0.02), B.at(u, a, TOP + 0.02), B.at(v, b, TOP + 0.02), B.at(v, 14.9, TOP + 0.02)]
        shell.quad(*(q if B.ccw else q[::-1]), "cwroof")
# 사무동: 유리 띠 세 줄이 난 긴 벽과 흙빛 풀을 심은 옥상
walls(shell, OFFICE, ZG - 3, 12.0, "cwconc")
walls(shell, [(x + (-5 - x) * 0.02, y + (-82 - y) * 0.02) for x, y in OFFICE], 12.0, TOP + 1.0, "cwfacade")
flat_poly(shell, OFFICE, TOP, "cwroof")
for a, b in zip(OFFICE, OFFICE[1:] + OFFICE[:1]):                       # 옥상 난간벽
    shell.beam((*a, TOP + 0.5), (*b, TOP + 0.5), 0.0, "cwslab") if False else both(shell, [(*a, TOP - 1.2), (*b, TOP - 1.2), (*b, TOP + 1.0), (*a, TOP + 1.0)], "cwslab")
for a, b, bands in ((OFFICE[2], OFFICE[3], 3), (OFFICE[3], OFFICE[4], 3), (OFFICE[1], OFFICE[2], 3), (OFFICE[0], OFFICE[1], 3)):
    n = math.dist(a, b)
    ux, uy = (b[0] - a[0]) / n, (b[1] - a[1]) / n
    ox, oy = (-uy, ux) if -uy * (a[0] + 5) + ux * (a[1] + 82) > 0 else (uy, -ux)
    yaw = math.atan2(uy, ux)
    on = lambda u, o, z: (a[0] + ux * u + ox * o, a[1] + uy * u + oy * o, z)
    shell.box(on(n / 2, 0.05, 18.4), (n - 1.0, 0.2, 10.4), yaw, "cwglass")
    for k in range(int(n / 1.5)):
        shell.box(on(0.8 + 1.5 * k, 0.2, 18.4), (0.10, 0.25, 10.4), yaw, "cwmull")
    for z in (13.2, 16.6, 20.0, 23.4):
        shell.box(on(n / 2, 0.3, z), (n, 0.7, 0.7), yaw, "cwslab")
    for k in range(int(n / 9)):                                        # 밑층: 짙은 그늘과 기둥
        shell.box(on(5 + 9 * k, 0.03, 8.8), (7.0, 0.12, 4.0), yaw, "cwroom" if k % 2 else "cwdark")
DRY3 = [(19.5, -105.0), (19.0, -91.0), (13.0, -87.0), (-4.0, -94.0), (-21.0, -78.0), (-19.5, -68.5), (-26.5, -66.5), (-42.5, -62.0), (-47.0, -75.0), (5.0, -104.5)]
for i in range(int(-48 // 2), int(21 // 2) + 1):                           # [32차 채점] 세모 얼룩 없이: 2m 칸으로 고르게 깐다
    for j in range(int(-106 // 2), int(-61 // 2) + 1):
        if inside(DRY3, i * 2 + 1, j * 2 + 1):
            shell.box((i * 2 + 1, j * 2 + 1, TOP + 0.10), (2.02, 2.02, 0.10), 0, "cwdry")
for a, b in zip(DRY3, DRY3[1:] + DRY3[:1]):                             # [25차 채점] 3루 옥상 정원의 흰 테두리
    n = math.dist(a, b)
    shell.box(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, TOP + 0.35), (n + 1.0, 1.0, 0.45), math.atan2(b[1] - a[1], b[0] - a[0]), "cwslab")
shell.box((-20.1, 70.6, TOP + 0.6), (3.2, 3.2, 1.2), math.radians(-25), "cwslab")
# [29차 채점, 위 사진] 좌익 폴 뒤 바깥: 밝은 계단식 광장 두 구획에 탁자가 세 줄씩 늘어선다
for xs, ys in (((83.6, 79.3, 74.6, 70.3), (-92.6, -88.3, -84.0)), ((62.1, 57.3, 53.0, 47.9), (-90.5, -86.2, -81.9))):
    x0, x1 = min(xs) - 3.2, max(xs) + 3.2
    for k, x in enumerate(sorted(xs, reverse=True)):                   # 바깥(외야 쪽)에서 안으로 한 단씩 낮아진다
        z = ZG + 0.30 * (len(xs) - k)
        dx = (x1 - x0) / len(xs)
        shell.box((x, (min(ys) + max(ys)) / 2, z / 2), (dx + 0.02, max(ys) - min(ys) + 6.0, z), 0, "cwslab")
        shell.box((x - dx / 2 + 0.05, (min(ys) + max(ys)) / 2, z + 0.02), (0.10, max(ys) - min(ys) + 6.0, 0.04), 0, "cwaisle")
        for y in ys:
            shell.box((x, y, z + 0.38), (1.2, 2.6, 0.06), 0, "cwtable")
            for e in (-0.95, 0.95):
                shell.box((x + e, y, z + 0.22), (0.35, 2.6, 0.44), 0, "cwdark")   # [위 사진] 1루 옥상 정원 가운데의 네모 틀
for x, y, w, l, h, a in ((-54.0, 14.0, 5, 9, 1.8, 0.1), (-60.5, 8.0, 3, 5, 2.6, 0.1), (-28.0, 62.0, 4, 6, 2.0, 0.9), (4.0, -98.0, 9, 4, 2.2, -0.5), (28.0, -100.0, 8, 6, 3.0, 0.0), (-52.0, -24.0, 4, 8, 2.2, -0.3)):   # 옥상 설비와 계단실 [항공 사진, 자리는 어림]
    shell.box((x, y, TOP + h / 2), (w, l, h), a, "cwfacade")
    shell.box((x, y, TOP + h + 0.08), (w + 0.4, l + 0.4, 0.18), a, "cwslab")
shell.box((-12.0, -79.0, TOP + 2.2), (17.0, 8.5, 4.4), math.radians(-27), "cwfacade")
for p in ([(-58.0, -20.0), (-61.0, -6.0), (-54.0, -8.0), (-53.0, -19.0)], [(10.0, 77.7), (2.2, 89.0), (-26.8, 75.7), (-26.0, 61.6)]):
    flat_poly(shell, p, TOP + 0.15, "cwdry")

# --- 통로 바닥: 관중석 구덩이와 바깥 광장 사이 ---
HOLE = [B.at(s, FO - 0.5)[:2] for s in range(int(UP0), int(UP1) + 1, 4)] + [(74.0, 100.0), (88.0, 98.0)]
HOLE += [C.at(s, 24.0 if abs(s) > 18 else 31.0)[:2] for s in range(88, -89, -4)] + [(88.0, -98.0), (60.0, -106.0), (27.0, -106.0)]
PIT = [B.at(s / 2, 0.0)[:2] for s in range(int(B.lo * 2) + 1, int(B.hi * 2), 2)]
PIT += [C.at(s, OUT_R if s > PEN0 else PD + 3.4 + 3.6 if s < -PEN0 else OUT_R if s > EYE else OUT_L if s < -EYE else 25.0)[:2] for s in range(int(C.hi), int(C.lo) - 1, -1)]
for i in range(-35, 85):
    for j in range(-60, 61):
        x, y = i * 2.0, j * 2.0
        if inside(HOLE, x + 1, y + 1) and not any(inside(PIT, x + u, y + v) for u in (0, 2) for v in (0, 2)):
            shell.quad((x, y, ZC - 0.02), (x + 2, y, ZC - 0.02), (x + 2, y + 2, ZC - 0.02), (x, y + 2, ZC - 0.02), "cwfloor")
for side in (1, -1):                                                  # 외야 바깥 난간
    u, v = sorted((19 * side, 88 * side))
    rail(shell, C, u, v, 23.7, ZC, 1.1)

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
TRACK = 6.2                                                           # [위 사진] 담장을 따라 도는 붉은 갈색 흙 띠
for u, v in span(C.lo + 0.2, C.hi - 0.2, 1.0):
    strip(field, C, u, v, (-TRACK, 0.012), (0.1, 0.012), "cwtrack", 9)
for side in (1, -1):                                                  # 파울 지역: 잔디 바깥의 넓은 흙 띠
    inner = smooth([(66.0, 64.6), (42.8, 41.9), (37.0, 40.6), (16.5, 27.6), (-1.6, 11.9), (-8.8, 5.0), (-9.6, 0.0)], {1: 3.0, 2: 4.0, 3: 5.0, 4: 5.0, 5: 4.0})
    ring_ = [(71.4, 71.4), (66.8, 67.2)] + inner + FOUL[:-1]
    flat_poly(field, [(x, y * side) for x, y in ring_], 0.0125, "cwtrack")
    spot = lambda u, o: ((u - o) * math.sqrt(0.5), (u + o) * math.sqrt(0.5) * side)

    def plate(points, z, c):
        q = [(x, y, z) for x, y in points]
        area = sum(q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1] for k in range(4))
        field.quad(*(q if area > 0 else q[::-1]), c)

    line = lambda u0, o0, u1, o1: plate([spot(u0, o0), spot(u1, o0), spot(u1, o1), spot(u0, o1)], 0.024, "white")
    line(20.4, 4.9, 26.5, 5.06)                                       # 코치석
    line(20.4, 4.9, 20.56, 8.0)
    line(26.34, 4.9, 26.5, 8.0)
    if side > 0:
        line(13.7, 0.84, 27.4, 0.98)                                  # 1루 주자 길
    if not art.ground(field, "gl" if side < 0 else "gr", (5.4, -12.4, 0.023) if side < 0 else (7.4, 13.9, 0.023), math.radians(-45 * side), 6.0):   # [2026년 사진을 위에서 본 모습으로 펴서 잰 자리] 관중석에서 읽힌다
        field.flat("CHANGWON" if side < 0 else "NC PARK", (7.2, 15.2 * side, 0.023), math.radians(45) if side > 0 else math.radians(135), 2.3, "white")   # [전경] 파울 지역의 흰 글자 자리
    for i in range(24):                                               # 대기 타석
        e = lambda r, t: (-6.5 + r * math.cos(math.tau * t / 24), (12.0 + r * math.sin(math.tau * t / 24)) * side, 0.023)
        q = [e(0.68, i), e(0.78, i), e(0.78, i + 1), e(0.68, i + 1)]
        field.quad(*(q if side > 0 else q[::-1]), "white")

MARK = os.path.join(HERE, "d_mark.json")                               # 포수 뒤 잔디의 구단 마크 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 잔디만 둔다
MARK_AT, MARK_SIZE = (-6.75, 0.0), 4.7                                  # 홈 둘레 흙과 담장 앞 흙 사이. 홈 뒤 관중석에서 똑바로 읽힌다
if os.path.exists(MARK):
    for k, (key, parts) in enumerate(json.load(open(MARK, encoding="utf-8")).items()):
        for part in parts:
            uv = [(part[i] / 1000, part[i + 1] / 1000) for i in range(0, len(part), 2)]
            flat_poly(field, [(MARK_AT[0] + v * MARK_SIZE, MARK_AT[1] + u * MARK_SIZE) for u, v in uv], 0.016 + 0.003 * k, key)

# --- 주변 [지도]. 구장 밖 땅은 외야 통로와 높이가 거의 같다 ---
GROUND, STEP, HALF = MAP["ground"], MAP["step"], MAP["half"]
BASE = SUNK                                                            # 바깥 땅의 기준 높이 (굴착 깊이, 맨 위 SUNK 참고)


def land(x, y):
    u, v = (min(max(k, -HALF), HALF - 0.01) + HALF for k in (x, y))
    i, j = int(u // STEP), int(v // STEP)
    f, g = u / STEP - i, v / STEP - j
    return BASE + (GROUND[i][j] * (1 - f) + GROUND[i + 1][j] * f) * (1 - g) + (GROUND[i][j + 1] * (1 - f) + GROUND[i + 1][j + 1] * f) * g


hole_sign = 1 if area_of(HOLE) > 0 else -1                             # 통로 바닥(2 m 칸)과 바깥 땅(5 m 칸)이 만나는 곳의 톱니와 틈을 덮는 띠
hole_n = []
for a_, b_ in zip(HOLE, HOLE[1:] + HOLE[:1]):
    n = max(1e-6, math.dist(a_, b_))
    hole_n.append(((b_[1] - a_[1]) / n * hole_sign, -(b_[0] - a_[0]) / n * hole_sign))   # 바깥쪽
for k, (a_, b_) in enumerate(zip(HOLE, HOLE[1:] + HOLE[:1])):
    if math.dist(a_, b_) < 0.1:
        continue
    ox, oy = hole_n[k]
    flat_poly(shell, [(a_[0] - ox * 2.5, a_[1] - oy * 2.5), (b_[0] - ox * 2.5, b_[1] - oy * 2.5), (b_[0] + ox * 9.0, b_[1] + oy * 9.0), (a_[0] + ox * 9.0, a_[1] + oy * 9.0)], ZC - 0.012, "cwfloor")
    px_, py_ = hole_n[k - 1]                                           # 꺾이는 곳의 쐐기 틈을 세모로 메운다 (바깥 산책로 BASE+0.16 과 단차 없음)
    tri = [a_, (a_[0] + px_ * 9.0, a_[1] + py_ * 9.0), (a_[0] + ox * 9.0, a_[1] + oy * 9.0)]
    if abs(area_of(tri)) > 0.01:
        flat_poly(shell, tri, ZC - 0.012, "cwfloor")




# [카카오 위성지도] 연석 세 줄을 화소 단위로 따라 그림: 위쪽 넓은 곳에서 같은 중심의 U자 세 겹, 아래 좁은 곳에서 두 줄이 나란히 곧게 내려간다
KART_LINES = [
    [(545, 180), (525, 195), (505, 215), (493, 240), (485, 270), (485, 300), (495, 320), (510, 335), (527, 347), (540, 358), (548, 373), (546, 395), (541, 415), (543, 435), (552, 448), (560, 455)],
    [(572, 193), (547, 207), (523, 227), (507, 253), (505, 277), (510, 300), (527, 320), (543, 333), (557, 347), (566, 362), (569, 390), (568, 415), (567, 445)],
    [(568, 222), (550, 235), (537, 253), (530, 272), (531, 292), (538, 310), (550, 327), (560, 343)],
]
kart_xy = kakao
KROOF = DECK
flat_poly(shell, KROOF, KZ + 0.012, "cwdeck")                              # [사진] 회색 보도블록 바닥
for k, a0 in [(k, math.radians(60 + 90 * h)) for h in (0, 1) for k in range(-30, 31)]:   # 보도블록 줄눈 (1.2 m 간격, 옥상 안만, 두 방향)
    pts = []
    for s in (-25, 25):
        x, y = -48.0 + math.cos(a0) * s - math.sin(a0) * k * 1.2, 39.0 + math.sin(a0) * s + math.cos(a0) * k * 1.2
        pts.append((x, y))
    seg = [(pts[0][0] + (pts[1][0] - pts[0][0]) * f / 80, pts[0][1] + (pts[1][1] - pts[0][1]) * f / 80) for f in range(81)]
    run = [q for q in seg if inside(KROOF, *q)]
    if len(run) > 1:
        n = math.dist(run[0], run[-1])
        shell.box(((run[0][0] + run[-1][0]) / 2, (run[0][1] + run[-1][1]) / 2, KZ + 0.016), (n, 0.03, 0.01), a0, "cwgap")


def kart_block(x0, y0, x1, y1, j):
    n, a_ = math.dist((x0, y0), (x1, y1)), math.atan2(y1 - y0, x1 - x0)
    shell.box(((x0 + x1) / 2, (y0 + y1) / 2, KZ + 0.15), (n - 0.04, 0.34, 0.30), a_, "cwdark" if j % 2 else "cwball")


j_ = 0
for line in KART_LINES:                                                  # [사진] 연석: 길이 1 m 남짓한 흰 블록과 검은 블록이 번갈아
    pts = [kart_xy(*q) for q in line]
    total = sum(math.dist(a, b) for a, b in zip(pts, pts[1:]))
    m = max(1, round(total / 1.1))
    dense = []
    for f in range(m + 1):
        d, k = total * f / m, 0
        while k < len(pts) - 2 and d > math.dist(pts[k], pts[k + 1]):
            d -= math.dist(pts[k], pts[k + 1])
            k += 1
        w = min(1.0, d / max(0.01, math.dist(pts[k], pts[k + 1])))
        dense.append((pts[k][0] + (pts[k + 1][0] - pts[k][0]) * w, pts[k][1] + (pts[k + 1][1] - pts[k][1]) * w))
    for a, b in zip(dense, dense[1:]):
        kart_block(*a, *b, j_)
        j_ += 1
    for q in (dense[0], dense[-1]):                                      # 줄 끝마다 체크 깃발과 주황 고깔
        shell.beam((q[0], q[1], KZ + 0.3), (q[0], q[1], KZ + 1.25), 0.025, "cwrail")
        for u in range(3):
            for v in range(2):
                shell.box((q[0], q[1] + 0.05 + 0.1 * u, KZ + 1.18 - 0.1 * v), (0.01, 0.1, 0.1), 0, "cwdark" if (u + v) % 2 else "cwball")
        shell.box((q[0] + 0.45, q[1], KZ + 0.04), (0.32, 0.32, 0.08), 0, "cwdark")
        shell.box((q[0] + 0.45, q[1], KZ + 0.22), (0.16, 0.16, 0.30), 0, "cworange")


def kart(cx_, cy_, a_):
    """[사진] 아이언카트: 흰 몸체, 옆구리의 빨간 판, 검은 등받이, 검은 바퀴 넷, 앞의 흰 범퍼"""
    fx, fy = math.cos(a_), math.sin(a_)
    at = lambda p_, q_, z: (cx_ + fx * p_ - fy * q_, cy_ + fy * p_ + fx * q_, KZ + z)
    shell.box(at(0.0, 0.0, 0.20), (1.30, 0.62, 0.14), a_, "cwball")
    for q_ in (-0.36, 0.36):
        shell.box(at(-0.05, q_, 0.27), (0.75, 0.16, 0.22), a_, "cwseam")
    shell.box(at(0.70, 0.0, 0.14), (0.12, 0.95, 0.10), a_, "cwball")
    shell.box(at(-0.30, 0.0, 0.48), (0.12, 0.44, 0.42), a_, "cwdark")
    shell.box(at(-0.18, 0.0, 0.30), (0.34, 0.44, 0.06), a_, "cwdark")
    shell.beam(at(0.25, 0.0, 0.28), at(0.08, 0.0, 0.62), 0.04, "cwdark")
    shell.box(at(0.07, 0.0, 0.62), (0.05, 0.30, 0.05), a_, "cwdark")
    for p_, q_ in ((0.45, 0.42), (0.45, -0.42), (-0.45, 0.43), (-0.45, -0.43)):
        shell.box(at(p_, q_, 0.13), (0.26, 0.14, 0.26), a_, "cwdark")


bx, by = kakao(497, 189)                                                  # [위성지도·사진] 탑 아래 왼쪽 구석: 남색 틀의 유리 매표소, 지붕 둘레에 체크 무늬 띠
ba = -math.pi / 4
bf = lambda p_, q_, z: (bx + math.cos(ba) * p_ - math.sin(ba) * q_, by + math.sin(ba) * p_ + math.cos(ba) * q_, KZ + z)
shell.box(bf(0, 0, 1.30), (2.4, 3.4, 2.6), ba, "cwglass")
for p_, q_ in ((1.2, 1.7), (1.2, -1.7), (-1.2, 1.7), (-1.2, -1.7), (1.2, 0.0)):
    shell.box(bf(p_, q_, 1.30), (0.10, 0.10, 2.6), ba, "cwnavy")
shell.box(bf(0, 0, 2.70), (2.7, 3.7, 0.22), ba, "cwnavy")
for u in range(14):
    for v in (-1, 1):
        shell.box(bf(v * 1.36, -1.7 + 0.26 * (u + 0.5), 2.50), (0.02, 0.26, 0.18), ba, "cwdark" if u % 2 else "cwball")
        shell.box(bf(-1.1 + 0.2 * (u % 11 + 0.5), v * 1.86, 2.50), (0.2, 0.02, 0.18), ba, "cwdark" if u % 2 else "cwball")
for k_, q in enumerate(((517, 238), (506, 262), (503, 288), (511, 312))):   # 카트 네 대: 바깥 두 연석 사이 주로에 줄지어 [사진]
    p0, p1 = kakao(*q), kakao(q[0] - 3, q[1] - 9)
    kart(*p0, math.atan2(p1[1] - p0[1], p1[0] - p0[0]))
poles = [kakao(*q) for q in ((482, 210), (572, 250), (480, 318), (572, 330))]   # 트랙 위를 가로지르는 삼각 깃발 줄 [사진]
for q in poles:
    shell.beam((q[0], q[1], KZ), (q[0], q[1], KZ + 3.4), 0.05, "cwrail")
for a, b in ((poles[0], poles[1]), (poles[2], poles[3]), (poles[0], poles[2])):
    n = math.dist(a, b)
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    for k in range(int(n / 0.5)):
        f = (k + 0.5) / int(n / 0.5)
        sag = 0.35 * math.sin(math.pi * f)
        shell.box((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, KZ + 3.2 - sag), (0.28, 0.01, 0.26), ang, "cwnavy" if k % 2 else "cwball")

taken = {}                                                            # 10m 칸: 건물·길·주차장이 있는 자리


def occupy(p, what, grow=0.0):
    xs, ys = [k[0] for k in p], [k[1] for k in p]
    for i in range(int((min(xs) - grow) // 10), int((max(xs) + grow) // 10) + 1):
        for j in range(int((min(ys) - grow) // 10), int((max(ys) + grow) // 10) + 1):
            x, y = i * 10 + 5, j * 10 + 5
            if inside(p, x, y) or any(math.dist((x, y), k) < 7 + grow for k in p):
                taken[i, j] = what


free = lambda x, y: (int(x // 10), int(y // 10)) not in taken
occupy(HOLE, "구장", 4)
occupy(OFFICE, "구장", 4)
occupy(FRONT + [(0.0, 0.0)], "구장", 4)


# 3루 쪽 두 큰길 사이의 하천 [항공 사진]: 낮은 물길, 풀 둑, 붉은 벽돌 산책길, 꽃밭
BROOK = Curve([(112.0, -164.5), (82.0, -162.5), (45.0, -158.5), (12.0, -149.0), (-30.0, -124.0), (-76.0, -93.0), (-112.0, -68.0), (-150.0, -48.0)], 6.0)
wet = lambda x, y: -155 < x < 116 and -175 < y < -40 and min((x - a) ** 2 + (y - b) ** 2 for a, b in BROOK.p[::8]) < 9.8 ** 2
bz = lambda dz: (lambda s: land(*BROOK.at(s, 0)[:2]) + dz)
for (o0, z0), (o1, z1), c in (((-3.2, -3.1), (2.6, -3.1), "cwwater"), ((2.6, -3.1), (6.4, -2.2), "cwbank"), ((-6.4, -2.2), (-3.2, -3.1), "cwbank"), ((6.4, -2.2), (6.5, 0.16), "cwconc"), ((-6.5, 0.16), (-6.4, -2.2), "cwconc"),
                              ((6.5, 0.16), (9.6, 0.16), "cwpath"), ((-9.6, 0.16), (-6.5, 0.16), "cwpath"), ((9.6, 0.14), (14.0, 0.12), "cwbank"), ((-14.0, 0.12), (-9.6, 0.14), "cwbank")):
    strip(city, BROOK, BROOK.lo + 1, BROOK.hi - 1, (o0, bz(z0)), (o1, bz(z1)), c, 3.0)
rail(city, BROOK, BROOK.lo + 1, BROOK.hi - 1, 6.7, bz(0.16), 1.0, "cwdark", post=4.0, w=0.07)
rail(city, BROOK, BROOK.lo + 1, BROOK.hi - 1, -6.7, bz(0.16), 1.0, "cwdark", post=4.0, w=0.07)
for k in range(int((BROOK.hi - BROOK.lo) / 2.2) - 2):
    s = BROOK.lo + 3 + 2.2 * k
    for o in (11.0, 12.6, -11.0, -12.6):
        if (k // 6) % 4 < 2 and abs(o) < 12:
            city.box((*BROOK.at(s, o)[:2], bz(0.35)(s)), (1.5, 0.8, 0.4), BROOK.yaw(s), "cwflowerb" if k // 6 % 9 == 0 else "cwflower")
occupy([BROOK.at(s, 10)[:2] for s in range(int(BROOK.lo) + 2, int(BROOK.hi) - 2, 8)] + [BROOK.at(s, -10)[:2] for s in range(int(BROOK.hi) - 2, int(BROOK.lo) + 2, -8)], "하천", 0)


def windows(p, z, floors, h, close, look=0, color="window"):
    """층마다 이어진 창. 가까운 건물은 세대마다 나눈다"""
    p = p if area_of(p) > 0 else p[::-1]
    for a, b in zip(p, p[1:] + p[:1]):
        n = math.dist(a, b)
        if n < 5:
            continue
        ux, uy = (b[0] - a[0]) / n, (b[1] - a[1]) / n
        ox, oy = uy * 0.12, -ux * 0.12
        parts = max(1, round(n / 9)) if close or floors > 9 else max(1, round(n / 26))
        cuts = (((0.10, 0.24), (0.36, 0.50)), ((0.12, 0.36), (0.50, 0.62)), ((0.08, 0.20), (0.32, 0.44), (0.58, 0.70)))[look] if floors > 9 else ((0.14, 0.86),)
        low, high = ((0.34, 0.78), (0.30, 0.80), (0.36, 0.76))[look] if floors > 9 else (0.36, 0.80)
        for k in range(parts):
            for a0, a1 in cuts:
                for f in range(floors):
                    q = lambda u, w: (a[0] + ux * u + ox, a[1] + uy * u + oy, w)
                    u0, u1, w0, w1 = n * (k + a0) / parts, n * (k + a1) / parts, z + h * (f + low), z + h * (f + high)
                    city.quad(q(u1, w1), q(u0, w1), q(u0, w0), q(u1, w0), color)


roof_cars = []
TOWER, HOTEL, MART, PARKING, OLD_OFFICE = 841098528, 1393929857, 398511014, 680885046, 843061450
for b in MAP["buildings"]:
    p, kind = [tuple(k) for k in b["p"]], b["kind"]
    if len(p) < 3:
        continue
    cx, cy = sum(k[0] for k in p) / len(p), sum(k[1] for k in p) / len(p)
    size, h, z = abs(area_of(p)), b["h"], land(cx, cy)
    p = p if area_of(p) > 0 else p[::-1]
    occupy(p, "건물", 3)
    if b["id"] == PARKING:                                             # 1루 바깥의 긴 주차장 건물: 옥상이 주차장이다 [2025-03 바로 위 사진]
        walls(city, p, z - 2, z + 8.9, "cwold")
        flat_poly(city, p, z + 8.9, "cwdeck")                          # 짙은 회색 포장
        walls(city, p, z + 8.9, z + 10.0, "cwold")                     # 옥상 가장자리 낮은 벽
        for f in range(3):
            for a, c in zip(p, p[1:] + p[:1]):
                n = math.dist(a, c)
                if n > 8:
                    ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
                    city.box(((a[0] + c[0]) / 2 + uy * 0.1, (a[1] + c[1]) / 2 - ux * 0.1, z + 1.9 + 2.95 * f), (n * 0.95, 0.25, 1.2), math.atan2(uy, ux), "cwdark")
        deck = lambda u, f: (94 - u, 93.5 + 0.111 * u + f * (27.5 - 0.011 * u))   # u: 긴 쪽(외야 쪽 끝에서), f: 폭의 몇 분의 몇
        yaw_d = math.atan2(0.111, -1)
        for r_, (f0, f1) in enumerate(((0.03, 0.21), (0.40, 0.60), (0.79, 0.97))):   # 주차 줄 셋: 양쪽 가장자리와 가운데 두 줄, 사이는 차로
            for f in (f0, f1) if r_ != 1 else (f0, 0.5, f1):
                a, c = deck(4, f), deck(150, f)
                city.beam((*a, z + 9.0), (*c, z + 9.0), 0.12, "white")
            for k in range(58):                                        # 칸 나눔 선, 2.5 m 간격
                u = 4 + 2.5 * k
                a, c = deck(u, f0), deck(u, f1)
                if inside(p, *a) and inside(p, *c):
                    city.beam((*a, z + 9.0), (*c, z + 9.0), 0.10, "white")
                    mid = deck(u + 1.25, (f0 + f1) / 2)
                    if (2 <= k < 11 if r_ == 0 else 0 <= k < 8 if r_ == 1 else False):                              # 외야 쪽 끝의 초록 칸 [위 사진]
                        city.box((*mid, z + 8.96), (2.3, (f1 - f0) * 27.5 - 0.3, 0.04), yaw_d, "cwturf")
                    elif (k * 7 + r_ * 5) % 9 == 0 and k < 57:
                        for half in ((-0.25, 0.25) if r_ == 1 else (0.0,)):
                            q = deck(u + 1.25, (f0 + f1) / 2 + half * (f1 - f0))
                            roof_cars.append((q[0], q[1], z + 9.0, yaw_d + math.pi / 2, k * 13 + r_))
        for f in (0.30, 0.70):                                         # 차로의 화살표
            for k in range(6):
                q = deck(14 + 25 * k, f)
                city.box((*q, z + 9.0), (3.0, 0.18, 0.03), yaw_d, "white")
        continue
    if b["id"] == HOTEL:                                              # [전경] 좌중간 뒤의 높은 건물: 베이지색, 왼쪽의 붉은 세로 띠, 아래쪽의 짙은 층
        h = 94.0
        walls(city, p, z - 4, z + 51, "cwtan")
        walls(city, p, z + 51, z + h, "cwhotel")                      # [전경] 위쪽 객실 층은 밝은 회색에 흰 테 창이 촘촘하다
        flat_poly(city, p, z + h, "cwroofgray")
        for a, c in zip(p, p[1:] + p[:1]):
            n = math.dist(a, c)
            if n < 4:
                continue
            ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
            yaw = math.atan2(uy, ux)
            on = lambda u, o, w: (a[0] + ux * u + uy * o, a[1] + uy * u - ux * o, z + w)
            city.box(on(n / 2, 0.1, 51.2), (n, 0.6, 2.2), yaw, "cwtand")
            city.box(on(n / 2, 0.1, h + 1.0), (n, 0.5, 2.4), yaw, "cwtand")
            for f, tall in ((0, 2.6), (1, 1.5), (2, 1.5), (3, 1.5), (8, 1.6)):   # 낮은 층의 짙은 창 띠, 그 위는 막힌 벽
                city.box(on(n / 2, 0.1, 5 + 3.6 * f), (n * 0.94, 0.3, tall), yaw, "cwdark")
            for f in range(13):                                        # 객실 창: 흰 테 안의 짙은 유리, 층마다 3.0 m
                w = 54.0 + 3.0 * f
                for k in range(int(n / 2.0)):                          # [38차 채점] 객실 창을 더 작고 촘촘하게
                    u = (k + 0.5) * n / int(n / 2.0)
                    if n > 15 and 0.68 < u / n < 0.80:
                        continue
                    city.box(on(u, 0.06, w), (1.5, 0.12, 2.0), yaw, "cwtan")           # [전경] 창틀은 벽과 같은 베이지, 유리는 고른 짙은 회색 (얼룩지지 않게)
                    city.box(on(u, 0.14, w), (1.1, 0.12, 1.6), yaw, "window")
            for w in (36.0, 42.5, 47.5):
                city.box(on(n / 2, 0.05, w), (n, 0.15, 0.12), yaw, "cwtand")
            if n > 15:                                                 # [41차 채점] 넓은 베이지 벽은 그대로, 돌출 기둥은 두 곳만
                for u in (n * 0.30, n * 0.56):
                    city.box(on(u, 0.45, 25.0), (1.2, 0.9, 50.0), yaw, "cwtand")
            if n > 15:
                city.box(on(n * 0.74, 0.25, 72), (n * 0.10, 0.7, 42), yaw, "cworange")   # [전경] 붉은 세로 띠: 층마다 튀어나온 발코니 판
                for f in range(14):
                    city.box(on(n * 0.74, 1.0, 52.4 + 3.0 * f), (n * 0.11, 1.8, 0.3), yaw, "cwred")
                    city.box(on(n * 0.74, 1.85, 53.0 + 3.0 * f), (n * 0.11, 0.08, 0.9), yaw, "cwsign")
                for f in range(4):                                     # 왼쪽 아래로 내려가는 붉은 단
                    city.box(on(n * 0.97, 0.2, 14 + 10 * f), (n * 0.06, 0.7, 7.0), yaw, "cwred")
                    city.box(on(n * 0.90, 0.2, 16 + 10 * f), (n * 0.05, 0.5, 2.0), yaw, "window")
        continue
    if b["id"] == 1393929561:                                          # [전경] 우중간 뒤의 유리 건물: 푸른 유리에 흰 가로띠
        h = 38.0                                                       # [38차 채점·전경] 왼쪽은 푸른 유리 벽, 오른쪽은 흰 벽에 세로 창
        walls(city, p, z - 4, z + h, "cwtoff" if "cwtoff" in TEX else "cwglass")
        flat_poly(city, p, z + h, "cwroofgray")
        for a, c in zip(p, p[1:] + p[:1]):
            n = math.dist(a, c)
            ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
            yaw = math.atan2(uy, ux)
            on = lambda u, o, w: (a[0] + ux * u + uy * o, a[1] + uy * u - ux * o, z + w)
            city.box(on(n * 0.27, 0.25, h / 2 - 1), (n * 0.54, 0.5, h + 2), yaw, "cwglass")   # 유리 커튼월
            for k in range(1, 6):                                      # 유리 벽의 세로 멀리언
                city.box(on(n * 0.54 * k / 6, 0.55, h / 2 - 1), (0.25, 0.2, h + 2), yaw, "cwrail")
            for f in (0, 5, 10):
                city.box(on(n * 0.27, 0.55, 3.6 * f + 0.4), (n * 0.54, 0.25, 0.5), yaw, "cwrail")
            city.box(on(n * 0.77, 0.1, h + 0.8), (n * 0.46, 0.4, 1.6), yaw, "cwmart")   # 흰 벽 쪽 꼭대기 테
        continue
    if b["id"] == TOWER:                                              # [2019년 노을 사진] 3루 뒤의 55층 건물: 회색 벽과 청록 세로 띠
        h = 170.0
        tw = "cwtapt2" if "cwtapt2" in TEX else "cwtowerw"           # [37차 채점] 흰 벽이 넓고 평평하다: 베이지 아파트 외벽 그림을 입힌다
        walls(city, p, z - 4, z + h, tw)                               # [2019년 노을 사진] 벽은 밝은 베이지, 청록은 모서리 띠뿐
        flat_poly(city, p, z + h, "cwroofgray")
        if tw not in TEX:
            windows(p, z + 12, 53, 2.95, True, 0)
        for k, (a, c) in enumerate(zip(p, p[1:] + p[:1])):
            n = math.dist(a, c)
            ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
            for f in (range(1, 57) if tw not in TEX else range(10, 57, 10)):   # 층 바닥판 (그림이 있으면 10층마다 띠만)
                city.box((a[0] + ux * n / 2 + uy * 0.12, a[1] + uy * n / 2 - ux * 0.12, z + 2.95 * f), (n, 0.34, 0.45), math.atan2(uy, ux), "cwtowerd" if f % 10 == 0 else "cwtowerw")
            for q in range(1, int(n / 3.6) if tw not in TEX else 1):
                u = q / int(n / 3.6)
                city.box((a[0] + ux * n * u + uy * 0.15, a[1] + uy * n * u - ux * 0.15, z + h / 2), (0.5, 0.4, h), math.atan2(uy, ux), "cwtowerw")
            if n > 5 and k % 2 == 0:                                   # [3루 사진·36차 채점] 넓은 민트색 세로 면: 면 폭의 1/3쯤, 지붕 위로 계단처럼 솟는다
                w_ = n * 0.36 if n > 12 else n * 0.8
                u0 = 0.06 + 0.18 if n > 12 else 0.5
                cxm, cym = a[0] + ux * n * u0 + uy * 0.35, a[1] + uy * n * u0 - ux * 0.35
                yaw_t = math.atan2(uy, ux)
                city.box((cxm, cym, z + h / 2 + 3), (w_, 0.9, h + 6), yaw_t, "cwteal")
                city.box((cxm + uy * 0.4, cym - ux * 0.4, z + h + 8), (w_ * 0.6, 0.9, 4.0), yaw_t, "cwteal")
                for f in range(4, 57):                                 # 민트 면 위의 창 줄
                    city.box((cxm + uy * 0.5, cym - ux * 0.5, z + 2.95 * f + 1.4), (w_ * 0.86, 0.1, 1.5), yaw_t, "window")
        continue
    if b["id"] == MART:                                               # [2019년 사진] 흰 상가: 파란 세로 벽과 낮은 유리 뿔지붕. 상표는 넣지 않는다
        h = 24.0
        walls(city, p, z - 4, z + h, "cwmart")
        flat_poly(city, p, z + h, "cwroofgray")
        for a, c in zip(p, p[1:] + p[:1]):
            n = math.dist(a, c)
            if n < 30:
                continue
            ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
            yaw = math.atan2(uy, ux)
            on = lambda u, o, w: (a[0] + ux * u + uy * o, a[1] + uy * u - ux * o, z + w)
            city.box(on(n / 2, 1.2, 15.0), (14.0, 2.4, 30.0), yaw, "cwmart")      # [3루 사진·36차 채점] 가운데 튀어나온 흰 탑, 그 가운데 가는 파란 세로 띠와 둥근 표지
            city.box(on(n / 2, 2.5, 13.0), (2.2, 0.3, 26.0), yaw, "cwmartb")
            city.box(on(n / 2 + 4.0, 2.5, 22.0), (2.6, 0.3, 2.6), yaw, "cwmartb")
            city.box(on(n / 2 + 4.0, 2.6, 22.0), (1.6, 0.3, 1.6), yaw, "cwsign")
            for u in (0.12, 0.24, 0.76, 0.88):
                city.box(on(n * u, 0.1, 6.0), (5.5, 0.3, 7.0), yaw, "window")
            for k in range(int(n * 0.36 / 3.2)):                       # [38차 채점·3루 사진] 위층은 길고 짙은 세로 유리창 여러 개
                for s0 in (0.05, 0.59):
                    u = n * s0 + 1.6 + 3.2 * k
                    city.box(on(u, 0.10, 15.2), (2.0, 0.3, 9.6), yaw, "cwrail")
                    city.box(on(u, 0.22, 15.2), (1.5, 0.3, 9.0), yaw, "window")
            city.box(on(n * 0.25, 0.2, 21.5), (12.0, 0.3, 2.0), yaw, "cwred")
            city.box(on(n * 0.75, 0.2, 21.5), (12.0, 0.3, 2.0), yaw, "cwred")
        R = 11.0                                                        # [3루 사진] 흰 바탕에 파란 가로줄의 둥근 뿔지붕: 파란 테 위로 층층이
        for ring in range(6):
            r0, r1 = R * (1 - ring / 6), R * (1 - (ring + 1) / 6)
            z0, z1 = z + h + 1.2 + ring * 1.6, z + h + 1.2 + (ring + 1) * 1.6
            col = "cwmartb" if ring % 2 else "cwmart"
            for i in range(24):
                t0, t1 = math.tau * i / 24, math.tau * (i + 1) / 24
                both(city, [(cx + r0 * math.cos(t0), cy + r0 * math.sin(t0), z0), (cx + r0 * math.cos(t1), cy + r0 * math.sin(t1), z0),
                            (cx + r1 * math.cos(t1), cy + r1 * math.sin(t1), z1), (cx + r1 * math.cos(t0), cy + r1 * math.sin(t0), z1)], col)
        for i in range(24):
            t0, t1 = math.tau * i / 24, math.tau * (i + 1) / 24
            both(city, [(cx + R * math.cos(t0), cy + R * math.sin(t0), z + h), (cx + R * math.cos(t1), cy + R * math.sin(t1), z + h),
                        (cx + R * math.cos(t1), cy + R * math.sin(t1), z + h + 1.2), (cx + R * math.cos(t0), cy + R * math.sin(t0), z + h + 1.2)], "cwmartb")
        continue
    if not h:                                                         # 높이가 지도에 없는 건물: 종류와 넓이로 어림 (같은 높이가 줄지어 서지 않게 층수를 흔든다) [36차 채점]
        h = 60 if kind == "apartments" else 14 if kind == "school" else 4 if kind == "roof" else 9 if size < 200 else 13 if size < 600 else 18
        if kind not in ("apartments", "roof"):
            h = 2.95 * max(2, round(h / 2.95 * rnd.uniform(0.7, 1.6)))
    high = h > 30
    color = rnd.choice(("cwapt", "cwapt", "cwaptb", "cwaptc")) if high or kind == "apartments" else "cwbrick" if kind == "school" else rnd.choice(("cwmart", "cwmart", "cwapt", "cwaptb", "cwcity", "cwcity", "cwaptc", "cwbrick", "cwgap"))
    if kind != "roof" and kind != "school":                           # 그림이 있으면 벽은 그림으로: 고층은 아파트, 크거나 높은 저층은 상가·사무, 나머지는 빌라
        pick = ("cwtapt", "cwtapt2")[b["id"] % 2] if high or kind == "apartments" else "cwtoff" if size > 500 or h > 13 else ("cwtlow", "cwtlow2", "cwtlow2")[b["id"] % 3]   # [37차 채점] 같은 외벽이 되풀이되지 않게 두 가지를 섞고, 저층은 회색 위주
        pick = pick if pick in TEX else pick.rstrip("2")
        color = pick if pick in TEX else color
    walls(city, p, z - 14, z + h, color)
    flat_poly(city, p, z + h, "cwroofgray" if high else "cwtroof" if "cwtroof" in TEX and rnd.random() < 0.85 else rnd.choice(("cwroofgray", "cwroofgray", "cwroofgray", "cwrooftop", "cwslab", "cwgap")))   # [36차 채점] 파스텔 지붕이 되풀이되지 않게 회색 위주
    if color not in TEX:
        windows(p, z, max(1, int(h / 2.95)), 2.95, math.hypot(cx - 40, cy) < 750, b["id"] % 3)
    if not high:
        if kind != "roof" and size > 60 and math.hypot(cx - 40, cy) < 600:   # [36차 채점] 옥상의 계단실·물탱크로 지붕 모양을 다르게
            sx_, sy_ = cx + rnd.uniform(-0.25, 0.25) * math.sqrt(size), cy + rnd.uniform(-0.25, 0.25) * math.sqrt(size)
            if inside(p, sx_, sy_):
                a_ = rnd.uniform(0, math.pi)
                city.box((sx_, sy_, z + h + 1.4), (rnd.uniform(3, 5), rnd.uniform(2.5, 4), 2.8), a_, color)
                city.box((sx_, sy_, z + h + 2.85), (5.2, 4.2, 0.15), a_, "cwroofgray")
                if rnd.random() < 0.6:
                    city.box((sx_ + 3.5 * math.cos(a_), sy_ + 3.5 * math.sin(a_), z + h + 1.0), (1.8, 1.8, 2.0), a_, rnd.choice(("cwsign", "cwteal", "cwmartb")))
        continue
    near, look = math.hypot(cx - 40, cy) < 1200, b["id"] % 4
    accent = ("cwroofgray", "cwgap", "cwaptc", "cwroofgray")[look]   # [70회] 파란·청록 세로 띠는 실제 아파트에 없다
    for a, c in zip(p, p[1:] + p[:1]):                                 # 난간벽, 발코니, 세대 사이의 홈과 승강기 탑
        n = math.dist(a, c)
        if n < 4:
            continue
        ux, uy = (c[0] - a[0]) / n, (c[1] - a[1]) / n
        yaw = math.atan2(uy, ux)
        on = lambda u, o, w: (a[0] + ux * u + uy * o, a[1] + uy * u - ux * o, z + w)
        city.box(on(n / 2, 0.05, h + 0.5), (n, 0.3, 1.2), yaw, color)
        if n < 17:
            city.box(on(n / 2, 0.06, h / 2), (n * 0.30, 0.22, h), yaw, accent)
        elif near:
            for k in range(1, int(h / 2.95) if color not in TEX else 0):
                city.box(on(n / 2, 0.16, 2.95 * k), (n * 0.98, 0.42, 0.22), yaw, "cwmart" if look % 2 else color)
            m = max(1, round(n / 13))
            for i in range(m):
                if i:
                    city.box(on(n * i / m, 0.05, h / 2), (1.2, 0.5, h), yaw, "cwgap")
                if i % 2 == 0:
                    city.box(on(n * (i + 0.5) / m, -1.6, (h + 5) / 2), (4.4, 5.0, h + 5), yaw, color)

# 1루 바깥 남서쪽의 옛 마산야구장 [항공 사진: 흰 철골 지붕이 도는 타원]
for s0, s1 in ((-96.0, -14.0), (14.0, 96.0)):                          # 외야 바깥을 도는 밝은 산책로와 좌익 쪽 광장 [위 사진]
    strip(city, C, s0, s1, (24.0, BASE + 0.16), (33.0, BASE + 0.16), "cwwalk", 2.0)
flat_poly(city, [C.at(-96, 33)[:2], C.at(-70, 33)[:2], C.at(-45, 33)[:2], (150.0, -70.0), (160.0, -104.0), (122.0, -118.0), (84.0, -118.0)], BASE + 0.20, "cwwalk")
OX, OY, OA, OB = 92.0, 232.0, 92.0, 84.0                              # 자리와 크기 [어림]
occupy([(OX + OA * math.cos(math.tau * i / 40), OY + OB * math.sin(math.tau * i / 40)) for i in range(40)], "옛 구장", 4)
OZ = max(land(OX + OA * k / 10, OY + OB * m / 10) for k in range(-10, 11) for m in range(-10, 11) if k * k + m * m <= 100)   # 이 자리에서 가장 높은 땅
e = lambda t, f, z: (OX + OA * f * math.cos(t), OY + OB * f * math.sin(t), OZ + z)
HOMEWAY = math.radians(-135)                                          # 홈 뒤 관중석의 방향 [항공 사진]
for i in range(72):
    t0, t1 = math.tau * i / 72, math.tau * (i + 1) / 72
    off = abs((t0 - HOMEWAY + math.pi) % math.tau - math.pi)
    main = off < math.radians(42)
    zt = 17.0 if main else 12.5
    both(city, [e(t0, 0.93, 0), e(t1, 0.93, 0), e(t1, 0.95, zt), e(t0, 0.95, zt)], "cwgap" if i % 4 else "cwdark")     # 안쪽 벽
    for z in ((4.5, 8.5, 12.5, 17.0) if main else (4.5, 8.5, 12.5)):   # 흰 테
        both(city, [e(t0, 1.005, z - 0.5), e(t1, 1.005, z - 0.5), e(t1, 1.005, z + 0.5), e(t0, 1.005, z + 0.5)], "cwold")
        city.quad(e(t0, 0.94, z + 0.5), e(t0, 1.005, z + 0.5), e(t1, 1.005, z + 0.5), e(t1, 0.94, z + 0.5), "cwold")
    if i % 2 == 0:
        city.beam(e(t0, 1.0, 0), e(t0, 1.0, zt), 0.9, "cwold")
        t2 = math.tau * (i + 2) / 72                                   # [38차 채점·항공 사진] 바깥 기둥 사이 흰 철골 X 가새: 층마다 트인 입체감
        for za, zb in ((0.5, 8.0), (8.5, zt - 0.5)):
            city.beam(e(t0, 1.012, za), e(t2, 1.012, zb), 0.28, "cwold")
            city.beam(e(t2, 1.012, za), e(t0, 1.012, zb), 0.28, "cwold")
        city.beam(e(t0 + 0.04, 0.93, zt), e(t0 + 0.04, 0.715, 2.2), 0.5, "cwold")                                       # 좌석 사이 통로
    for k in range(6):                                                 # 관중석 여섯 단
        f0, f1 = 0.94 - 0.038 * k, 0.94 - 0.038 * (k + 1)
        z0, z1 = zt - (zt - 2.0) * k / 6, zt - (zt - 2.0) * (k + 1) / 6
        city.quad(e(t0, f1, z1 + 0.6), e(t0, f0, z1 + 0.9), e(t1, f0, z1 + 0.9), e(t1, f1, z1 + 0.6), "cwseatold" if k != 3 else "cwgap")
        both(city, [e(t0, f0, z1 + 0.9), e(t1, f0, z1 + 0.9), e(t1, f0, z0 + 0.6), e(t0, f0, z0 + 0.6)], "cwgap")
    both(city, [e(t0, 0.712, 0), e(t1, 0.712, 0), e(t1, 0.712, 2.6), e(t0, 0.712, 2.6)], "cwnavy")
    city.quad(e(t0, 0.655, 0.45), e(t0, 0.712, 0.45), e(t1, 0.712, 0.45), e(t1, 0.655, 0.45), "cwtrack")
    if off < math.radians(34):                                         # 흰 천막 지붕: 칸마다 가운데가 솟고 흰 철골 기둥이 바깥에 선다
        tm = (t0 + t1) / 2
        for a, b, h0, h1 in ((t0, tm, 0, 1.6), (tm, t1, 1.6, 0)):
            both(city, [e(a, 0.76, 19.5 + h0), e(b, 0.76, 19.5 + h1), e(b, 1.0, 21.5 + h1), e(a, 1.0, 21.5 + h0)], "cwfabric")
        city.beam(e(t0, 1.03, 0), e(t0, 1.03, 26.0), 0.9, "cwold")
        city.beam(e(t0, 1.03, 26.0), e(t0, 0.78, 19.6), 0.45, "cwold")
        city.beam(e(t0, 0.99, 14.0), e(t0, 1.03, 24.0), 0.45, "cwold")
for i in range(6):                                                    # 조명탑 여섯
    t0 = HOMEWAY + math.radians((48, 88, 135, 225, 272, 312)[i])
    for d in (-0.022, 0.022):
        city.beam(e(t0 + d, 0.97, 0), e(t0 + d * 0.8, 0.96, 34), 0.8, "cwtower2")
    for z in (12, 20, 28):
        city.beam(e(t0 - 0.02, 0.965, z), e(t0 + 0.02, 0.965, z), 0.4, "cwtower2")
    x, y, z = e(t0, 0.955, 36.5)
    city.box((x, y, z), (0.9, 11.0, 6.0), math.atan2(OY - y, OX - x), "cwgap")
x, y, z = e(HOMEWAY + math.pi, 0.99, 18.5)
city.box((x, y, z), (2.0, 26.0, 11.0), HOMEWAY, "cwdark")
grass_ = lambda f, n=48: [(OX + OA * f * math.cos(math.tau * i / n), OY + OB * f * math.sin(math.tau * i / n)) for i in range(n)]
flat_poly(city, grass_(0.66), OZ + 0.40, "lawn")
hx, hy = OX + OA * 0.50 * math.cos(HOMEWAY), OY + OB * 0.50 * math.sin(HOMEWAY)
way = lambda d, r: (hx + r * math.cos(HOMEWAY + math.pi + math.radians(d)), hy + r * math.sin(HOMEWAY + math.pi + math.radians(d)))
flat_poly(city, [way(0, -4)] + [way(d, 44 - abs(d) / 45 * 13) for d in range(-47, 48, 6)], OZ + 0.46, "cwclay")
flat_poly(city, [way(0, 4), way(-40, 22), way(0, 32), way(40, 22)], OZ + 0.50, "lawn")
for d in range(-40, 41, 10):                                          # 깎은 줄무늬
    if d // 10 % 2 == 0:
        flat_poly(city, [way(d, 47), way(d + 8, 47), way(d + 8, 88 - abs(d) * 0.2), way(d, 88 - abs(d) * 0.2)], OZ + 0.45, "cwbank")

WIDE = {"primary": 24, "secondary": 18, "secondary_link": 8, "tertiary": 11, "residential": 7, "unclassified": 7, "service": 5.5, "pedestrian": 6, "footway": 2.6, "path": 2, "steps": 3}
CAR_PICK = [k for k, (_, _, n) in enumerate(carkit.KINDS) for _ in range(n)]
cars, trees = [(x, y, z, yw, CAR_PICK[s % len(CAR_PICK)]) for x, y, z, yw, s in roof_cars], []
in_hole = lambda x, y, g=0: inside(HOLE, x, y)
for i, r in enumerate(MAP["roads"]):
    w = WIDE.get(r["kind"], 5) / 2
    color = "cwplaza" if r["kind"] in ("footway", "pedestrian", "path", "steps") else "cwasphalt"
    lift = 0.10 + 0.002 * (i % 20) + (0.0 if w < 5 else 0.05)
    for part, (p, q) in enumerate(zip(r["p"], r["p"][1:])):
        n = math.dist(p, q)
        if n < 0.5:
            continue
        ux, uy = (q[0] - p[0]) / n, (q[1] - p[1]) / n
        steps = max(1, int(n / 12)) if math.hypot(p[0] - 50, p[1]) < 260 else max(1, int(n / 30))
        for k in range(steps):
            a, b = [(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t) for t in (k / steps, (k + 1) / steps)]
            if any(in_hole(a[0] + (b[0] - a[0]) * t - uy * o, a[1] + (b[1] - a[1]) * t + ux * o) for t in (0, 0.5, 1) for o in (-w, 0, w)):
                continue
            za, zb, e = land(*a) + lift, land(*b) + lift, 0.5
            za, zb = (v + 0.004 * ((part + k) % 3) for v in (za, zb))
            a, b = (a[0] - ux * e, a[1] - uy * e), (b[0] + ux * e, b[1] + uy * e)
            city.quad((a[0] + uy * w, a[1] - ux * w, za), (b[0] + uy * w, b[1] - ux * w, zb), (b[0] - uy * w, b[1] + ux * w, zb), (a[0] - uy * w, a[1] + ux * w, za), color)
            if w >= 2.7:
                occupy([a, b], "길", w - 3)
        if w >= 5 and math.hypot((p[0] + q[0]) / 2, (p[1] + q[1]) / 2) < 420:
            for k in range(int(n / 38)):                               # 차로의 곧은 화살표
                for o, d in ((-0.72, 1), (-0.25, 1), (0.25, -1), (0.72, -1)):
                    x, y = p[0] + ux * (38 * k + 16) - uy * o * w, p[1] + uy * (38 * k + 16) + ux * o * w
                    z_, yaw_ = land(x, y) + lift + 0.03, math.atan2(uy * d, ux * d)
                    city.box((x, y, z_), (3.6, 0.18, 0.03), yaw_, "white")
                    city.box((x + ux * d * 1.9, y + uy * d * 1.9, z_), (0.9, 0.75, 0.03), yaw_ + math.pi / 4, "white")
            for o in (-0.96, 0.96):                                    # 길 가장자리 선
                a, b = (p[0] - uy * o * w, p[1] + ux * o * w), (q[0] - uy * o * w, q[1] + ux * o * w)
                m = max(1, int(n / 12))
                for k in range(m):
                    x, y = a[0] + (b[0] - a[0]) * (k + 0.5) / m, a[1] + (b[1] - a[1]) * (k + 0.5) / m
                    city.box((x, y, land(x, y) + lift + 0.02), (n / m, 0.14, 0.03), math.atan2(uy, ux), "stripe")
        if w >= 5:
            for k in range(int(n / 9)):
                for o in (-w / 2, 0, w / 2):
                    x, y = p[0] + ux * (9 * k + 4) - uy * o, p[1] + uy * (9 * k + 4) + ux * o
                    city.box((x, y, land(x, y) + lift + 0.02), (3.5, 0.16, 0.03), math.atan2(uy, ux), "stripe" if o == 0 else "white")
                if rnd.random() < 0.30:
                    o = rnd.choice((-0.75, -0.28, 0.28, 0.75)) * w
                    x, y = p[0] + ux * 9 * k - uy * o, p[1] + uy * 9 * k + ux * o
                    cars.append((x, y, land(x, y) + lift, math.atan2(uy, ux), rnd.choice(CAR_PICK)))
for k, a in enumerate(MAP["areas"]):
    p = [tuple(q) for q in a["p"]]
    if len(p) < 3 or any(in_hole(*q) for q in p):
        continue
    mx, my = [sum(q[i] for q in p) / len(p) for i in (0, 1)]
    flat_poly(city, p, land(mx, my) + 0.2 + 0.01 * k, {"parking": "cwasphalt", "soccer": "lawn", "tennis": "cwclay", "baseball": "lawn"}.get(a["kind"], "cwclay"))
    occupy(p, "마당")
    if a["kind"] == "parking":
        x0, x1, y0, y1 = min(q[0] for q in p), max(q[0] for q in p), min(q[1] for q in p), max(q[1] for q in p)
        for i in range(int((x1 - x0) / 2.6)):
            for j in range(int((y1 - y0) / 8.0)):
                x, y = x0 + 2.6 * i + 1.3, y0 + 8.0 * j + 3
                if inside(p, x, y) and rnd.random() < 0.6 and math.hypot(x, y) < 700:
                    cars.append((x, y, land(x, y) + 0.22 + 0.01 * k, math.pi / 2, rnd.choice(CAR_PICK)))

LAWNS = [[(118, -104), (102, -101), (72, -107), (44, -96), (46, -103), (70, -112), (118, -112)], [(-72, -20), (-78, 2), (-74, 30), (-90, 24), (-96, -4), (-84, -30)], [(-60, 62), (-38, 80), (-46, 92), (-76, 74)]]   # [위 사진] 풀밭의 자리
for p in LAWNS:
    flat_poly(city, p, max(land(*q) for q in p) + 0.12, "lawn")
BEDS = [[(-64, -62), (-58, -70), (-66, -86), (-78, -78)], [(-84, -46), (-76, -56), (-90, -66), (-97, -56)], [(-98, 34), (-86, 44), (-98, 62), (-112, 50)], [(-70, 52), (-60, 58), (-72, 74), (-82, 66)], [(-108, 8), (-100, 14), (-104, 26), (-116, 20)]]
bushes = []
for p in BEDS:                                                        # 광장의 모난 화단: 밝은 테두리, 마른 풀과 낮은 덤불 [항공 사진]
    z = max(land(*q) for q in p) + 0.35
    flat_poly(city, p, z, "cwdry")
    for a, b in zip(p, p[1:] + p[:1]):
        city.beam((*a, z - 0.1), (*b, z - 0.1), 0.45, "cwwalk")
    xs, ys = [q[0] for q in p], [q[1] for q in p]
    for _ in range(120):
        x, y = rnd.uniform(min(xs), max(xs)), rnd.uniform(min(ys), max(ys))
        if inside(p, x, y):
            bushes.append((x, y, rnd.uniform(0.10, 0.19)))             # 작게 줄인 나무를 덤불로 쓴다
for x, y, yaw, n in ((-93, -24, 1.35, 22), (-104, 70, 0.95, 26), (-84, 84, 0.95, 22), (-70, 104, 0.95, 18)):   # 유리 지붕 정류장과 나가는 길 지붕 [항공 사진]
    z = land(x, y)
    for s in (-1, 1):
        for k in range(5):
            u = (k / 4 - 0.5) * (n - 1)
            city.beam((x + math.cos(yaw) * u - math.sin(yaw) * s * 2, y + math.sin(yaw) * u + math.cos(yaw) * s * 2, z), (x + math.cos(yaw) * u - math.sin(yaw) * s * 2, y + math.sin(yaw) * u + math.cos(yaw) * s * 2, z + 3.4), 0.18, "cwmull")
    city.box((x, y, z + 3.5), (n, 5.6, 0.16), yaw, "cwglass")
    for k in range(9):
        u = (k / 8 - 0.5) * n
        city.box((x + math.cos(yaw) * u, y + math.sin(yaw) * u, z + 3.6), (0.14, 5.8, 0.12), yaw, "cwframe")
for a, b in zip(FRONT[1:], FRONT[2:]):                                 # 바깥벽 앞의 짙은 차로와 흰 가장자리 선 [항공 사진]
    n = math.dist(a, b)
    ox, oy = (b[1] - a[1]) / n, -(b[0] - a[0]) / n
    if ox * (a[0] - 20) + oy * a[1] < 0:
        ox, oy = -ox, -oy
    q = [(a[0] + ox * 0.6, a[1] + oy * 0.6), (b[0] + ox * 0.6, b[1] + oy * 0.6), (b[0] + ox * 9.5, b[1] + oy * 9.5), (a[0] + ox * 9.5, a[1] + oy * 9.5)]
    flat_poly(city, q, max(land(*k) for k in q) + 0.09, "cwasphalt")
    e0, e1 = (a[0] + ox * 9.3, a[1] + oy * 9.3), (b[0] + ox * 9.3, b[1] + oy * 9.3)
    city.box(((e0[0] + e1[0]) / 2, (e0[1] + e1[1]) / 2, land(*e0) + 0.13), (n, 0.25, 0.04), math.atan2(b[1] - a[1], b[0] - a[0]), "white")
for a, b in (((-24.0, 104.4), (0.9, 101.3)), ((0.9, 101.3), (102.5, 86.6))):   # [위 사진, 19·20차 채점] 1루 바깥: 주차 건물과 구장 사이는 버스가 서는 차로
    n = math.dist(a, b)
    ox, oy = (b[1] - a[1]) / n, -(b[0] - a[0]) / n
    if oy > 0:
        ox, oy = -ox, -oy
    q = [(a[0] + ox * 0.3, a[1] + oy * 0.3), (b[0] + ox * 0.3, b[1] + oy * 0.3), (b[0] + ox * 11.0, b[1] + oy * 11.0), (a[0] + ox * 11.0, a[1] + oy * 11.0)]
    flat_poly(city, q, max(land(*k) for k in q) + 0.10, "cwasphalt")
    yaw_ = math.atan2(b[1] - a[1], b[0] - a[0])
    for k in range(int(n / 6)):                                        # 가운데 흰 점선
        f = (k + 0.5) * 6 / n
        c = (a[0] + (b[0] - a[0]) * f + ox * 5.6, a[1] + (b[1] - a[1]) * f + oy * 5.6)
        city.box((*c, land(*c) + 0.14), (3.0, 0.15, 0.03), yaw_, "white")
    for o in (0.6, 10.7):
        e0, e1 = (a[0] + ox * o, a[1] + oy * o), (b[0] + ox * o, b[1] + oy * o)
        city.box(((e0[0] + e1[0]) / 2, (e0[1] + e1[1]) / 2, land(*e0) + 0.14), (n, 0.18, 0.03), yaw_, "white")
# 좌중간 뒤 순환 도로 건너 광장의 동상 [사용자가 준 그림, 2025-03 바로 위 사진에서 자리를 잼: 네모 받침 위의 흰 덩어리]
# 큰 흰 야구공을 뚫고 나오는 파란 픽셀 타자. 멀리서 보는 것이라 상자 몇백 개로만
STATUE = (155.0, -105.0)


def statue():
    sx, sy = STATUE
    z0 = land(sx, sy) + 0.12
    yaw = math.atan2(-sy, 20 - sx) + math.radians(70)                  # 광장 쪽에서 공과 타자가 옆으로 보인다 [그림]
    cu, su = math.cos(yaw), math.sin(yaw)
    at = lambda u, v, z: (sx + cu * u - su * v, sy + su * u + cu * v, z0 + z)
    sq = [(sx + u, sy + v) for u, v in ((-7, -7), (7, -7), (7, 7), (-7, 7))]   # 받침: 짙은 회색 네모 판 [위 사진]
    flat_poly(city, sq, z0 + 0.25, "cwroom")
    for a, b in zip(sq, sq[1:] + sq[:1]):
        both(city, [(*a, z0 - 0.4), (*b, z0 - 0.4), (*b, z0 + 0.25), (*a, z0 + 0.25)], "cwcurb")
    R, cut = 3.8, 1.6                                                  # 공: 앞쪽을 잘라 낸 구
    top = math.acos(-cut / R)
    ball = lambda a, b, r=R: at(-r * math.cos(a), r * math.sin(a) * math.cos(b), R + 0.25 + r * math.sin(a) * math.sin(b))
    for i in range(8):
        a0, a1 = top * i / 8, top * (i + 1) / 8
        for j in range(16):
            b0, b1 = math.tau * j / 16, math.tau * (j + 1) / 16
            city.quad(ball(a0, b0), ball(a0, b1), ball(a1, b1), ball(a1, b0), "cwball")
    for j in range(16):                                                # 잘린 면: 공의 안쪽
        b0, b1 = math.tau * j / 16, math.tau * (j + 1) / 16
        city.quad(at(cut, 0, R + 0.25), ball(top, b1), ball(top, b0), ball(top, (b0 + b1) / 2), "cwballin")
    for j in range(40):                                                # 가장자리를 도는 붉은 실밥
        b = math.tau * j / 40
        x, y, z = ball(top - 0.16, b, R + 0.05)
        city.box((x, y, z), (0.35, 0.22, 0.22), yaw + b, "cwseam")
    vox = lambda u, v, z, s=0.55, c="cwstatueb": city.box(at(u, v, z), (s, s, s), yaw, c)
    def line(p, q, s, c="cwstatueb"):
        n = max(1, round(math.dist(p, q) / (s * 0.8)))
        for k in range(n + 1):
            vox(*[p[i] + (q[i] - p[i]) * k / n for i in range(3)], s, c)
    for side, foot in ((1, (4.6, 1.3, 0.55)), (-1, (2.4, -1.0, 0.55))):  # 벌린 두 다리
        line(foot, (2.5, 0.45 * side, 3.4), 0.75, "cwstatuea")
        vox(foot[0] + 0.3, foot[1], 0.4, 0.9, "cwstatuea")
    for z in (3.6, 4.2, 4.8, 5.4):                                     # 몸통과 공에서 끌려 나오는 줄무늬
        for v in (-0.6, 0.0, 0.6):
            vox(2.2 - 0.05 * (z - 3.6), v, z, 0.75)
            vox(2.75 - 0.05 * (z - 3.6), v * 0.8, z, 0.6)
        for v, n in ((-0.9, 2.2), (0.4, 1.4), (1.0, 3.0)):
            city.box(at(cut + 0.2 + n / 2 - 0.3, v, z + 0.2 * v), (n, 0.35, 0.3), yaw, "cwstatuea")
    vox(2.0, 0.1, 6.3, 1.05)                                           # 머리
    line((2.2, 0.7, 5.6), (3.4, 1.3, 6.4), 0.6)                         # 팔
    line((2.2, -0.7, 5.6), (3.4, 0.9, 6.6), 0.6)
    line((3.5, 1.1, 6.6), (7.6, 2.4, 10.2), 0.55)                       # 하늘로 휘두른 방망이
    for k in range(3):
        vox(7.0 + 0.4 * k, 2.2 + 0.15 * k, 9.6 + 0.35 * k, 0.8)


statue()
sx, sy = 130.0, -85.4                                                  # [위 사진] 동상 옆 마른 풀밭에 선 흰 탑, 높이 약 25 m (그림자와 기울어 보이는 길이로 어림)
sz = land(sx, sy)
flat_poly(city, [(sx + 6 * math.cos(a), sy + 4 * math.sin(a)) for a in [math.tau * i / 12 for i in range(12)]], sz + 0.15, "cwdry")
for i in range(4):
    a0, a1 = math.tau * i / 4 + 0.6, math.tau * (i + 1) / 4 + 0.6
    e = lambda a, r, z: (sx + r * math.cos(a), sy + r * math.sin(a), sz + z)
    city.quad(e(a0, 1.4, 0), e(a1, 1.4, 0), e(a1, 0.25, 25.0), e(a0, 0.25, 25.0), "cwsign")
print("동상", [round(k, 1) for k in STATUE], round(land(*STATUE), 2))
COURT = [(-195.6, 107.0), (-141.6, 200.8), (-75.5, 162.6), (-87.3, 142.3), (-129.5, 68.8)]   # 길 건너 테니스장, 농구장, 붉은 운동 마당 [항공 사진]
cux, cuy = 0.509, 0.861                                              # 긴 쪽 방향
at_ = lambda u, w: (-190.7 + cux * u + cuy * w, 114.0 + cuy * u - cux * w)
cz = max(land(*q) for q in COURT) + 0.55
rect = lambda u0, u1, w0, w1: [at_(u0, w0), at_(u1, w0), at_(u1, w1), at_(u0, w1)]
for (u0, u1, w0, w1), c in (((3, 62, 3, 72), "cwclay"), ((64, 84, 3, 40), "cwcourt"), ((86, 106, 3, 70), "cwclay2"), ((64, 84, 42, 72), "cwcourt")):
    flat_poly(city, rect(u0, u1, w0, w1), cz, c)
def court_line(u0, w0, u1, w1):
    a, b = at_(u0, w0), at_(u1, w1)
    city.box(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, cz + 0.03), (math.dist(a, b), 0.18, 0.03), math.atan2(b[1] - a[1], b[0] - a[0]), "white")
for i in range(3):
    for j in range(2):
        u, w = 8 + 18 * i, 8 + 33 * j
        for du in (0, 1.4, 9.6, 11):
            court_line(u + du, w, u + du, w + 23.8)
        for dw in (0, 5.5, 18.3, 23.8):
            court_line(u, w + dw, u + 11, w + dw)
        a, b = at_(u - 0.8, w + 11.9), at_(u + 11.8, w + 11.9)
        city.box(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, cz + 0.5), (math.dist(a, b), 0.08, 0.9), math.atan2(b[1] - a[1], b[0] - a[0]), "cwgap")
for w0, w1 in ((5, 38), (44, 70)):
    for u in (66, 82):
        court_line(u, w0, u, w1)
    for w in (w0, (w0 + w1) / 2, w1):
        court_line(66, w, 82, w)
for k in range(3):
    x, y = at_(96, 18 + 18 * k)
    city.box((x, y, cz + 2), (9, 7, 4), 1.037, "cwmart")
woods = lambda x, y, z: z > BASE + 30


def ground_quad(x0, y0, x1, y1, color, rough=0.0, lift=0.0):
    e = lambda x, y: (x, y, land(x, y) + lift + (rough * (0.5 + 0.5 * math.sin(x * 0.31 + 1.7 * math.sin(y * 0.17)) * math.sin(y * 0.27 + x * 0.05)) if rough else 0.0))
    city.quad(e(x0, y0), e(x1, y0), e(x1, y1), e(x0, y1), color)


for i in range(len(GROUND) - 1):
    for j in range(len(GROUND) - 1):
        x, y = -HALF + STEP * i, -HALF + STEP * j
        cx, cy = x + STEP / 2, y + STEP / 2
        r, z = math.hypot(cx - 40, cy), land(cx, cy)
        if woods(cx, cy, z):
            n = 4 if r < 1500 else 2
            for a in range(n):
                for b in range(n):
                    u, v, e = x + STEP * a / n, y + STEP * b / n, STEP / n
                    ground_quad(u, v, u + e, v + e, "cwwood" if r < 1500 else "cwfar", 1.2 if r < 1500 else 4.0)
        elif r < 270:                                           # 구장 밑은 비운다
            for a in range(12):
                for b in range(12):
                    u, v = x + 5 * a, y + 5 * b
                    if wet(u + 2.5, v + 2.5):
                        continue
                    if not all(in_hole(u + p, v + q) for p in (0, 5) for q in (0, 5)):
                        green = 152 < u < 190 and 12 < abs(v) < 50
                        ground_quad(u, v, u + 5, v + 5, "lawn" if green else "cwplaza", lift=0.03 if not any(in_hole(u + p, v + q) for p in (0, 5) for q in (0, 5)) else 0.0)
        elif r < 1100:                                                 # 길과 땅이 어긋나 틈이 생기지 않게 잘게 나눈다
            for a in range(4):
                for b in range(4):
                    ground_quad(x + 15 * a, y + 15 * b, x + 15 * a + 15, y + 15 * b + 15, "cwcity", lift=0.03)
        else:
            ground_quad(x, y, x + STEP, y + STEP, "cwsea" if cx > 1500 and -900 < cy < 1400 and z < BASE + 4 else "cwcity", lift=0.03)
Terrain(MAP["terrain"]).draw(city, "cwfar", "cwsea", 4500)                 # 지형 격자 바깥의 먼 산도 실제 지형

ROOFS = ("cwroofgray", "cwroofgray", "cwroofgray", "cwrooftop", "cwcity", "cwslab", "cwgap", "cwroofred")   # [36차 채점] 파스텔 지붕이 되풀이되지 않게 회색 위주
for i in range(-110, 190):                                            # 지도에 빠진 낮은 집들: 좁은 골목을 두고 빽빽하다 [항공 사진]
    for j in range(-150, 150):
        x, y = i * 10 + 5 + rnd.uniform(-0.8, 0.8), j * 10 + 5 + rnd.uniform(-0.8, 0.8)
        r = math.hypot(x - 40, y)
        if (i, j) in taken or r < (238 if x > 60 else 290 if x > -100 else 200) or r > 1600 or land(x, y) > BASE + 25 or rnd.random() > (0.95 if r < 1000 else 0.6):
            continue
        w, l, yaw, h, z = rnd.uniform(7.0, 9.6), rnd.uniform(7.0, 9.6), rnd.choice((0.04, 0.09)), rnd.choice((4, 6, 6, 7, 9, 9, 12)), land(x, y)
        city.box((x, y, z + h / 2 - 1), (w, l, h + 2), yaw, rnd.choice([k for k in ("cwtlow", "cwtlow2", "cwtlow2") if k in TEX]) if "cwtlow" in TEX and rnd.random() < 0.85 else rnd.choice(("cwapt", "cwaptb", "cwgap", "cwbrick", "cwmart", "cwcity", "cwmart")))
        city.box((x, y, z + h + 0.05), (w - 0.5, l - 0.5, 0.14), yaw, "cwtroof" if "cwtroof" in TEX and rnd.random() < 0.85 else rnd.choice(ROOFS))
        if r < 700 and "cwtlow" not in TEX:
            for k in range(int(h / 3)):
                city.box((x, y, z + 1.8 + 3 * k), (w + 0.14, l * 0.66, 1.2), yaw, "window")
            if rnd.random() < 0.4:
                city.box((x + 1.5, y - 1.0, z + h + 1.0), (2.6, 2.4, 2.0), yaw, "cwmart")
        taken[i, j] = "집"


def plant(n, x0, x1, y0, y1, gap, k0=0.7, k1=1.3, ok=lambda x, y: True):
    cell = {}
    for x, y, _ in trees:
        cell.setdefault((int(x // 12), int(y // 12)), []).append((x, y))
    for _ in range(n * 12):
        if n == 0:
            break
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        if not free(x, y) or in_hole(x, y) or not ok(x, y):
            continue
        i, j = int(x // 12), int(y // 12)
        if any((x - a) ** 2 + (y - b) ** 2 < gap * gap for u in (-1, 0, 1) for v in (-1, 0, 1) for a, b in cell.get((i + u, j + v), ())):
            continue
        cell.setdefault((i, j), []).append((x, y))
        trees.append((x, y, rnd.uniform(k0, k1)))
        n -= 1


for side in (-1, 1):                                                  # [전경] 외야 뒤 광장의 나무 띠
    for k in range(24):
        s = side * rnd.uniform(22, 84)
        x, y, _ = C.at(s, rnd.uniform(29, 48))
        if free(x, y):
            trees.append((x, y, rnd.uniform(0.55, 0.95)))
plant(45, 165, 235, -120, 120, 8.0, 0.6, 1.0)
plant(110, -160, 240, -230, 260, 7.0, 0.5, 1.0)
plant(700, -500, 900, -700, 700, 8.0, 0.5, 1.0)
plant(5200, -1500, 300, -1500, 1500, 5.5, 0.8, 1.9, lambda x, y: woods(x, y, land(x, y)))
plant(2600, 300, 2300, -1800, 2000, 9.0, 1.2, 2.2, lambda x, y: woods(x, y, land(x, y)))
for r in MAP["roads"]:                                                # 가로수
    if r["kind"] in ("primary", "secondary", "tertiary"):
        w = WIDE[r["kind"]] / 2 + 3.5
        for p, q in zip(r["p"], r["p"][1:]):
            n = math.dist(p, q)
            for k in range(int(n / 9)):
                for s in (-1, 1):
                    x, y = p[0] + (q[0] - p[0]) * 9 * k / n - (q[1] - p[1]) / n * w * s, p[1] + (q[1] - p[1]) * 9 * k / n + (q[0] - p[0]) / n * w * s
                    if taken.get((int(x // 10), int(y // 10)), "길") == "길" and not in_hole(x, y):
                        trees.append((x, y, rnd.uniform(0.6, 0.95)))

for f, w in ((1.10, 5.0), (1.23, 5.0), (1.30, 5.0)):                    # 옛 구장을 둘러싼 주차장 [항공 사진]
    for i in range(0, 360):
        a = math.tau * i / 230
        if a > math.tau:
            break
        x, y = OX + OA * f * math.cos(a), OY + OB * f * math.sin(a)
        if any(inside([tuple(q) for q in b["p"]], x + dx, y + dy) for b in MAP["buildings"] if b["id"] == PARKING for dx in (-4, 4) for dy in (-4, 4)) or taken.get((int(x // 10), int(y // 10))) in ("건물", "집"):
            continue
        z, yaw = land(x, y), math.atan2(OB * math.sin(a), OA * math.cos(a))
        city.box((x - math.sin(yaw) * 1.3, y + math.cos(yaw) * 1.3, z + 0.14), (5.0, 0.12, 0.03), yaw, "white")
        if rnd.random() < 0.72:
            cars.append((x, y, z + 0.1, yaw + (math.pi if rnd.random() < 0.4 else 0), rnd.choice(CAR_PICK)))
for x, y, yaw, n in ((-118, -32, -0.63, 12), (-104, 4, 1.02, 8), (172, -135, 0.2, 10), (-30, 138, 0.55, 8), (4, 150, 1.57, 6)):   # 건널목
    for k in range(n):
        u = (k - n / 2) * 1.6
        px, py = x - math.sin(yaw) * u, y + math.cos(yaw) * u
        city.box((px, py, land(px, py) + 0.26), (5.0, 0.8, 0.04), yaw, "white")
trees = [t for t in trees if math.dist(t[:2], (-108, 24)) > 15 and math.dist(t[:2], STATUE) > 11] + bushes   # 홈 게이트 앞 시점(KbuPlayerController 의 6번)을 가리지 않게
cars = [c for c in cars if math.hypot(c[0], c[1]) < 1500]               # 더 멀면 보이지 않는다

# 깃대 셋 [2026년 사진]: 좌익 불펜 뒤 광장. 그라운드에서 볼 때 왼쪽부터 방문 구단, 태극기(가장 높다), 홈 구단
ads.flags(shell, field, "Changwon", OUT, [((*C.at(-70.0, 17.0)[:2], ZC), 6.4, None, "1F4FA0"), ((*C.at(-67.0, 17.0)[:2], ZC), 8.3, "korea", "FFFFFF"), ((*C.at(-64.0, 17.0)[:2], ZC), 6.3, 0, "F4F4F0")], width=1.8, yaw=-0.7, metal="steel")

# --- 저장 ---
bpy.ops.wm.read_factory_settings(use_empty=True)
# 밤 불빛 (밤에만 불러온다)
night = None if FAST else nightlights.build("SM_Changwon_Night", kit.COL, city, {"window": 0.32, "cwglass": 0.34}, signs={"cwsign": "nlsignw"},
                                            roads=[(r["p"], WIDE.get(r["kind"], 5)) for r in MAP["roads"]], land=land, lift=0.24)
objects = [m.build() for m in ((shell, field) if FAST else (shell, field, city, night))]
os.makedirs(OUT, exist_ok=True)
if not PREVIEW:
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR",
                                 add_leaf_bones=False, bake_anim=False)
    inl = os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuChangwonSeats.inl")
    with open(inl, "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/changwon.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 ChangwonFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 남색, 1 특별석)\n")
        out.write("constexpr int16 ChangwonRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 ChangwonTrees[][5] = { // x, y (m), 크기 (%), 땅 높이 (10cm), 나무 (사직의 나무 네 가지를 함께 쓴다)\n")
        for x, y, k in trees:
            h, u = land(x, y), random.Random(f"{x:.2f} {y:.2f}").random()
            kind = (2 if u < 0.42 else 0 if u < 0.82 else 1) if h > BASE + 12 else (2 if u < 0.22 else 0 if u < 0.65 else 1)
            out.write(f"\t{{{round(x)}, {round(y)}, {round(k * 100)}, {round(h * 10)}, {kind}}},\n")
        out.write("};\n")
        out.write("constexpr int16 ChangwonCars[][5] = { // x, y, 땅 높이 (10cm), 방향 (도), 차종과 색 (tools/stadium/cars.py 의 KINDS)\n")
        for x, y, z, yaw, k in cars:
            out.write(f"\t{{{round(x * 10)}, {round(y * 10)}, {round(z * 10)}, {round(math.degrees(yaw)) % 360}, {k}}},\n")
        out.write("};\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs), "나무", len(trees), "차", len(cars))
for ob in objects:
    print(ob.name, "면", len(ob.data.polygons), "재질", len(ob.data.materials))
worst = max(abs(math.hypot(*p) - lerp(FENCE, math.degrees(math.atan2(p[1], p[0])))) for p in outfield)
line_off = max(abs(C.inv(*p)[1]) for p in outfield)
print(f"담장 오차 최대 {worst * 100:.2f} cm, 관중석 기준선과의 차이 {line_off * 100:.1f} cm")
assert worst < 0.01

if PREVIEW:
    if FAST:
        trees, cars = [], []
    import mathutils
    kit.COL.update(grass="4F7F35", grassb="466F30", soil="A9694A", seat0="1B2C52", seat1="2A3550", treeleaf="3F6232")
    g, chairs, leaves = Mesh("ground"), Mesh("chairs"), Mesh("leaves")
    for i in range(-10, 10):
        g.quad((-14, i * 8, 0), (123, i * 8, 0), (123, i * 8 + 8, 0), (-14, i * 8 + 8, 0), "grass" if i % 2 else "grassb")
    for c, r, z in (((18.44, 0), 29, 0.008), ((0, 0), 4, 0.04)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if p[0] > abs(p[1]) - 3 or r < 5:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.5, 0, 0.02), (19.4, -17.9, 0.02), (37.3, 0, 0.02), (19.4, 17.9, 0.02), "grass")
    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for i in range(n):
            f = i / max(1, n - 1)
            x, y, z = (p[k] + (q[k] - p[k]) * f for k in range(3))
            chairs.box((x, y, z + 0.45), (0.46, 0.22, 0.75), yaw, f"seat{t}")
    for x, y, k in trees:
        z = land(x, y)
        leaves.box((x, y, z + 4.2 * k), (4.6 * k, 4.6 * k, 5.4 * k), x, "treeleaf")
        leaves.box((x, y, z + 6.4 * k), (3.0 * k, 3.0 * k, 3.4 * k), x + 0.7, "treeleaf")
    for m in (g, chairs, leaves):
        m.build()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces = 16, True, 3
    scene.render.resolution_x, scene.render.resolution_y = (1600, 960) if FAST else (1000, 600)
    scene.view_settings.view_transform = "Standard"
    w = scene.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.62, 0.74, 0.90, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle = 2.4, 0.02
    sun.rotation_euler = (math.radians(42), 0, math.radians(120))
    scene.collection.objects.link(sun)
    for name, alpha in (("net_20242A", 0.05), ("clear_C8D8DC", 0.2), ("cwnet_101215", 0.03)):
        if bpy.data.materials.get(name):
            bpy.data.materials[name].node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = alpha
    cam = scene.camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    cam.data.clip_end, cam.data.sensor_width = 12000, 36
    os.makedirs(PREVIEW, exist_ok=True)
    only = os.environ.get("CHANGWON_SHOTS", "")
    for name, eye, to, lens, shift in (
            ("1_home", (-47.6, 0, 18.9), (100, 0, 18.9), 36 * 554 / 753, -0.11),                # [전경] 2025년 홈 뒤 사진과 같은 카메라
            ("A_photo", (-44.4, 0.19, 14.59), (100, 0.1, 11.0), 23.7, 0),                       # 2026-08-22 홈 뒤 사진과 같은 자리
            ("B_left", (-10, 10, 3), (75, -68, 5), 45, 0),
            ("C_right", (30, -42, 6), (75, 75, 7), 45, 0),                               # 2026-08-22 3루 쪽 사진과 같은 자리
            ("D_center", (20, 0, 8), (122, 0, 4), 40, 0),
            ("E_board", (60, 0, 12), (146, 0, 26), 70, 0),
            ("F_backstop", (12, 2, 1.7), (-15, 0, 1.6), 26, 0),
            ("G_dug3", (8, 6, 1.8), (2, -26, 1.4), 26, 0),
            ("H_dug1", (8, -6, 1.8), (2, 26, 1.4), 26, 0),
            ("I_foul3", (40, -8, 3), (62, -66, 4), 28, 0),
            ("J_foul1", (40, 8, 3), (62, 66, 5), 28, 0),
            ("K_flags", (0, 0, 10), (100, -76, 8), 90, 0),
            ("L_mall", (-20, 30, 14), (44, -80, 15), 60, 0),
            ("M_ground", (-34, 0, 24), (6, 0, 0), 30, 0),
            ("N_back", (215, 20, 12), (146, 0, 24), 40, 0),
            ("O_homesign", (70, 0, 6), (-45, 0, 14), 50, 0),
            ("P_roof3", (-16, -42, 16), (4, -27, 2), 30, 0),
            ("Q_pole", (10, 0, 8), (71.4, 71.4, 16), 60, 0),
            ("R_towers", (10, 0, 14), (122, 0, 14), 38, 0),
            ("S_low3", (30, 0, 2), (30, -45, 1), 24, 0),
            ("T_low1", (30, 0, 2), (30, 45, 1), 24, 0),
            ("U_bigs", (50, 10, 10), (71, 87, 11), 38, 0),
            ("2_top", (53.2, 2.5, 223), (53.3, 2.5, 0), 24, 0),                                # [위 사진]과 같은 자리
            ("d_deck", (75, 70, 55), (20, 112, 9), 30, 0),
            ("3_aerial", (-235, -85, 178), (45, 22, 0), 37, 0),                                  # 건축 사진과 비슷한 자리
            ("4_third", (-14, 50, 19), (29.8, -39.9, 18), 24.3, 0),                                  # 2019년 노을 사진: 1루 쪽 위층에서 3루 끝
            ("5_outfield", (98, 62, 9.5), (-10, -6, 9), 18, 0),                                # 우익수 뒤에서 본 안쪽
            ("6_field", (-12, -2, 1.8), (90, 4, 11), 22, 0),
            ("7_first", (22, -10, 8), (6, 50, 7), 22, 0),
            ("8_pen", (62, -80, 11), (120, -30, 5), 20, 0),
            ("9_board", (60, 0, 9), (146, 0, 28), 30, 0),
            ("a_gate", (-110, 30, 8.2), (-40, 20, 17), 20, 0),
            ("c_statue", (112, -62, 26), (150, -102, 6), 50, 0),
            ("u_gatein", (-44, 6, ZC + 1.6), (0, 0, 0.5), 16, 0),                     # 홈 뒤 출입구(바깥 땅 높이)에서 안쪽: 통로에서 관중석을 따라 그라운드로 내려간다
            ("v_side", (128, 58, SUNK + 1.7), (0, 0, 0), 18, 0),
            ("w_gap", (150, 75, SUNK + 30), (115, 45, SUNK), 18, 0),                      # 외야 바깥 광장(바깥 땅 높이)에서 옆으로 본 굴착 높이 차
            ("k_kart", (-40.8, 50.8, TOP + 75), (-40.7, 50.8, TOP + 3), 30, 0),
            ("l_kart", (-53.0, 43.5, TOP + 1.8), (-27.6, 60.3, TOP + 1.0), 22, 0),
            ("m_kart", (-60, 75, TOP + 16), (-40, 50, TOP), 24, 0),                         # 탑 옥상의 카트장
            ("b_city", (-420, 160, 230), (120, 0, 0), 30, 0)):
        if only and name[0] not in only:
            continue
        cam.location = (eye[0], -eye[1], eye[2])
        cam.rotation_euler = (mathutils.Vector((to[0], -to[1], to[2])) - cam.location).to_track_quat("-Z", "Y").to_euler()
        if name[0] == "2":
            cam.rotation_euler = (0, 0, -math.pi / 2)
        cam.data.lens, cam.data.shift_y = lens, shift
        cam.data.type, cam.data.clip_start, cam.data.clip_end = "PERSP", 0.1, 5000.0
        if name[0] == "s":                                             # 단면: 정사영 카메라의 앞 자르는 면을 홈-중견수 축(y=0)에 둔다
            cam.data.type, cam.data.ortho_scale = "ORTHO", lens
            cam.data.clip_start = math.dist(eye[:2], (eye[0], 0.0))
        scene.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)
        print("미리보기", name)
