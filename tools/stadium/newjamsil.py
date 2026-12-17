"""New잠실: 잠실 임시 야구장(서울올림픽주경기장 개조, 2027~2031) 모형 생성. 근거와 추정값 구분은 docs/22_NEW_JAMSIL_STADIUM.md.

  blender -b --factory-startup --python tools/stadium/newjamsil.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽(남쪽), +y 1루 쪽(서쪽), +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [공표] 보도된 수치, [배치도] 서울시 관중석 설치 계획 그림, [사진] 2026-12-12 드론 사진에서 잰 값(홈~중견수 담장 124m 로 축척), [어림] 공개 자료 없음
"""
import bisect
import json
import math
import os
import random
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 잠실야구장에 없는 색은 이름에 oly 를 붙인다
kit.COL.update(concrete="8C9092", white="D9DCDD", dark="1B1E22", pad="1D3550", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E",
               sign="234B86", step="6F7476", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", tabletop="C9C5BA", dirt="AE7C58", turf="35603C",
               lamp="F4F3E6", yellow="E0A91C", olyroof="1A4C84", olyunder="53687E", olyrim="5E7C93", olygrid="8FA3B5", olyasphalt="4A4D50", olywood="435638", olyfold="DDE3E6", olyrib="C9C7C0", olywall="A9A8A2", olytrack="B4685C", olycourt="4E8C6C",
               olyslab="B9BBB7", olyfence="27406B", olywarn="A98A78", olydome="2F86C4",
               olyclub="3F66A2", olycushion="5E86C2", olyclear="B9CCD4", olypipe="C9A24A", olytable="A97B4C", olydesk="DDE0E2", olycarpet="666C76", olycity="595D5D", olygap="DCE8F0",
               olytruss="E4E7E8", olymark="E4E6E6", olywhite="C6C8C4", olyconc="8B8D8B", olystep="6A6F71", olyseam="9B9D98", olyplant="4A5F38", olypave="5F6366", olypaveb="75797B", olydeck="6F7375")

# --- 치수 (m) ---
CX = 66.0                                             # [사진] 관중석 타원의 중심 (홈에서)
FRONT1, BACK1 = (92.0, 70.0), (107.0, 84.5)           # [사진] 1층 앞·뒤의 반지름 (홈~중견수 방향, 1루~3루 방향)
FRONT2, BACK2 = (109.5, 87.0), (121.0, 101.0)         # [사진·배치도] 2층. 뒤쪽은 지붕에 가려 어림
FRONT3, BACK3 = (112.5, 96.5), (130.0, 121.0)         # [배치도] 3층. 2층 위로 겹친다
ROOF_IN, ROOF_OUT = (113.0, 93.0), (133.0, 130.0)     # [사진] 지붕 구멍과 바깥 (높이에 따른 확대 7 % 를 뺐다)
Z1, H1, N1 = 1.8, 0.33, 18                            # [어림] 앞줄 높이, 한 줄 높이, 줄 수
Z2, H2, N2 = 8.8, 0.42, 16
Z3, H3, N3 = 16.6, 0.56, 20
RIBS = 80                                             # [사진] 바깥 기둥 수 (보이는 쪽에서 세어 둘레로 환산)
FOUL_WALL = [(30.0, 51.9), (0.0, 37.6), (-2.2, 35.6), (-8.6, 28.4), (-13.8, 20.4), (-16.6, 10.5), (-17.4, 0.0)]  # [사진]

pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_new_jamsil")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100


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


outfield = [fence_at(-45 + 90 * i / 96) for i in range(97)]
shell, field, city = Mesh("SM_NewJamsil_Shell"), Mesh("SM_NewJamsil_Field"), Mesh("SM_NewJamsil_City")
runs, seat_count = [], {}


def mix(a, b, f):
    return a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f


def at(axes, deg, z=0.0):
    """타원 위의 점. deg: 0 중견수, 90 1루, 180 홈 뒤 (타원 매개변수 각)"""
    a = math.radians(deg)
    return CX + axes[0] * math.cos(a), axes[1] * math.sin(a), z


def out_yaw(axes, deg):
    """바깥쪽 방향(라디안)"""
    a = math.radians(deg)
    return math.atan2(math.sin(a) / axes[1], math.cos(a) / axes[0])


def param(x, y, axes):
    """점을 지나는 매개변수 각"""
    return math.degrees(math.atan2(y / axes[1], (x - CX) / axes[0]))


def near(d, o):
    return abs((d - o + 180) % 360 - 180)


def inside(x, y, axes):
    return ((x - CX) / axes[0]) ** 2 + (y / axes[1]) ** 2 < 1


def local(axes, deg, z=0.0):
    """(바깥, 왼쪽, 위) 자리를 세계 좌표로 바꾸는 함수와 방향"""
    p, a = at(axes, deg), out_yaw(axes, deg)
    return (lambda o, s, h=0.0: (p[0] + math.cos(a) * o - math.sin(a) * s, p[1] + math.sin(a) * o + math.cos(a) * s, z + h)), a


def val(z, d):
    return z(d) if callable(z) else z


def band(m, axes, z0, z1, color, inward=True, n=160, skip=lambda d: False):
    for i in range(n):
        a, b = 360 * i / n, 360 * (i + 1) / n
        if not skip((a + b) / 2):
            q = [at(axes, b, val(z0, b)), at(axes, a, val(z0, a)), at(axes, a, val(z1, a)), at(axes, b, val(z1, b))]
            m.quad(*(q if inward else q[::-1]), color)


def ring(m, ax0, ax1, z0, z1, color, up=True, n=160, skip=lambda d: False):
    for i in range(n):
        a, b = 360 * i / n, 360 * (i + 1) / n
        if not skip((a + b) / 2):
            q = [at(ax0, a, val(z0, a)), at(ax1, a, val(z1, a)), at(ax1, b, val(z1, b)), at(ax0, b, val(z0, b))]
            m.quad(*(q if up else q[::-1]), color)


def both(m, q, color):
    """양면 판. 두 면을 3cm 띄워 겹친 면의 잡티를 막는다"""
    u, v = [q[2][i] - q[0][i] for i in range(3)], [q[3][i] - q[1][i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    k = 0.015 / (math.hypot(*n) or 1.0)
    m.quad(*[tuple(p[i] + n[i] * k for i in range(3)) for p in q], color)
    m.quad(*[tuple(p[i] - n[i] * k for i in range(3)) for p in q[::-1]], color)


# --- 관중석을 비우는 곳 ---
TUNNELS = [param(-4.0, 46.0, FRONT1), param(150.0, 50.0, FRONT1)]   # [사진·배치도] 차량 통로 둘: 1루 더그아웃 옆, 우중간 뒤
VIP = param(68.0, 70.0, FRONT1)                                      # [사진] 서쪽 본부석 (1루 폴 옆)
OLD_Y = 22.5                                                         # [사진] 남쪽과 홈 뒤 3층의 기존 대형 화면 반너비
STAGES = {s: param(39.0, 65.0 * s, FRONT1) for s in (1, -1)}         # [어림] 응원단상 자리. 공개된 자료가 없다
tunnel = lambda d: any(near(d, t) < 4.6 for t in TUNNELS)
vip = lambda d: near(d, VIP) < 7.5
stage_at = lambda d, k: any(near(d, s) < 4.6 for s in STAGES.values()) and k < 4
board3 = lambda d: abs(at(BACK3, d)[1]) < OLD_Y
home_side = lambda d: near(d, 180)


def stand(key, front, back, z0, rise, rows, blocks, red, skip=lambda d: False, hole=lambda d, k: False, table=lambda d, k: False, n=320):
    """계단식 관중석. red(줄): 붉은 의자의 비율(%). hole(각, 줄): 출입구·단상 자리, table(각, 줄): 테이블석"""
    for k in range(rows):
        a0, a1 = mix(front, back, k / rows), mix(front, back, (k + 1) / rows)
        z = z0 + rise * k
        ring(shell, a0, a1, z, z, "concrete", n=n, skip=skip)
        band(shell, a0, z - (rise if k else 0.5), z, "step", n=n, skip=skip)
        for b in range(blocks):
            lo, hi = 360 * b / blocks, 360 * (b + 1) / blocks
            length = math.dist(at(a0, lo), at(a0, hi))
            m = int((length - 1.25) / 0.50)
            chunk, kind = [], False
            for i in range(m + 1):
                d = lo + (hi - lo) * (0.5 + (i - (m - 1) / 2) * 0.50 / length)
                ok = i < m and not skip(d) and not hole(d, k)
                desk = ok and table(d, k)
                if chunk and (not ok or len(chunk) == 8 or desk != kind):
                    runs.append((chunk[0], chunk[-1], len(chunk), 101 if kind else red(k)))
                    seat_count[key] = seat_count.get(key, 0) + len(chunk)
                    if kind:                                           # 테이블석: 의자 앞의 긴 탁자
                        u, v = chunk[0], chunk[-1]
                        mid, yaw = [(u[j] + v[j]) / 2 for j in range(3)], out_yaw(a0, d)
                        shell.box((mid[0] - math.cos(yaw) * 0.50, mid[1] - math.sin(yaw) * 0.50, z + 0.70), (0.36, math.dist(u, v) + 0.45, 0.05), yaw, "olytable")
                        g = [(mid[0] - math.cos(yaw) * o - math.sin(yaw) * 0.0, mid[1] - math.sin(yaw) * o, z) for o in (0.67, 0.50)]
                        shell.box((*g[0][:2], z + 0.555), (0.035, math.dist(u, v) + 0.45, 0.24), yaw, "olyfence")
                        for e in (-1, 1):                               # 칸막이를 겸한 다리
                            h = e * (math.dist(u, v) / 2 + 0.22)
                            shell.box((g[1][0] - math.sin(yaw) * h, g[1][1] + math.cos(yaw) * h, z + 0.36), (0.34, 0.04, 0.70), yaw, "olydesk")
                    chunk = []
                if ok:
                    chunk.append(at(mix(a0, a1, 0.66), d, z))
                    kind = desk
    lift = lambda v, h: (v[0], v[1], v[2] + h)
    for b in range(blocks):                                            # 통로: 반 계단, 노란 선, 난간
        d = 360 * b / blocks
        if skip(d) or skip(d + 0.4) or skip(d - 0.4):
            continue
        line = []
        for k in range(rows):
            if hole(d, k):
                continue
            a0, a1 = mix(front, back, k / rows), mix(front, back, (k + 1) / rows)
            z, yaw = z0 + rise * k, out_yaw(a0, d)
            if k + 1 < rows:
                shell.box(at(mix(a0, a1, 0.76), d, z + rise / 4), (math.dist(at(a0, d), at(a1, d)) * 0.48, 1.0, rise / 2), yaw, "concrete")
            shell.box(at(mix(a0, a1, 0.04), d, z + 0.004), (0.05, 1.0, 0.008), yaw, "stripe")
            line.append(at(mix(a0, a1, 0.3), d, z))
        for i in range(0, len(line) - 1, 4):
            p, q = line[i], line[min(i + 4, len(line) - 1)]
            shell.beam(p, lift(p, 0.95), 0.05, "white")
            shell.beam(lift(p, 0.95), lift(q, 0.95), 0.05, "white")


# 1층은 흰 의자 바탕에 붉은 의자가 드문드문, 위로 갈수록 붉다 [사진]. 블록 수도 사진의 통로 간격에서 잰 값
BLOCKS = 40
table1 = lambda d, k: home_side(d) < 24 and k % 2 == 1                # [사진] 홈 뒤 1층은 의자를 걷고 다시 짓는 중. 테이블석은 어림
drop1 = lambda d, k: stage_at(d, k) or (home_side(d) < 24 and k % 2 == 0)
DOORS = [360 * (b + 0.5) / BLOCKS for b in range(BLOCKS)]             # [사진] 2·3층 출입구: 블록마다 하나
door = lambda d, half: min(near(d, o) for o in DOORS) < half
stand("1층", FRONT1, BACK1, Z1, H1, N1, BLOCKS, lambda k: 14 + k, lambda d: tunnel(d) or vip(d), drop1, table1)
stand("2층", FRONT2, BACK2, Z2, H2, N2, BLOCKS, lambda k: 48 + k, hole=lambda d, k: k < 4 and door(d, 1.05))
stand("3층", FRONT3, BACK3, Z3, H3, N3, BLOCKS, lambda k: min(97, 78 + 2 * k), board3, lambda d, k: 5 <= k < 9 and door(d, 0.95))
for d in [t + s * 4.6 for t in TUNNELS for s in (1, -1)] + [VIP - 7.5, VIP + 7.5]:   # 1층이 끊긴 곳의 옆벽
    for k in range(N1):
        a0, a1, z = mix(FRONT1, BACK1, k / N1), mix(FRONT1, BACK1, (k + 1) / N1), Z1 + H1 * k + 0.9
        both(shell, [at(a0, d), at(a1, d), at(a1, d, z), at(a0, d, z)], "white")


def doorway(front, back, rows, k0, z0, rise, d, wing):
    """관중석을 파낸 출입구: 옆벽, 위 덮개, 어두운 문"""
    a0, a1 = mix(front, back, k0 / rows), mix(front, back, (k0 + 4) / rows)
    depth = math.dist(at(a0, d), at(a1, d))
    f, a = local(a0, d, z0 + rise * k0)
    top = rise * 4 + 0.9
    for s in (-1, 1):
        shell.box(f(depth / 2, wing * s, top / 2 - 0.2), (depth, 0.28, top + 0.4), a, "white")
    shell.box(f(depth * 0.62, 0, top + 0.05), (depth * 0.86, 2 * wing + 0.5, 0.28), a, "white")
    shell.box(f(depth * 0.7, 0, top / 2), (0.2, 2 * wing, top), a, "dark")
    shell.box(f(depth * 0.17, 0, top - 0.25), (0.06, 1.0, 0.30), a, "exit")
    for s in (-1, 1):                                                 # [사진] 출입구 옆의 흰 손잡이
        shell.beam(f(0.1, (wing + 0.35) * s, 0.9), f(depth * 0.9, (wing + 0.35) * s, rise * 4 + 0.9), 0.06, "white")
        for e in (0.1, 0.5, 0.9):
            shell.beam(f(depth * e, (wing + 0.35) * s, rise * 4 * e), f(depth * e, (wing + 0.35) * s, rise * 4 * e + 0.9), 0.05, "white")


for d in DOORS:
    doorway(FRONT2, BACK2, N2, 0, Z2, H2, d, 1.25)
    if not board3(d):
        doorway(FRONT3, BACK3, N3, 5, Z3, H3, d, 1.25)

# 앞벽·통로·난간벽
gap2 = lambda d: door(d, 0.7)
z1top = Z1 + H1 * (N1 - 1)
band(shell, mix(FRONT1, BACK1, -0.02), 0.0, Z1 + 0.55, "olyfence", n=240, skip=tunnel)                              # [사진] 1층 앞의 파란 벽
ring(shell, mix(FRONT1, BACK1, -0.02), FRONT1, Z1 + 0.55, Z1 + 0.55, "white", n=240, skip=tunnel)
ring(shell, BACK1, FRONT2, z1top, z1top, "concrete")                                             # 1층과 2층 사이 통로
band(shell, mix(FRONT2, BACK2, -0.015), z1top, Z2 + 0.75, "white", skip=gap2, n=360)
ring(shell, mix(FRONT2, BACK2, -0.015), mix(FRONT2, BACK2, 0.02), Z2 + 0.75, Z2 + 0.75, "white", n=360, skip=gap2)
band(shell, BACK2, Z2, lambda d: 21.1 - 3.4 * math.sin(math.radians(d)) ** 2, "dark", n=240)                                                      # 2층 뒷벽 (3층 밑)
lip = mix(FRONT3, BACK3, -0.02)
band(shell, lip, Z3 - 1.1, Z3 + 0.65, "white", n=240)                                             # [사진] 3층 앞의 흰 난간벽
ring(shell, lip, FRONT3, Z3 + 0.65, Z3 + 0.65, "white", n=240)
for i in range(240):                                                 # [사진] 난간벽 위의 흰 손잡이
    u, v = at(mix(lip, FRONT3, 0.5), 1.5 * i, Z3 + 1.05), at(mix(lip, FRONT3, 0.5), 1.5 * i + 1.5, Z3 + 1.05)
    shell.beam(u, v, 0.06, "white")
    shell.beam((*u[:2], Z3 + 0.65), u, 0.05, "white")
band(shell, FRONT3, Z3 - 0.5, Z3 + 0.65, "white", False, n=240)
ring(shell, lip, BACK3, Z3 - 1.1, Z3 + H3 * N3 - 1.2, "olywall", False)                           # 3층 바닥 밑면
band(shell, BACK3, Z3 + H3 * (N3 - 1), 28.6, "olywall")
band(shell, mix(FRONT3, BACK3, 1.03), 28.4, 29.5, "olygap", n=240)                                # [사진] 뒷벽과 지붕 사이로 하늘빛이 드는 틈
band(shell, BACK3, 29.4, lambda d: 30.5 + 4.0 * math.sin(math.radians(d)) ** 2, "dark", n=240)
ring(shell, FRONT1, (122.0, 119.0), 0.03, 0.03, "concrete")                                       # 관중석 밑 바닥
for t in TUNNELS:                                                     # 차량 통로: 바닥, 2층 밑 어두운 입구, 천장 보
    f, a = local(BACK1, t)
    shell.box(f(-7.5, 0, 0.04), (24.0, 12.6, 0.08), a, "olyslab")
    shell.box(f(2.6, 0, 3.6), (0.3, 13.0, 7.2), a, "black")
    shell.box(f(1.4, 0, 7.5), (3.4, 13.4, 1.0), a, "white")
    for s in (-5.8, 5.8):
        shell.box(f(1.0, s, 3.5), (0.8, 0.8, 7.0), a, "white")

f, a = local(FRONT1, VIP)                                             # 본부석: 흰 벽으로 나눈 넓은 자리 [사진]. 안쪽 꾸밈은 어림
for k in range(6):
    shell.box(f(1.4 + 2.4 * k, 0, 0.9 + 0.45 * k), (2.4, 17.6, 1.8 + 0.9 * k), a, "white")
    for i in (-3, -2, -1, 1, 2, 3):
        runs.append((f(1.5 + 2.4 * k, 2.4 * i - 0.6, 1.8 + 0.9 * k), f(1.5 + 2.4 * k, 2.4 * i + 0.6, 1.8 + 0.9 * k), 3, 101))
        seat_count["본부석"] = seat_count.get("본부석", 0) + 3
shell.box(f(0.1, 0, 1.9), (0.14, 10.0, 0.9), a, "sign")
shell.text("본부석", f(-0.02, 0, 1.9), a + math.pi, 0.7, "olymark")


# --- 담장 ---
def fence(p, q, h, color, top=None, thick=0.3):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * thick, -dx / n * thick
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top or color)


for p, q in zip(outfield, outfield[1:]):
    fence(p, q, WALL_H, "olyfence", "yellow")
side = [outfield[-1]] + FOUL_WALL
for k, (p, q) in enumerate(zip(side, side[1:])):
    h = 1.6 if k < 2 else 1.15
    fence(p, q, h, "olyfence")
    fence((q[0], -q[1]), (p[0], -p[1]), h, "olyfence")


def floor(line, color, f0, f1, z=0.06):
    """담장 선과 1층 앞벽 사이의 바닥"""
    edge = lambda p: at(FRONT1, param(*p, FRONT1))
    lay = lambda p, f: (p[0] + (edge(p)[0] - p[0]) * f, p[1] + (edge(p)[1] - p[1]) * f, z)
    for p, q in zip(line, line[1:]):
        g = [lay(p, f0), lay(p, f1), lay(q, f1), lay(q, f0)]
        area = sum(g[i][0] * g[(i + 1) % 4][1] - g[(i + 1) % 4][0] * g[i][1] for i in range(4))
        shell.quad(*(g if area > 0 else g[::-1]), color)


for f0, f1, c in ((0.0, 0.42, "olyslab"), (0.42, 0.78, "olytrack"), (0.78, 1.0, "olycourt")):      # [사진] 외야 담장 뒤: 흰 작업 바닥, 남은 붉은 트랙, 초록 바닥
    floor(outfield, c, f0, f1)
for s in (1, -1):
    for p, q in zip(side, side[1:]):
        floor([(p[0] + (q[0] - p[0]) * i / 8, (p[1] + (q[1] - p[1]) * i / 8) * s) for i in range(9)], "olyslab", 0.0, 1.0)

# --- 파울 지역 담장 뒤: 이벤트석과 불펜 [배치도·사진] ---
P0, END = FOUL_WALL[1], outfield[-1]
LEN = math.dist(P0, END)
BULL = (5.5, 30.0, 3.4, 10.2)                                        # [사진] 담장을 따라 24.5m, 폭 6.8m 로 파인 네모. 불펜으로 본다 (이름은 보도에 없다)
for s in (1, -1):
    ux, uy = (END[0] - P0[0]) / LEN, (END[1] - P0[1]) / LEN * s
    ox, oy = -uy * s, ux * s
    yaw, back_yaw = math.atan2(uy, ux), math.atan2(-oy, -ox)
    KU = (30.0 - P0[0]) * abs(ux) + (51.9 - P0[1]) * abs(uy)           # 담장이 꺾이는 자리와, 곧은 선에서 벗어난 만큼
    KO = (51.9 - P0[1]) * abs(ux) - (30.0 - P0[0]) * abs(uy)
    bulge = lambda u: KO * max(0.0, min(u / KU, (LEN - u) / (LEN - KU)))
    spot = lambda u, o, z: (P0[0] + ux * u + ox * (o + bulge(u)), P0[1] * s + uy * u + oy * (o + bulge(u)), z)

    def room(u):
        """담장에서 1층 앞벽까지의 너비"""
        o = 0.0
        while inside(*spot(u, o, 0)[:2], mix(FRONT1, BACK1, -0.03)) and o < 25:
            o += 0.25
        return o

    wide = [room(0.5 * i) for i in range(int(LEN * 2) + 2)]
    free = lambda u, o: 1.0 < u < LEN - 3 and wide[int(u * 2)] > o + 1.2 and not (BULL[0] - 0.8 < u < BULL[1] + 0.8 and o > BULL[2] - 1.4) and not (s > 0 and u < 4)
    for k in range(7):                                               # 담장에 나란한 계단. 줄 수는 어림
        o0, z = 0.35 + 1.05 * k, 1.0 + 0.30 * k
        for i in range(70):
            if free(1.5 + i, o0):
                shell.box(spot(1.5 + i, o0 + 0.52, z / 2), (1.0, 1.05, z), yaw, "olyslab")
        chunk = []
        for i in range(140):
            u = 2.2 + 0.52 * i
            ok = u < LEN - 4 and free(u - 0.6, o0) and free(u + 0.6, o0) and i % 15 not in (0, 1)
            if chunk and (not ok or len(chunk) == 8):
                runs.append((chunk[0], chunk[-1], len(chunk), 100))
                seat_count["이벤트석"] = seat_count.get("이벤트석", 0) + len(chunk)
                chunk = []
            if ok:
                chunk.append(spot(u, o0 + 0.68, z))
    mu, mo = (BULL[0] + BULL[1]) / 2, (BULL[2] + BULL[3]) / 2
    shell.box(spot(mu, mo, 0.06), (BULL[1] - BULL[0], BULL[3] - BULL[2], 0.08), yaw, "turf")       # 투구 자리 둘: 18.44m
    for o in (BULL[2], BULL[3]):
        shell.box(spot(mu, o, 1.0), (BULL[1] - BULL[0] + 0.4, 0.3, 2.0), yaw, "olyfence")
    for u in (BULL[0], BULL[1]):
        shell.box(spot(u, mo, 1.0), (0.3, BULL[3] - BULL[2], 2.0), yaw, "olyfence")
    for o in (mo - 1.6, mo + 1.6):
        shell.box(spot(BULL[1] - 3.0, o, 0.14), (2.8, 1.8, 0.16), yaw, "dirt")
        shell.box(spot(BULL[1] - 3.0, o, 0.23), (0.15, 0.61, 0.04), yaw, "white")
        shell.box(spot(BULL[1] - 21.44, o, 0.11), (1.8, 1.9, 0.04), yaw, "dirt")
        shell.box(spot(BULL[1] - 21.44, o, 0.14), (0.43, 0.43, 0.03), yaw, "white")
    shell.box(spot(mu + 4, BULL[3] - 0.6, 0.45), (5.0, 0.45, 0.08), yaw, "bench")
    shell.text("불펜", spot(mu, BULL[3] - 0.2, 1.3), back_yaw, 0.9, "olymark")
    for k in range(9):
        u = BULL[0] + (BULL[1] - BULL[0]) * k / 8
        shell.beam(spot(u, BULL[2], 2.0), spot(u, BULL[2], 3.6), 0.07, "rail")
    shell.beam(spot(BULL[0], BULL[2], 3.6), spot(BULL[1], BULL[2], 3.6), 0.06, "rail")
    shell.quad(spot(BULL[0], BULL[2], 2.0), spot(BULL[1], BULL[2], 2.0), spot(BULL[1], BULL[2], 3.6), spot(BULL[0], BULL[2], 3.6), "net")

    # 더그아웃: 홈 뒤 담장 곡선을 따라 약 19m [사진]. 1루 두산, 3루 LG [공표: 구단 공간 배분]
    g0, g1 = (-2.2, 35.6 * s), (-13.8, 20.4 * s)
    glen = math.dist(g0, g1)
    gx, gy = (g1[0] - g0[0]) / glen, (g1[1] - g0[1]) / glen
    nx, ny = (gy, -gx) if gy * g0[0] - gx * g0[1] > 0 else (-gy, gx)  # 그라운드 바깥
    gyaw, inward, c = math.atan2(gy, gx), math.atan2(-ny, -nx), glen / 2
    dug = lambda u, o, z: (g0[0] + gx * u + nx * (o + 1.6), g0[1] + gy * u + ny * (o + 1.6), z)      # 담장이 곡선이라 1.6m 물린다
    shell.box(dug(c, 3.35, 2.75), (glen - 0.6, 6.2, 0.20), gyaw, "steel")
    shell.box(dug(c, 0.25, 2.30), (glen - 0.6, 0.16, 0.80), gyaw, "sign")
    shell.text("1루 더그아웃" if s > 0 else "3루 더그아웃", dug(c, 0.14, 2.30), inward, 0.48, "olymark")
    shell.box(dug(c, 6.0, 1.3), (glen - 0.6, 0.2, 2.6), gyaw, "pad")
    shell.box(dug(c, 3.1, 0.06), (glen - 0.6, 6.0, 0.08), gyaw, "concrete")
    for u in (0.4, glen - 0.4):
        shell.box(dug(u, 3.1, 1.3), (0.3, 6.0, 2.6), gyaw, "concrete")
    for o, h in ((4.8, 0.45), (3.4, 0.32)):
        shell.box(dug(c, o, h), (glen - 3.0, 0.45, 0.08), gyaw, "bench")
        shell.box(dug(c, o + 0.24, h + 0.35), (glen - 3.0, 0.06, 0.40), gyaw, "bench")
    for k in range(10):
        u = 1.2 + (glen - 2.4) * k / 9
        shell.beam(dug(u, 0.45, 0), dug(u, 0.45, 2.45), 0.08, "steel")
    for u in (2.0, c, glen - 2.0):                                   # [사진] 그라운드로 오르는 계단 세 곳
        shell.box(dug(u, 0.9, 0.14), (1.5, 0.5, 0.24), gyaw, "stripe")
    shell.box(dug(glen - 3.0, 5.86, 1.05), (1.1, 0.06, 2.1), gyaw, "black")

    # 응원단상 [어림: 자리와 크기 모두 공개 자료 없음. 1·3루 1층 앞, 이벤트석 뒤에 둔다]
    f, a = local(FRONT1, STAGES[s], Z1 + 2.7)                         # 앞의 이벤트석 너머로 보이게 높인다
    shell.box(f(1.4, 0, -2.25), (4.2, 10.5, 4.5), a, "white")
    shell.box(f(1.4, 0, 0.02), (4.0, 10.3, 0.06), a, "olyslab")
    shell.box(f(-0.74, 0, -0.75), (0.08, 8.6, 1.0), a, "sign")
    shell.text("1루 응원단상" if s > 0 else "3루 응원단상", f(-0.80, 0, -0.75), a + math.pi, 0.75, "olymark")
    for k in range(9):
        shell.beam(f(-0.5, -4.8 + 1.2 * k, 0), f(-0.5, -4.8 + 1.2 * k, 0.6), 0.05, "rail")
    shell.beam(f(-0.5, -4.8, 0.6), f(-0.5, 4.8, 0.6), 0.05, "rail")
    for w in (-4.6, 4.6):
        for h in (0.5, 1.4):
            shell.box(f(1.6, w, h), (0.85, 0.85, 0.85), a, "black")
    shell.box(f(2.4, 2.6, 0.4), (0.7, 1.8, 0.8), a, "dark")
    for w in (-2.8, -1.8):
        shell.box(f(2.4, w, 0.42), (0.75, 0.75, 0.84), a, "olytrack")
        shell.box(f(2.4, w, 0.86), (0.66, 0.66, 0.04), a, "white")

def club_chair(p, yaw):
    """등받이가 뒤로 눕고 모서리가 둥근 넓은 쿠션 의자. yaw 는 앉아서 보는 방향"""
    c, n = math.cos(yaw), math.sin(yaw)
    to = lambda f, w, h: (p[0] + c * f - n * w, p[1] + n * f + c * w, p[2] + h)

    def slab(line, half, color):
        """옆모습 line(앞뒤, 높이)을 좌우로 늘인 덩어리. 옆 모서리를 4cm 깎는다"""
        mid = [sum(q[i] for q in line) / len(line) for i in (0, 1)]
        tight = [(mid[0] + (q[0] - mid[0]) * 0.86, mid[1] + (q[1] - mid[1]) * 0.86) for q in line]
        rings = [[to(q[0], w, q[1]) for q in l] for l, w in ((tight, -half), (line, -half + 0.04), (line, half - 0.04), (tight, half))]
        k = len(line)
        for u, v in zip(rings, rings[1:]):
            for i in range(k):
                j = (i + 1) % k
                shell.quad(u[i], v[i], v[j], u[j], color)
        for i in range(1, k - 1):
            shell.quad(rings[0][0], rings[0][i], rings[0][i + 1], rings[0][0], color)
            shell.quad(rings[3][0], rings[3][i + 1], rings[3][i], rings[3][0], color)

    slab([(0.28, 0.36), (0.31, 0.41), (0.28, 0.47), (0.10, 0.49), (-0.20, 0.45), (-0.22, 0.34)][::-1], 0.25, "olycushion")
    slab([(-0.16, 0.42), (-0.22, 0.75), (-0.31, 1.04), (-0.37, 1.06), (-0.41, 1.02), (-0.36, 0.72), (-0.30, 0.40)][::-1], 0.26, "olyclub")
    slab([(-0.175, 0.80), (-0.235, 1.00), (-0.30, 1.02), (-0.24, 0.80)][::-1], 0.17, "olycushion")      # 머리받침
    for w in (-0.29, 0.29):
        shell.box(to(0.02, w, 0.60), (0.46, 0.07, 0.05), yaw, "dark")
        shell.box(to(-0.02, w, 0.30), (0.40, 0.05, 0.58), yaw, "olyclub")
    shell.box(to(0.0, 0, 0.17), (0.34, 0.46, 0.34), yaw, "dark")


arc = lambda y, o: (-17.5 - o + (y / 20.4) ** 2 * 3.7, y)             # 홈 뒤 프리미엄석: 두 더그아웃 사이 [배치도: 이벤트석]. 의자 모양과 꾸밈은 어림
facing = lambda y: math.atan2(-y, 62.0)
ROW, LIFT = 1.30, 0.36
for k in range(4):
    z = 0.62 + LIFT * k
    for i in range(34):
        y0, y1 = -17 + i, -16 + i
        g = [(*arc(y, 0.35 + ROW * (k + e)), z) for y, e in ((y0, 0), (y0, 1), (y1, 1), (y1, 0))]
        shell.quad(*(g if (g[1][0] - g[0][0]) * (g[2][1] - g[1][1]) > 0 else g[::-1]), "olycarpet")
        (xa, ya), (xb, yb) = arc(y0, 0.35 + ROW * k), arc(y1, 0.35 + ROW * k)
        shell.quad((xb, yb, 0 if k == 0 else z - LIFT), (xb, yb, z), (xa, ya, z), (xa, ya, 0 if k == 0 else z - LIFT), "olyclub")
        shell.beam((xa + 0.012, ya, z - 0.03), (xb + 0.012, yb, z - 0.03), 0.035, "olypipe")          # 단 끝의 금색 선
    for b in range(5):
        mid = (b - 2) * 6.5
        for pair in range(3):
            for e in (-0.34, 0.34):
                y = mid + (pair - 1) * 1.74 + e
                club_chair((*arc(y, 0.35 + ROW * k + 0.80), z), facing(y))
                seat_count["홈 뒤 프리미엄석"] = seat_count.get("홈 뒤 프리미엄석", 0) + 1
            if pair < 2:                                              # 두 자리마다 작은 탁자
                y = mid + (pair - 0.5) * 1.74
                x = arc(y, 0.35 + ROW * k + 0.66)[0]
                shell.box((x, y, z + 0.60), (0.46, 0.30, 0.04), facing(y), "olytable")
                shell.box((x, y, z + 0.29), (0.07, 0.07, 0.58), facing(y), "dark")
    for b in range(4):                                                # 통로: 반 계단과 노란 선
        y = (b - 1.5) * 6.5
        x = arc(y, 0.35 + ROW * k)[0]
        if k:
            shell.box((x + 0.20, y, z - LIFT * 0.75), (0.40, 1.15, LIFT / 2), 0, "olycarpet")
            shell.box((x + 0.385, y, z - LIFT / 2 + 0.005), (0.04, 1.15, 0.012), 0, "stripe")
        shell.box((x - 0.03, y, z + 0.006), (0.05, 1.15, 0.012), 0, "stripe")
for s in (1, -1):                                                    # 양 끝: 흰 옆벽, 유리 난간, 금속 손잡이
    for k in range(4):
        z = 0.62 + LIFT * k
        p, q = arc(17.0 * s, 0.35 + ROW * k), arc(17.0 * s, 0.35 + ROW * (k + 1))
        both(shell, [(*p, 0), (*q, 0), (*q, z + 0.10), (*p, z + 0.10)], "olydesk")
        both(shell, [(*p, z + 0.14), (*q, z + 0.14), (*q, z + 0.92), (*p, z + 0.92)], "olyclear")
        shell.beam((*p, z + 0.95), (*q, z + 0.95), 0.05, "steel")
        shell.beam((*p, z), (*p, z + 0.95), 0.05, "steel")
rear = 0.35 + ROW * 4
for i in range(34):                                                  # 뒤쪽 유리 벽과 위쪽 손잡이
    p, q = arc(-17 + i, rear), arc(-16 + i, rear)
    z = 0.62 + LIFT * 3
    shell.quad((*q, 0), (*p, 0), (*p, z + 0.1), (*q, z + 0.1), "olyclub")
    both(shell, [(*p, z + 0.14), (*q, z + 0.14), (*q, z + 1.02), (*p, z + 1.02)], "olyclear")
    shell.beam((*p, z + 1.05), (*q, z + 1.05), 0.05, "steel")
    if i % 2 == 0:
        shell.beam((*p, z), (*p, z + 1.05), 0.04, "steel")

# 포수 뒤 담장: 쿠션 이음매, 흰 윗단, 금색 선, 글자
pads = [(-13.8, -20.4), (-16.6, -10.5), (-17.4, 0.0), (-16.6, 10.5), (-13.8, 20.4)]
for p, q in zip(pads, pads[1:]):
    n = math.hypot(q[0] - p[0], q[1] - p[1])
    a = math.atan2(-(q[0] - p[0]), q[1] - p[1])                      # 그라운드 쪽
    c = lambda e, o: (p[0] + (q[0] - p[0]) * e + math.cos(a) * o, p[1] + (q[1] - p[1]) * e + math.sin(a) * o)
    for k in range(int(n / 1.5) + 1):
        e = min(1.0, k * 1.5 / n)
        shell.beam((*c(e, 0.012), 0.04), (*c(e, 0.012), 1.10), 0.03, "olyclub")
    shell.box((*c(0.5, -0.12), 1.19), (0.44, n + 0.06, 0.09), a, "olydesk")
    shell.box((*c(0.5, 0.012), 1.03), (0.02, n, 0.035), a, "olypipe")
    for e, word in ((0.28, "KBO LEAGUE"), (0.72, "JAMSIL")):
        shell.text(word, (*c(e, 0.03), 0.56), a, 0.58, "olymark")

net = [(52.0, 60.8)] + FOUL_WALL                                      # 보호 그물 [어림]
net += [(x, -y) for x, y in net[-2::-1]]
for p, q in zip(net, net[1:]):
    both(shell, [(p[0] - 0.2, p[1], 1.15), (q[0] - 0.2, q[1], 1.15), (q[0] - 0.2, q[1], 11.0), (p[0] - 0.2, p[1], 11.0)], "net")
    shell.beam((p[0] - 0.2, p[1], 11.0), (q[0] - 0.2, q[1], 11.0), 0.04, "net")
for x, y in net:
    if abs(y) > 25:
        shell.beam((x - 0.2, y * 1.01, 0), (x - 0.2, y * 1.01, 11.2), 0.20, "dark")

# --- 외야 담장 뒤: 특별석, 전광판, 성화대 ---
for s in (1, -1):                                                    # 외야특별석: 담장을 따라 초승달 모양 [배치도]. 줄 수는 어림
    for k in range(4):
        z = WALL_H - 0.75 + 0.32 * k
        low = z - 0.32 if k else 0.0
        for i in range(48):
            a0, a1 = s * (9.5 + 32.0 * i / 48), s * (9.5 + 32.0 * (i + 1) / 48)
            p0, p1 = fence_at(a0, 0.5 + k), fence_at(a1, 0.5 + k)
            q0, q1 = fence_at(a0, 1.5 + k), fence_at(a1, 1.5 + k)
            top = [(*p0, z), (*q0, z), (*q1, z), (*p1, z)]
            shell.quad(*(top if s > 0 else top[::-1]), "olyslab")
            face = [(*p1, low), (*p0, low), (*p0, z), (*p1, z)]
            shell.quad(*(face if s > 0 else face[::-1]), "step")
            if k == 3:
                both(shell, [(*q0, 0), (*q1, 0), (*q1, z + 1.0), (*q0, z + 1.0)], "white")
        for b in range(12):
            cen = 9.5 + 32.0 * (b + 0.5) / 12
            pts = [fence_at(s * (cen + (i - 3.5) * 0.235), 1.15 + k) for i in (0, 7)]
            runs.append(((*pts[0], z), (*pts[1], z), 8, 100))
            seat_count["외야특별석"] = seat_count.get("외야특별석", 0) + 8

BX, BOARD_W, BOARD_H, BOARD_Z = 139.0, 20.0, 7.32, 5.4                # [사진] 자리와 너비. 아래 끝 높이는 조립 중이라 어림
shell.box((BX + 0.9, 0, BOARD_Z + BOARD_H / 2 + 0.7), (1.4, BOARD_W + 0.9, BOARD_H + 2.4), 0, "black")
shell.box((BX + 0.16, 0, BOARD_Z + BOARD_H + 0.95), (0.10, BOARD_W, 1.3), 0, "sign")
shell.text("잠실야구장  JAMSIL", (BX + 0.08, 0, BOARD_Z + BOARD_H + 0.95), math.pi, 0.9, "olymark")
for y in (-9.0, -3.0, 3.0, 9.0):
    shell.beam((BX + 0.9, y, 0), (BX + 0.9, y, BOARD_Z), 0.32, "dark")
    shell.beam((BX + 3.6, y, 0), (BX + 3.6, y, BOARD_Z + BOARD_H), 0.32, "dark")
    for k in range(4):
        shell.beam((BX + (1.6 if k % 2 else 3.6), y, 3.1 * k), (BX + (3.6 if k % 2 else 1.6), y, 3.1 * (k + 1)), 0.12, "dark")
for s in (1, -1):                                                    # [사진] 양옆 약 22m 철골. 완성된 모습은 공개되지 않아 낮은 광고 틀로 둔다
    y0, y1 = s * (BOARD_W / 2 + 1.0), s * (BOARD_W / 2 + 22.5)
    slant = lambda y: BX + 0.6 - 0.10 * (abs(y) - BOARD_W / 2)
    for z in (4.6, 7.8):
        shell.beam((slant(y0), y0, z), (slant(y1), y1, z), 0.20, "dark")
    for k in range(9):
        y = y0 + (y1 - y0) * k / 8
        shell.beam((slant(y), y, 0 if k % 2 == 0 else 4.6), (slant(y), y, 7.8), 0.18, "dark")
        if k < 8:
            yb = y0 + (y1 - y0) * (k + 1) / 8
            shell.beam((slant(y), y, 4.6 if k % 2 else 7.8), (slant(yb), yb, 7.8 if k % 2 else 4.6), 0.10, "dark")
    for k, word in enumerate(("2027 KBO", "SEOUL", "프로야구")):
        y, tilt = y0 + (y1 - y0) * (k + 0.5) / 3, math.atan(0.10) * s
        shell.box((slant(y) - 0.2, y, 6.2), (0.10, 6.6, 2.6), tilt, ("sign", "olyfence", "olyroof")[k])
        shell.text(word, (slant(y) - 0.36, y, 6.2), math.pi + tilt, 1.15, "olymark")

FLAG_W, FLAG_H, FLAG_Z = 5.4, 3.6, 16.6                               # 전광판 위 깃발 (사용자 지정: 홈에서 볼 때 왼쪽 LG, 가운데 태극기, 오른쪽 두산). 크기는 어림. 천은 그림자를 만들지 않는 Field 모형에 넣는다 (접힌 자리에 검은 줄이 생긴다)


def paint_logo(name, inks):
    """흰 깃발 가운데에 구단 로고. 그림은 inks 색만 쓴 평면 그림이다"""
    import numpy as np
    im = bpy.data.images.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), name))
    w, h = im.size
    a = np.array(im.pixels[:], dtype=np.float32).reshape(h, w, im.channels)[::-1, :, :3]
    table = np.array([[int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)] for c in inks])
    logo = ((a[:, :, None, :] - table) ** 2).sum(3).argmin(2)
    rows, cols = 180, 270
    out = np.zeros((rows, cols), int)
    k = max(h / (rows * 0.84), w / (cols * 0.84))                     # 깃발 크기의 84 % 안에 넣는다
    hh, ww = int(h / k), int(w / k)
    r0, c0 = (rows - hh) // 2, (cols - ww) // 2
    out[r0:r0 + hh, c0:c0 + ww] = logo[((np.arange(hh) + 0.5) * k).astype(int)][:, ((np.arange(ww) + 0.5) * k).astype(int)]
    return out, inks


def paint_korea():
    """태극기. 국기법 시행령의 비율대로: 지름은 세로의 절반, 괘는 대각선 위"""
    import numpy as np
    rows, cols = 180, 270
    y, x = np.mgrid[0:rows, 0:cols]
    x, y = (x + 0.5) / 90 - 1.5, 1.0 - (y + 0.5) / 90               # 세로 2, 가로 3, 위가 +y
    out = np.zeros((rows, cols), int)
    t = math.atan2(2, 3)
    u, v = x * math.cos(t) - y * math.sin(t), x * math.sin(t) + y * math.cos(t)   # u: 왼쪽 위에서 오른쪽 아래로
    red = ((v > 0) | (np.hypot(u + 0.25, v) < 0.25)) & ~(np.hypot(u - 0.25, v) < 0.25)
    disc = np.hypot(x, y) < 0.5
    out[disc & red], out[disc & ~red] = 1, 2
    for sx, sy, bars in ((-1, 1, (1, 1, 1)), (1, 1, (0, 1, 0)), (-1, -1, (1, 0, 1)), (1, -1, (0, 0, 0))):   # 건, 감, 리, 곤 (가운데에서 바깥으로)
        p, q = x * sx * math.cos(t) + y * sy * math.sin(t), -x * sx * math.sin(t) + y * sy * math.cos(t)
        for k, whole in enumerate(bars):
            bar = (np.abs(p - (0.75 + 1 / 24 + k / 8)) < 1 / 24) & (np.abs(q) < 0.25)
            out[bar & (bool(whole) | (np.abs(q) > 1 / 48))] = 3
    return out, ("FFFFFF", "CD2E3A", "0047A0", "111111")


for n, (cy, (art, inks)) in enumerate(((-6.8, paint_logo("flag_lg.png", ("FFFFFF", "C10D40", "221F20", "6D6E71"))), (0.0, paint_korea()), (6.8, paint_logo("flag_doosan.png", ("FFFFFF", "E42630", "1A1D2F"))))):
    rows, cols = art.shape
    px, py = BX + 1.0, cy - FLAG_W / 2                                # 깃대는 홈에서 볼 때 깃발 왼쪽
    shell.beam((px, py - 0.12, BOARD_Z + BOARD_H), (px, py - 0.12, FLAG_Z + FLAG_H + 0.35), 0.16, "olytruss")
    shell.box((px, py - 0.12, FLAG_Z + FLAG_H + 0.45), (0.30, 0.30, 0.30), 0, "olypipe")
    def node(c, r):
        e = c / cols                                                  # 깃대에서 멀수록 크게 물결친다
        return (px + 0.34 * e ** 0.7 * math.sin(7.5 * e + 0.5 * r / rows + 1.1 * n), py + FLAG_W * e, FLAG_Z + FLAG_H * (1 - r / rows) - 0.16 * e * e)

    def cloth(c, r, c0, lift=0.0):
        x, y, z = (u + (v - u) * (c - c0) / 15 for u, v in zip(node(c0, r), node(c0 + 15, r)))   # 15칸마다만 꺾는다
        return x + lift, y, z

    for i, ink in enumerate(inks):
        kit.COL[f"olyflag{n}{i}"] = ink
    for r in range(rows):
        line = art[r]
        cut = sorted({0, cols, *range(0, cols, 15), *(c + 1 for c in range(cols - 1) if line[c] != line[c + 1])})
        for c0, c1 in zip(cut, cut[1:]):
            g = c0 // 15 * 15
            e1 = c1 + 0.8 if c1 < cols and line[c1] == line[c0] else c1   # 같은 색이 이어지면 접힌 자리를 조금 겹쳐 틈을 없앤다
            for o in (-0.015, 0.015):                                 # 앞면과 뒷면
                q = [cloth(e1, r, g, o), cloth(c0, r, g, o), cloth(c0, r + 1, g, o), cloth(e1, r + 1, g, o)]
                field.quad(*(q if o > 0 else q[::-1]), f"olyflag{n}{line[c0]}")
    for r in range(0, rows, 15):                                      # 두 면 사이의 흰 천
        for g in range(0, cols, 15):
            q = [cloth(g + 15, r, g), cloth(g, r, g), cloth(g, r + 15, g), cloth(g + 15, r + 15, g)]   # both 는 면마다 띄워 접힌 자리가 벌어진다
            field.quad(*q, f"olyflag{n}0")
            field.quad(*q[::-1], f"olyflag{n}0")

FX, FY = 141.0, -39.0                                                # [사진] 성화대: 계단 받침, 흰 기둥, 접시
ball = lambda t, r, z: (FX + r * math.cos(t), FY + r * math.sin(t), z)
for r0, r1, z0, z1, c in ((5.2, 5.2, 0, 0.5, "olywall"), (5.2, 4.4, 0.5, 0.5, "olywall"), (4.4, 4.4, 0.5, 1.0, "olywall"), (4.4, 3.6, 1.0, 1.0, "olywall"), (3.6, 3.6, 1.0, 1.5, "olywall"),
                          (3.6, 0.9, 1.5, 1.5, "olycourt"), (0.9, 0.7, 1.5, 19.0, "white"), (0.7, 2.6, 19.0, 20.6, "white"), (2.6, 2.9, 20.6, 21.6, "white"), (2.9, 0.1, 21.6, 21.2, "white")):
    for i in range(20):
        t0, t1 = math.tau * i / 20, math.tau * (i + 1) / 20
        both(shell, [ball(t1, r0, z0), ball(t0, r0, z0), ball(t0, r1, z1), ball(t1, r1, z1)], c)

for e in (1, -1):                                                    # 남쪽과 홈 뒤 3층의 기존 대형 화면 [사진]
    ox = lambda o: CX + (114.0 + o) * e
    shell.box((ox(0.8), 0, 23.8), (1.6, 2 * OLD_Y, 14.0), 0, "black")
    shell.box((ox(-0.06), 0, 16.1), (0.14, 26.0, 1.1), 0, "sign")
    shell.text("SEOUL OLYMPIC STADIUM", (ox(-0.18), 0, 16.1), math.pi if e > 0 else 0.0, 0.85, "olymark")
    for k in range(9):                                               # 화면 앞 점검 통로의 난간
        shell.beam((ox(-0.3), -22 + 5.5 * k, 16.8), (ox(-0.3), -22 + 5.5 * k, 17.8), 0.05, "steel")
    shell.beam((ox(-0.3), -22, 17.8), (ox(-0.3), 22, 17.8), 0.05, "steel")
    for s in (1, -1):
        shell.box((ox(7.0), s * (OLD_Y + 0.2), 22.5), (14.0, 0.4, 17.0), 0, "white")

for i in range(13):                                                  # 담장 글자 (실제 광고 대신)
    j = min(range(96), key=lambda j: abs(-45 + 90 * (j + 0.5) / 96 - (-39 + 6.5 * i)))
    (x0, y0), (x1, y1) = outfield[j], outfield[j + 1]
    n = math.atan2(-(x1 - x0), y1 - y0)
    n = n if math.cos(n) * -x0 + math.sin(n) * -y0 > 0 else n + math.pi
    word = ("잠실", "2027 KBO", "SEOUL", "프로야구", "JAMSIL", "홈런")[i % 6]
    shell.text(word, ((x0 + x1) / 2 + math.cos(n) * 0.15, (y0 + y1) / 2 + math.sin(n) * 0.15, WALL_H * 0.55), n, 1.5, "olymark")
for x, y in outfield[::2]:                                           # 담장 쿠션 이음매
    k = 1 - 0.03 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.05), (x * k, y * k, WALL_H - 0.05), 0.05, "dark")
for d in (-43.5, 3.4, 43.5):                                         # 거리 표시
    x, y = fence_at(d)
    k = 1 - 0.35 / math.hypot(x, y)
    shell.text(f"{round(lerp(FENCE, 0) if abs(d) < 10 else FENCE[0][1])}m", (x * k, y * k, WALL_H * 0.45), math.pi + math.radians(d), 1.0, "yellow")

for i in range(0, 360, 2):                                           # 콘크리트 난간벽의 시공 이음
    for axes, z0, z1, skip in ((lip, Z3 - 1.1, Z3 + 0.65, None), (mix(FRONT2, BACK2, -0.015), z1top, Z2 + 0.75, gap2)):
        if not (skip and skip(i)):
            axes = (axes[0] - 0.012, axes[1] - 0.012)
            shell.beam(at(axes, i, z0), at(axes, i, z1), 0.035, "olyseam")
for s in (1, -1):                                                    # 외야특별석 뒷벽: 이음, 윗단, 손잡이
    top = WALL_H - 0.75 + 0.32 * 3 + 1.0
    for i in range(0, 49, 2):
        p = fence_at(s * (9.5 + 32.0 * i / 48), 4.53)
        shell.beam((*p, 0.05), (*p, top), 0.045, "olyseam")
    for i in range(48):
        p, q = (fence_at(s * (9.5 + 32.0 * (i + e) / 48), 4.5) for e in (0, 1))
        shell.beam((*p, top + 0.04), (*q, top + 0.04), 0.22, "white")
        shell.beam((*p, 2.3), (*q, 2.3), 0.07, "olyseam")
        shell.beam((*p, top + 0.45), (*q, top + 0.45), 0.05, "steel")
        shell.beam((*p, top), (*p, top + 0.45), 0.05, "steel")

# --- 지붕과 바깥 [사진] ---
swell = lambda d: math.sin(math.radians(d)) ** 2                     # 동서쪽이 조금 높다
rin, rout = (lambda d: 33.0 + 4.0 * swell(d)), (lambda d: 31.0 + 4.0 * swell(d))
roof_at = lambda fr, d, h=0.0: at(mix(ROOF_IN, ROOF_OUT, fr), d, rin(d) + (rout(d) - rin(d)) * fr + h)
ring(shell, ROOF_IN, ROOF_OUT, rin, rout, "olyroof", n=240)
ring(shell, ROOF_IN, ROOF_OUT, lambda d: rin(d) - 0.35, lambda d: rout(d) - 0.35, "olyunder", False, n=240)
rim = [(0.8, -0.5), (0.0, -1.6), (-1.3, -1.5), (-1.9, -0.4), (-1.3, 0.8), (0.0, 1.0), (0.8, 0.1)]
for i in range(240):                                                 # 구멍 둘레의 둥근 청회색 테
    (f0, _), (f1, _) = local(ROOF_IN, 1.5 * i, rin(1.5 * i)), local(ROOF_IN, 1.5 * i + 1.5, rin(1.5 * i + 1.5))
    for (o0, h0), (o1, h1) in zip(rim, rim[1:]):
        both(shell, [f1(o0, 0, h0), f0(o0, 0, h0), f0(o1, 0, h1), f1(o1, 0, h1)], "olyrim")
for i in range(RIBS):
    d = 360 * (i + 0.5) / RIBS
    f, _ = local(ROOF_OUT, d)
    top = rout(d)
    shell.beam(roof_at(0, d, 0.75), roof_at(1, d, 0.55), 0.45, "olyrib")                             # 지붕 위 큰 보
    shell.beam(roof_at(0.03, d, -1.3), roof_at(0.90, d, -2.4), 0.30, "olytruss")
    shell.beam(roof_at(0.45, d, -1.9), at(BACK3, d, 27.5), 0.28, "olytruss")
    rib = [(1.6, top + 1.2), (1.2, top - 5.0), (-0.6, 18.0), (-4.2, 8.5), (-8.6, 0.0)]               # 백자 곡선을 닮은 바깥 기둥
    for (o0, z0), (o1, z1) in zip(rib, rib[1:]):
        for s in (-0.55, 0.55):
            both(shell, [f(o0, s, z0), f(o1, s, z1), f(o1 - 2.6, s, z1), f(o0 - 2.6, s, z0)], "olyrib")
        both(shell, [f(o0, -0.55, z0), f(o1, -0.55, z1), f(o1, 0.55, z1), f(o0, 0.55, z0)], "olyrib")
for k in range(1, 8):                                                # [사진] 지붕을 도는 얇은 선과 큰 보 사이의 세로 선
    for i in range(160):
        shell.beam(roof_at(k / 8, 2.25 * i, 0.10), roof_at(k / 8, 2.25 * i + 2.25, 0.10), 0.16, "olygrid")
for i in range(RIBS):
    shell.beam(roof_at(0.02, 360 * i / RIBS, 0.10), roof_at(0.98, 360 * i / RIBS, 0.10), 0.16, "olygrid")
grow = lambda o: (ROOF_OUT[0] + o, ROOF_OUT[1] + o)
for z0, z1, o in ((24.0, 30.2, -1.6), (14.5, 18.5, -3.6), (9.6, 11.2, -5.6)):                        # 골판 콘크리트 벽과 그 사이 트인 복도
    band(shell, grow(o), z0, z1, "olywall", False, n=240)
    ring(shell, grow(o - 1.0), grow(o), z1, z1, "olywall", n=240)
    ring(shell, grow(o - 1.0), grow(o), z0, z0, "olywall", False, n=240)
band(shell, grow(-9.5), 0.0, 31.0, "dark", False)
ring(shell, grow(-9.5), grow(-5.4), 9.4, 9.4, "concrete")
ring(shell, grow(-9.5), grow(-2.5), 19.0, 19.0, "concrete")
for d, word in ((180, "중앙 출입구"), (144, "1루 출입구"), (216, "3루 출입구"), (90, "서쪽 출입구"), (270, "동쪽 출입구")):   # [사진] 바깥 1층의 문. 이름과 수는 어림
    f, a = local(grow(-5.0), d)
    shell.box(f(0, 0, 2.2), (7.5, 8.5, 4.4), a, "white")
    shell.box(f(3.8, 0, 1.7), (0.1, 7.2, 3.4), a, "black")
    shell.box(f(3.85, 0, 4.9), (0.2, 8.5, 1.2), a, "sign")
    shell.text(word, f(4.0, 0, 4.9), a, 0.95, "olymark")
for d in range(6, 366, 12):                                          # [어림] 지붕 안쪽 테를 따라 단 조명
    f, a = local(ROOF_IN, d, rin(d))
    shell.beam(f(-1.0, -4.8, 1.2), f(-1.0, 4.8, 1.2), 0.16, "olytruss")
    for row in range(2):
        for k in range(7):
            shell.box(f(-1.0, -4.2 + 1.4 * k, 1.9 + 1.15 * row), (0.5, 0.95, 0.95), a, "dark")
            shell.box(f(-1.28, -4.2 + 1.4 * k, 1.9 + 1.15 * row), (0.06, 0.84, 0.84), a, "lamp")

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
for p, q in zip(outfield, outfield[1:]):                             # [사진] 폭 약 5m 의 흙 트랙
    g = lambda t: tuple(k * (1 - 5.0 / math.hypot(*t)) for k in t)
    field.quad((*g(p), 0.012), (*p, 0.012), (*q, 0.012), (*g(q), 0.012), "olywarn")
inner = [(62.5, 63.8), (33.0, 46.6), (5.0, 30.5), (-1.2, 8.8), (-3.4, 0.0)]   # [사진] 파울 지역의 회색 바닥. 마감재는 공개되지 않아 인조잔디로 본다
outer = [(67.2, 67.2), (30.0, 51.9), (-1.0, 36.8), (-13.8, 20.4), (-17.4, 0.0)]
for s in (1, -1):
    for i in range(4):
        q = [(x, y * s, 0.0105) for x, y in (inner[i], outer[i], outer[i + 1], inner[i + 1])]
        field.quad(*(q if s > 0 else q[::-1]), "turf")



def mark(path, cx, tall):
    """홈플레이트 뒤 잔디에 칠한 KBO 마크. 그림(사용자 제공)의 색을 몇 단계로 나눠 1cm 남짓한 가로 띠로 옮긴다. 흰 바탕은 빼고 그림과 글자만 칠한다 (사용자 지정). 글자가 홈 뒤 관중석 쪽이고 거기서 똑바로 읽힌다"""
    import numpy as np
    im = bpy.data.images.load(path)
    w, h = im.size
    a = np.array(im.pixels[:], dtype=np.float32).reshape(h, w, im.channels)[::-1]
    a = a[..., :3] * a[..., 3:4] + 1 - a[..., 3:4]
    k = 3                                                             # 세 배로 부드럽게 늘린다
    yy, xx = np.clip((np.arange(h * k) + 0.5) / k - 0.5, 0, h - 1), np.clip((np.arange(w * k) + 0.5) / k - 0.5, 0, w - 1)
    y0, x0 = np.minimum(yy.astype(int), h - 2), np.minimum(xx.astype(int), w - 2)
    fy, fx = (yy - y0)[:, None, None], (xx - x0)[None, :, None]
    a = (a[y0][:, x0] * (1 - fx) + a[y0][:, x0 + 1] * fx) * (1 - fy) + (a[y0 + 1][:, x0] * (1 - fx) + a[y0 + 1][:, x0 + 1] * fx) * fy
    pad = 16
    a = np.pad(a, ((pad, pad), (pad, pad), (0, 0)), constant_values=1.0)
    inks = ["E43C42", "CB2A42", "9F2238", "FCCB28", "F0A43A", "0C9CD2", "0C86BA", "0C6A98"]
    table = np.array([[int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)] for c in inks])
    nearest = ((a[:, :, None, :] - table) ** 2).sum(3).argmin(2)
    ink = np.where(a.min(2) < 0.50, nearest, -1)
    for i, c in enumerate(inks):
        kit.COL[f"olykbo{i}"] = c
    rows, cols = ink.shape
    s = tall / (h * k)
    for r in range(rows):
        line = ink[r]
        cut = [0, *(np.flatnonzero(np.diff(line)) + 1).tolist(), cols]
        for c0, c1 in zip(cut, cut[1:]):
            if line[c0] >= 0:
                xa, ya, yb = cx + (rows / 2 - r - 1) * s, (c0 - cols / 2) * s, (c1 - cols / 2) * s
                field.quad((xa, ya, 0.024), (xa + s, ya, 0.024), (xa + s, yb, 0.024), (xa, yb, 0.024), f"olykbo{line[c0]}")


mark(os.path.join(os.path.dirname(os.path.abspath(__file__)), "kbo_mark.png"), -10.6, 9.0)

# --- 주변: 큰 건물의 방향과 거리만 맞춘 배경 ---
kit.COL.update(road="6A6C6C", paving="7F7E7C", water="4C6266", lawn="4E6B36", hill="5B7358", window="66737F", tower="B9BEC2", glasswall="6C8296")
rnd = random.Random(2027)
for r0, r1, c, z in ((112.0, 168.0, "olypave", 0.05), (168.0, 3000.0, "olycity", 0.04)):
    ring(city, (r0, r0 + 4), (r1, r1 + 4), z, z, c, n=96)
for r0, r1, c in ((136.0, 138.0, "olydeck"), (144.0, 150.0, "olypaveb"), (156.0, 157.2, "olydeck"), (163.5, 167.6, "olypaveb")):   # 광장의 띠 무늬
    ring(city, (r0, r0 + 4), (r1, r1 + 4), 0.07, 0.07, c, n=160)
for i in range(120):                                                 # 줄눈
    city.beam(at((138.0, 142.0), 3 * i, 0.06), at((163.0, 167.0), 3 * i, 0.06), 0.10 if i % 4 else 0.45, "olypaveb" if i % 4 else "olydeck")
for i in range(200):                                                 # 광장 바깥 경계석
    city.beam(at((168.2, 172.2), 1.8 * i, 0.12), at((168.2, 172.2), 1.8 * i + 1.8, 0.12), 0.28, "white")


def patch(x0, x1, y0, y1, color, z=0.08):
    """바닥 한 조각. 큰 조각은 나눠 얼룩이 자연스럽게 한다"""
    nx, ny = max(1, round((x1 - x0) / 60)), max(1, round((y1 - y0) / 60))
    for i in range(nx):
        for j in range(ny):
            u0, u1 = x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx
            v0, v1 = y0 + (y1 - y0) * j / ny, y0 + (y1 - y0) * (j + 1) / ny
            city.quad((u0, v0, z), (u1, v0, z), (u1, v1, z), (u0, v1, z), color)


def building(x, y, w, l, h, yaw, color):
    city.box((x, y, h / 2), (w, l, h), yaw, color)
    cy, sy = math.cos(yaw), math.sin(yaw)
    for e in (-0.28, 0.28):                                           # 옥탑과 세로 계단실
        city.box((x - sy * l * e, y + cy * l * e, h + 1.8), (w * 0.5, 6.0, 3.6), yaw, color)
        city.box((x - sy * l * e, y + cy * l * e, h / 2), (w + 0.7, 3.2, h), yaw, "white" if color != "white" else "concrete")
    for k in range(1, int(h / 3.2)):
        city.box((x, y, k * 3.2), (w + 0.25, l * 0.94, 1.3), yaw, "window")
        city.box((x, y, k * 3.2), (w * 0.8, l + 0.25, 1.3), yaw, "window")


def parking(x0, x1, y0, y1, full):
    """주차장: 구획선과 차"""
    patch(x0, x1, y0, y1, "olyasphalt", 0.09)
    x = x0 + 4
    while x < x1 - 3:
        for k in range(int((y1 - y0) / 2.6)):
            y = y0 + 2.6 * k
            city.box((x, y, 0.11), (5.0, 0.12, 0.04), 0, "white")
            if rnd.random() < full:
                c = rnd.choice(("white", "dark", "steel", "white", "steel", "sign", "olytrack"))
                city.box((x, y + 1.3, 0.62), (4.5, 1.8, 0.75), 0, c)
                city.box((x - 0.2, y + 1.3, 1.22), (2.4, 1.6, 0.5), 0, "dark")
        x += 11.5


def lanes(x0, x1, y, w):
    """남북으로 난 길과 차선"""
    patch(x0, x1, y - w / 2, y + w / 2, "olyasphalt", 0.10)
    for k in range(int((x1 - x0) / 9)):
        for o in (-w / 4, 0, w / 4):
            city.box((x0 + 9 * k + 3, y + o, 0.12), (4.0, 0.18, 0.03), 0, "white")


# [사진] 8260557(바로 위)·8260567(남쪽 멀리)에서 잰 자리
patch(-320, -262, -1200, 1200, "lawn")                                # 북쪽 한강 둔치
patch(-1250, -320, -2000, 2000, "water", 0.06)
for y, w in ((-236, 13), (-216, 13)):                                 # 올림픽대로
    for k in range(60):
        city.box((y, -1180 + 40 * k, 1.2), (w, 40.2, 2.4), 0, "olyasphalt")
        city.box((y, -1180 + 40 * k, 2.43), (0.2, 8.0, 0.04), 0, "white")
patch(-262, 1100, 330, 350, "lawn")                                   # 서쪽 탄천과 둔치
patch(-262, 1100, 350, 410, "water")
patch(-262, 1100, 410, 432, "lawn")
for k in range(46):                                                  # 탄천을 따라가는 고가도로
    x = -300 + 30 * k
    city.box((x, 300, 8.4), (30.1, 15, 1.2), 0, "concrete")
    for s in (-7.3, 7.3):
        city.box((x, 300 + s, 9.4), (30.1, 0.3, 0.9), 0, "white")
    city.box((x, 300, 3.9), (1.8, 3.0, 7.8), 0, "concrete")
for x in (70, 610):                                                  # 탄천을 건너는 다리 (봉은교, 삼성교)
    city.box((x, 380, 4.6), (22, 130, 1.0), 0, "concrete")
    for y in (345, 380, 415):
        city.box((x, y, 2.1), (16, 2, 4.2), 0, "concrete")
for k in range(-6, 36):                                              # 한강을 건너는 청담대교
    city.box((-330 - 26 * k, 560, 13), (26.1, 24, 1.6), 0, "concrete")
    if k % 2 == 0:
        city.box((-330 - 26 * k, 560, 6), (4, 14, 12), 0, "concrete")
for x, y, w, l, h in ((78, -186, 74, 78, 5.0), (146, -158, 40, 60, 4.0), (60, 186, 130, 74, 5.0), (150, 178, 46, 52, 4.0), (-62, 158, 46, 40, 4.0)):   # [사진] 둘레의 새 데크와 낮은 건물
    city.box((x, y, h / 2), (w, l, h), 0, "olydeck")
    city.box((x, y, h + 0.5), (w, 0.15, 1.0), 0, "rail")
    for k in range(5):
        city.box((x + rnd.uniform(-w, w) * 0.35, y + rnd.uniform(-l, l) * 0.35, h + 1.4), (rnd.uniform(6, 14), rnd.uniform(6, 14), 2.8), 0, rnd.choice(("white", "steel", "concrete")))
for r0, z0, r1, z1, c in ((60, 0, 62, 13, "white"), (62, 13, 50, 17, "white"), (50, 17, 24, 22, "olydome"), (24, 22, 0.1, 24, "olydome")):
    for i in range(48):                                              # [사진] 동쪽 실내체육관 (반지름 62m)
        t0, t1 = math.tau * i / 48, math.tau * (i + 1) / 48
        e = lambda t, r, z: (72 + r * math.cos(t), -302 + r * math.sin(t), z)
        both(city, [e(t1, r0, z0), e(t0, r0, z0), e(t0, r1, z1), e(t1, r1, z1)], c)
        if z0 >= 17:
            city.beam(e(t0, r0, z0 + 0.1), e(t0, r1, z1 + 0.1), 0.35, "white")
        elif z0 == 0:
            city.beam(e(t0, 61.5, 0), e(t0, 63, 13), 1.0, "white")
            city.box(e(t0, 61.6, 5), (0.4, 6.2, 4.5), t0, "window")
for x, y, w, l, h in ((243, -268, 92, 150, 15), (318, -318, 40, 60, 10), (322, -250, 34, 52, 9)):   # [사진] 실내수영장: 흰 띠 벽과 파란 모임지붕
    city.box((x, y, h / 2), (w, l, h), 0, "white")
    for k in range(int(h / 4)):
        city.box((x, y, 2.4 + 4 * k), (w + 0.3, l + 0.3, 1.7), 0, "window")
    e0 = [(x + a * (w / 2 + 3), y + b * (l / 2 + 3), h) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    e1 = [(x + a * w * 0.06, y + b * l * 0.24, h + 5.5) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    for i in range(4):
        j = (i + 1) % 4
        both(city, [e0[i], e0[j], e1[j], e1[i]], "olydome")
    both(city, e1, "olydome")
for x, y, w, l, h in ((243, -268, 92, 150, 15), (318, -318, 40, 60, 10), (322, -250, 34, 52, 9)):   # 수영장 벽: 기둥, 처마, 문
    for s in (1, -1):
        for k in range(int(l / 6) + 1):
            city.box((x + s * (w / 2 + 0.6), y - l / 2 + 6 * k, h / 2), (1.2, 0.8, h), 0, "olywhite")
        for k in range(int(w / 6) + 1):
            city.box((x - w / 2 + 6 * k, y + s * (l / 2 + 0.6), h / 2), (0.8, 1.2, h), 0, "olywhite")
    city.box((x, y, h - 0.5), (w + 5.0, l + 5.0, 1.0), 0, "olywhite")
    city.box((x, y, 0.5), (w + 2.6, l + 2.6, 1.0), 0, "olydeck")
    city.box((x - w / 2 - 3.5, y, 4.2), (7.0, l * 0.22, 0.5), 0, "olywhite")
    city.box((x - w / 2 - 0.8, y, 2.0), (1.0, l * 0.2, 4.0), 0, "window")
for i in range(60):                                                  # 광장의 화단과 긴 의자
    if i % 5 == 0:
        continue
    a, p = out_yaw((150.0, 154.0), 6 * i), at((159.5, 163.5), 6 * i)
    city.box((*p, 0.35), (2.4, 8.0, 0.7), a, "olydeck")
    city.box((*p, 0.75), (2.0, 7.6, 0.5), a, "olyplant")
    p = at((156.6, 160.6), 6 * i)
    city.box((*p, 0.45), (0.5, 3.6, 0.12), a, "olytable")
for i in range(40):                                                  # [사진] 남동쪽 학생체육관: 부챗살처럼 접힌 흰 지붕
    e = lambda i, r, z: (470 + r * math.cos(math.tau * i / 80), -195 + r * math.sin(math.tau * i / 80), z)
    for a in (2 * i, 2 * i + 1):
        hi, lo = (a, a + 1) if a % 2 == 0 else (a + 1, a)
        rise = lambda k: 2.4 if k % 2 == 0 else 0.0
        both(city, [e(a, 54, 11 + rise(a)), e(a + 1, 54, 11 + rise(a + 1)), e(a + 1, 5, 24), e(a, 5, 24)], "olyfold")
        both(city, [e(a + 1, 47, 0), e(a, 47, 0), e(a, 51, 11), e(a + 1, 51, 11)], "white" if a % 2 else "window")
city.box((470, -195, 24), (11, 11, 1.2), 0, "white")
lanes(200, 618, 8, 30)                                               # [사진] 주경기장에서 올림픽로까지 곧은 길
parking(214, 330, -118, -14, 0.62)
parking(345, 470, -118, -16, 0.45)
parking(214, 330, 34, 130, 0.55)
patch(618, 652, -1200, 1200, "olyasphalt", 0.10)                      # 올림픽로
for k in range(90):
    for o in (-8, 0, 8):
        city.box((635 + o, -1190 + 26 * k, 0.13), (0.25, 9.0, 0.04), 0, "white")
patch(345, 610, -470, -262, "olywood", 0.07)                          # 숲과 풀밭
patch(285, 420, -205, -128, "olywood", 0.07)
patch(-190, -40, -420, -150, "olywood", 0.07)
patch(590, 616, -260, 300, "lawn", 0.09)
patch(-195, -98, -145, 225, "olywood", 0.07)
patch(-195, 330, 226, 290, "olywood", 0.07)
patch(172, 208, -125, -20, "olypave", 0.09)
patch(172, 208, 30, 135, "olypave", 0.09)
patch(330, 600, -20, 210, "olypave", 0.07)
patch(-30, 60, -262, -228, "olywood", 0.07)
for lift, (x0, x1, y0, y1) in enumerate(((186, 202, -360, 330), (-92, 190, 228, 244), (186, 620, -128, -118), (186, 620, 214, 226), (-205, -193, -420, 330))):   # 경기장 둘레의 길: 아스팔트, 경계석, 차선
    z = 0.12 + 0.012 * lift
    patch(x0, x1, y0, y1, "olyasphalt", z)
    long = x1 - x0 > y1 - y0
    for e in (0, 1):
        if long:
            city.box(((x0 + x1) / 2, (y0, y1)[e], 0.12), (x1 - x0, 0.35, 0.2), 0, "white")
        else:
            city.box(((x0, x1)[e], (y0 + y1) / 2, 0.12), (0.35, y1 - y0, 0.2), 0, "white")
    for k in range(int(max(x1 - x0, y1 - y0) / 9)):
        city.box((x0 + 9 * k + 3, (y0 + y1) / 2, z + 0.02), (4.0, 0.18, 0.03), 0, "white") if long else city.box(((x0 + x1) / 2, y0 + 9 * k + 3, z + 0.02), (0.18, 4.0, 0.03), 0, "white")
for x in (196, 612):                                                 # 횡단보도
    for k in range(14):
        city.box((x, -6 + 2.1 * k, 0.15), (5.0, 0.9, 0.06), 0, "white")
yards = []
for i in range(6):                                                   # 남쪽 잠실동 아파트 단지: 동네 길, 화단, 나란한 동
    for j in range(12):
        x0, y0 = 668 + 128 * i, -1290 + 132 * j
        patch(x0 - 16, x0, y0 - 16, y0 + 116, "olyasphalt", 0.11)
        patch(x0, x0 + 112, y0 - 16, y0, "olyasphalt", 0.11)
        patch(x0, x0 + 112, y0, y0 + 116, "lawn" if rnd.random() < 0.7 else "olypave", 0.10)
        yards.append((x0, x0 + 112, y0, y0 + 116))
        for u in (28, 84):
            if rnd.random() < 0.8:
                building(x0 + u, y0 + 58, 13, rnd.uniform(48, 88), rnd.uniform(36, 84), 0.0, rnd.choice(("concrete", "white", "tower")))
for i in range(9):                                                   # 서쪽 삼성동: 길 사이의 건물 구획
    for j in range(6):
        x0, y0 = -20 + 118 * i, 470 + 122 * j
        patch(x0 - 18, x0, y0 - 18, y0 + 104, "olyasphalt", 0.11)
        patch(x0, x0 + 100, y0 - 18, y0, "olyasphalt", 0.11)
        patch(x0, x0 + 100, y0, y0 + 104, "olypave", 0.10)
        for u, v in ((26, 28), (74, 28), (26, 78), (74, 78)):
            if rnd.random() < 0.72:
                building(x0 + u, y0 + v, rnd.uniform(22, 36), rnd.uniform(22, 38), rnd.choice((18, 26, 40, 60, 90, 150)) * rnd.uniform(0.8, 1.2), 0.0, rnd.choice(("tower", "concrete", "glasswall", "white")))
for _ in range(90):                                                  # 강 건너 자양·성수
    building(rnd.uniform(-1900, -1290), rnd.uniform(-1800, 1800), 16, rnd.uniform(30, 60), rnd.uniform(30, 90), 0.0, rnd.choice(("concrete", "white", "tower")))
for k in range(4):
    building(-1420 - 20 * k, 250 + 70 * k, 34, 34, 170 - 12 * k, 0.4, "glasswall")
half = lambda t: 36 * (1 - 0.80 * t ** 1.7)
for k in range(24):                                                  # 롯데월드타워 (좌표에서 계산한 방향과 거리)
    for i in range(12):
        e = lambda i, h: (432 + half(h) * math.cos(math.tau * i / 12), -2630 + half(h) * math.sin(math.tau * i / 12), 555 * h)
        city.quad(e(i, k / 24), e(i + 1, k / 24), e(i + 1, (k + 1) / 24), e(i, (k + 1) / 24), "glasswall")
building(854, 1080, 44, 50, 228, 0.35, "glasswall")
ridge = lambda t: max(30, 110 + 60 * math.sin(3 * t + 1) + 45 * math.sin(7 * t) + 20 * math.sin(17 * t))
for i in range(120):
    t0, t1 = math.tau * i / 120, math.tau * (i + 1) / 120
    e = lambda t, r, z: (r * math.cos(t), r * math.sin(t), z)
    city.quad(e(t1, 2700, 0), e(t0, 2700, 0), e(t0, 3100, ridge(t0)), e(t1, 3100, ridge(t1)), "hill")
trees = []
for x0, x1, y0, y1 in ((100, 184, -470, -372), (206, 338, -470, -362), (214, 330, 136, 208), (562, 604, 30, 208), (345, 420, -118, -90)):   # [어림] 체육시설 사이의 풀밭과 산책로
    patch(x0, x1, y0, y1, "olywood", 0.10)
    city.box(((x0 + x1) / 2, (y0 + y1) / 2, 0.12), (x1 - x0, 3.0, 0.05), 0, "olydeck")
    city.box(((x0 + x1) / 2, (y0 + y1) / 2, 0.125), (3.0, y1 - y0, 0.05), 0, "olydeck")


def grove(n, x0, x1, y0, y1, gap=20):
    """나무 n 그루. 구장·길·건물 자리는 비운다"""
    for _ in range(n * 30):
        if n == 0:
            break
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        clear = ((x - CX) / 150) ** 2 + (y / 147) ** 2 > 1 and math.hypot(x - 72, y + 302) > 70 and math.hypot(x - 470, y + 195) > 62
        clear = clear and not (192 < x < 342 and -352 < y < -186) and math.hypot(x - 477, y - 88) > 112 and not (200 < x < 620 and -10 < y < 26)
        clear = clear and not (30 < x < 170 and 130 < abs(y) < 228)
        if clear and all((x - t[0]) ** 2 + (y - t[1]) ** 2 > gap for t in trees):
            trees.append((x, y, rnd.uniform(0.75, 1.35)))
            n -= 1


grove(330, 345, 610, -470, -125)                                      # [사진] 실내수영장과 학생체육관 사이의 숲
grove(90, 285, 420, -205, -124)
grove(120, -190, -30, -420, -145)
grove(60, 588, 616, -260, 300)                                        # 올림픽로 가로수
grove(60, 196, 212, -125, 135, 40)
grove(110, -190, -84, -145, 225, 30)
grove(50, 100, 184, -470, -372, 30)
grove(60, 206, 338, -470, -362, 30)
grove(50, 214, 330, 136, 208, 30)
grove(40, 562, 604, 30, 208, 30)
grove(110, -190, 330, 230, 286, 40)                                    # 탄천 쪽
grove(60, 335, 344, -118, 130, 30)
grove(70, 420, 600, -120, -20)
for x0, x1, y0, y1 in yards:                                          # 아파트 화단
    for _ in range(6):
        trees.append((x0 + rnd.choice((6, 56, 106)) + rnd.uniform(-3, 3), rnd.uniform(y0 + 6, y1 - 6), rnd.uniform(0.7, 1.2)))

# --- 저장 ---
assert all(inside(*p, FRONT1) for p in outfield), "외야 담장이 1층 관중석을 파고든다"
bpy.ops.wm.read_factory_settings(use_empty=True)
shade_by = []                                                         # 의자는 따로 놓이는 모형이라, 그 밑의 그늘만 여기서 굽는다
for p, q, n, t in runs:
    for k in range(n):
        e = k / max(1, n - 1)
        x, y, z = (p[i] + (q[i] - p[i]) * e for i in range(3))
        u = math.atan2(q[1] - p[1], q[0] - p[0]) if n > 1 else 0.0
        cu, su = math.cos(u) * 0.22, math.sin(u) * 0.22
        shade_by.append([(x - cu + su, y - su - cu, z + 0.42), (x + cu + su, y + su - cu, z + 0.42), (x + cu - su, y + su + cu, z + 0.42), (x - cu - su, y - su + cu, z + 0.42)])
shell.shade_by, shell.shade_depth = shade_by, 0.88
shell.slots = [{"white": "olywhite", "concrete": "olyconc", "step": "olystep"}.get(k, k) for k in shell.slots]   # 다른 구장과 나눠 쓰는 재질 대신 이 구장의 콘크리트
objects = [m.build() for m in (shell, field, city)]
os.makedirs(OUT, exist_ok=True)
for ob in objects:
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR",
                             add_leaf_bones=False, bake_anim=False)
inl = os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuNewJamsilSeats.inl")
with open(inl, "w", encoding="utf-8", newline="\n") as out:
    out.write("// tools/stadium/newjamsil.py 가 만든다. 직접 고치지 않는다.\n")
    out.write(f"constexpr int16 NewJamsilFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
    out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 붉은 의자 비율(%). 101 은 테이블석·본부석\n")
    out.write("constexpr int16 NewJamsilRows[][8] = {\n")
    for p, q, c, t in runs:
        out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
    out.write("};\nconstexpr int16 NewJamsilTrees[][3] = { // x, y (m), 크기 (%)\n")
    for x, y, k in trees:
        out.write(f"\t{{{round(x)}, {round(y)}, {round(k * 100)}}},\n")
    out.write("};\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs))
for ob in objects:
    print(ob.name, "면", len(ob.data.polygons))
worst = max(abs(math.hypot(*p) - lerp(FENCE, math.degrees(math.atan2(p[1], p[0])))) for p in outfield)
print(f"담장 오차 최대 {worst * 100:.2f} cm")
assert worst < 0.01

if PREVIEW:
    import mathutils
    kit.COL.update(grass="3F7A32", soil="B07A4C", seatred="B3263C", seatwhite="E6E1E0", seatgray="24406E")
    g, chairs, pick = Mesh("ground"), Mesh("chairs"), random.Random(1)
    g.quad((-30, -72, 0), (135, -72, 0), (135, 72, 0), (-30, 72, 0), "grass")
    for c, r, z in (((18.44, 0), 29, 0.008), ((0, 0), 4, 0.04)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if p[0] > abs(p[1]) - 3 or r < 5:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.5, 0, 0.02), (19.4, -17.9, 0.02), (37.3, 0, 0.02), (19.4, 17.9, 0.02), "grass")
    for p, q, n, t in runs:                                           # 미리보기용 의자는 상자
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for k in range(n):
            e = k / max(1, n - 1)
            chairs.box((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e, p[2] + 0.45), (0.42, 0.22, 0.7), yaw,
                       "seatgray" if t == 101 else "seatred" if pick.random() * 100 < t else "seatwhite")
    g.build()
    chairs.build()
    for m in bpy.data.materials:
        if m.name.startswith(("net_", "olyclear_")):
            m.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.12
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 20, False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 800
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.9, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 2.5, (0.5, 0.3, 0.5)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(sun)
    bpy.context.collection.objects.link(cam)
    sc.camera, cam.data.clip_end = cam, 8000
    only = os.environ.get("KBU_PREVIEW", "").split()
    for name, eye, to, lens in (("air_home", (-150, 0, 165), (62, 0, 0), 30), ("top", (64, 0.1, 375), (65, 0, 0), 30), ("home_upper", (-38, 8, 11), (110, 0, 5), 18),
                                ("backstop", (22, 2, 4.5), (-20, 0, 5), 18), ("stage", (8, 8, 8), (30, 60, 4), 20), ("club", (-10.5, 5, 2.6), (-20, -3, 1.2), 22), ("inside", (108, 100, 27), (25, -45, 8), 18), ("mark", (40, 0, 22), (-10, 0, 0), 50), ("flags", (60, 0, 12), (140, 0, 16), 90), ("bullpen", (0, 30, 6), (30, 56, 2), 18), ("wide_n", (-190, 70, 190), (190, -60, 0), 24), ("wide_s", (880, 130, 240), (60, -20, 0), 26), ("map", (170, 0.1, 900), (171, 0, 0), 26), ("outside", (-190, 60, 45), (40, 0, 10), 28)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)
